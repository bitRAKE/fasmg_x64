"""Test the Linux host of the AMD64 core. Uses only Python 3.

Run it on Linux x86-64, or on Windows, where it copies the sources to WSL.
The bundled 32-bit core/fasmg.x64 is the bootstrap and the reference. Nothing
is written to the repository.

Names of tests may be given, as with unittest, like Linux.test_files. With
--fuzz SECONDS it compares random sources with the reference instead, and takes
the other options of tests/fuzz.py.
"""
import io
import os
from pathlib import Path
import random
import re
import shutil
import signal
import struct
import subprocess
import sys
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HEADERS = ROOT / 'core/examples/x86/include'
SOURCE = ROOT / 'core/x86_64/linux/fasmg.asm'
SOURCE_VT = ROOT / 'core/x86_64/linux/fasmg_vt.asm'
WINDOWS = ROOT / 'core/x86_64/windows/fasmg.asm'
GIB = 1 << 30


def run_in_wsl(arguments):
    """Send the working tree to a temporary folder of the default distribution."""
    archive = io.BytesIO()
    with tarfile.open(fileobj=archive, mode='w') as tar:
        for name in ('core', 'packages', 'tests', 'fasmg.exe'):
            tar.add(ROOT / name, name, filter=lambda item:
                    None if item.name.endswith('__pycache__') else item)
    script = ('d=$(mktemp -d) && tar x -C "$d" && (cd "$d" && python3 tests/linux.py "$@"); '
              'r=$?; rm -rf "$d"; exit $r')
    return subprocess.run(['wsl.exe', '--cd', '~', '-e', 'bash', '-c', script, 'bash', *arguments],
                          input=archive.getvalue()).returncode


def run(exe, *arguments, cwd, code=0, limit=None, **options):
    """Run an assembler without an environment, except for what is given in env."""
    import resource

    def prepare():
        if limit:
            resource.setrlimit(resource.RLIMIT_AS, (limit, limit))
    result = subprocess.run([exe, *arguments], cwd=cwd, env=options.pop('env', {}),
                            preexec_fn=prepare if limit else None, timeout=100,
                            capture_output=True, **options)
    if code is not None and result.returncode != code:
        raise AssertionError((result.returncode, arguments, result.stdout[-300:],
                              result.stderr[-600:]))
    return result


def run_on_terminal(exe, *arguments, cwd, columns=80, **env):
    """Return the exit code and what a terminal receives."""
    import fcntl
    import pty
    import termios
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('4H', 25, columns, 0, 0))
    with subprocess.Popen([exe, *arguments], cwd=cwd, env=env, stdin=slave, stdout=slave,
                          stderr=slave) as proc:
        os.close(slave)
        received = b''
        while True:
            try:
                part = os.read(master, 65536)
            except OSError:         # the last writer is gone
                break
            if not part:
                break
            received += part
    os.close(master)
    return proc.returncode, received


class Linux(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = Path(tempfile.mkdtemp(prefix='fasmg-'))
        cls.reference = cls.folder / 'reference'
        shutil.copy(ROOT / 'core/fasmg.x64', cls.reference)
        cls.reference.chmod(0o755)
        cls.host = cls.folder / 'fasmg'
        cls.vt = cls.folder / 'fasmg-vt'
        run(cls.reference, SOURCE, cls.host, cwd=cls.folder)
        run(cls.host, SOURCE_VT, cls.vt, cwd=cls.folder)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.folder)

    def setUp(self):
        self.work = self.folder / self.id().split('.')[-1]
        self.work.mkdir()

    def write(self, name, text):
        path = self.work / name
        path.write_bytes(text if isinstance(text, bytes) else text.encode())
        return path

    def compare(self, source, *options, code=0, env=None, exe=None):
        """Both cores have to agree on the code, the output and all messages."""
        results = []
        for host in (self.reference, exe or self.host):
            out = self.work / 'compared.bin'
            out.unlink(missing_ok=True)
            result = run(host, '-n', *options, source, out, cwd=self.work, code=code, env=env or {})
            data = out.read_bytes() if out.exists() else None
            mode = out.stat().st_mode if out.exists() else None
            results.append((data, mode, result.stdout, result.stderr, result.returncode))
        self.assertEqual(results[0], results[1])
        return results[1][:4]

    def test_self_build(self):
        for host in (self.host, self.vt):
            for source, expected in ((SOURCE, self.host), (SOURCE_VT, self.vt),
                                     (WINDOWS, ROOT / 'fasmg.exe')):
                with self.subTest(host=host.name, source=source.parent.name + source.name):
                    out = self.work / 'built'
                    run(host, source, out, cwd=self.work)
                    self.assertEqual(out.read_bytes(), expected.read_bytes())

    def test_image(self):
        image = self.host.read_bytes()
        self.assertEqual(image[:5] + image[16:20], b'\x7fELF\x02' + b'\x02\0\x3e\0')
        start, size, count = struct.unpack_from('<Q', image, 32)[0], *struct.unpack_from('<HH', image, 54)
        stack = False
        for i in range(count):
            kind, flags = struct.unpack_from('<II', image, start + i * size)
            self.assertNotEqual(flags & 3, 3, 'a segment is writable and executable')
            stack |= kind == 0x6474e551
        self.assertTrue(stack)

    def test_examples(self):
        sources = sorted((ROOT / 'core/examples').rglob('*.asm'))
        self.assertGreaterEqual(len(sources), 11)
        for source in sources:
            with self.subTest(source=source.name):
                # Pin the timestamp for PE examples so two builds can be compared.
                options = ['-i', 'PE.Settings.Stamp = 0'] if source.stem.startswith('win') else []
                self.compare(source, *options, env={'INCLUDE': str(HEADERS)})

    def test_packages(self):
        packages = ROOT / 'packages'
        include = f"{packages / 'x86/include'};{packages / 'utility'}"
        sources = sorted(packages.rglob('*.asm'))
        self.assertGreaterEqual(len(sources), 42)
        for source in sources:
            with self.subTest(source=str(source.relative_to(packages))):
                init = ("include 'format/format.inc'" if source.parent.name == 'x32'
                        else 'PE.Settings.Stamp = 0')
                data, *_ = self.compare(source, '-i', 'define %t 0', '-i', init, code=None,
                                        env={'INCLUDE': include})
                if source.name == 'basecode.asm' and data:
                    (self.work / 'BASECODE.BIN').write_bytes(data)

    def test_diagnostics(self):
        # Messages of the 32-bit core are the plain format.
        for path in sorted((ROOT / 'tests/diagnostics').glob('*.asm')):
            text = path.read_text(encoding='utf-8')
            options = re.search(r'^; options: (.*)$', text, re.M)
            for extra in ((), ('-v1',), ('-v2', '-e9')):
                with self.subTest(name=path.name, options=extra):
                    arguments = [*(options[1].split() if options else ()), *extra]
                    *_, stderr = self.compare(path, *arguments, code=2)
                    result = run(self.vt, '-n', *arguments, path, cwd=self.work, code=2)
                    self.assertEqual(result.stderr, stderr)

    def test_defects(self):
        sys.path.insert(0, str(ROOT / 'tests'))
        import defects
        for case in sorted(defects.CASES.glob('*.asm')):
            with self.subTest(case=case.stem):
                record = defects.field(case.read_text(encoding='utf-8'), 'x86_64')
                result = defects.outcome(self.host, case, self.work, 20)
                self.assertTrue(defects.matches(record, result), result)

    def test_terminal(self):
        source = self.write('error.asm', "\tdb 'a text that is longer than the terminal, so that it "
                                         "has to be divided', undefined_name\n")
        plain = run(self.vt, '-n', source, cwd=self.work, code=2).stderr
        self.assertNotIn(b'\x1b', plain)
        forced = run(self.vt, '-n', '-c1', source, cwd=self.work, code=2).stderr
        self.assertIn(b'\x1b[', forced)
        for columns in (40, 80, 200):
            code, shown = run_on_terminal(self.vt, '-n', source, cwd=self.work, columns=columns,
                                          TERM='xterm')
            self.assertEqual(code, 2)
            self.assertIn(b'\x1b[', shown)
            lines = re.sub(r'\x1b\[[0-9;]*m', '', shown.decode()).splitlines()
            # Only the excerpt of the source is fitted, the terminal wraps the rest.
            excerpt = [line for line in lines if re.match(r'[ \d]+\|', line)]
            self.assertGreaterEqual(len(excerpt), 3)
            self.assertLessEqual(max(map(len, excerpt)), columns)
            self.assertIn('undefined_name', excerpt[1])
            self.assertEqual(excerpt[1].index('undefined_name'), excerpt[2].index('^'))
        for option, env in (('-c0', {'TERM': 'xterm'}), ('-n', {'TERM': 'xterm', 'NO_COLOR': '1'}),
                            ('-n', {'TERM': 'dumb'}), ('-n', {})):
            code, shown = run_on_terminal(self.vt, '-n', option, source, cwd=self.work, **env)
            self.assertEqual((code, shown.replace(b'\r\n', b'\n')), (2, plain), (option, env))

    def test_options(self):
        source = self.write('options.asm', 'db value\ndd later\nlater = 5\n')
        out = self.work / 'options.bin'
        expected = b'\x07\x05\0\0\0'
        for arguments in (['-i', 'value = 7'], ['-ivalue = 7'], ['-I', 'value = 3', '-i', 'value = value+4'],
                          ['-n', '-e', '5', '-p50', '-R', '100', '-v1', '-i', 'value = 7']):
            for order in ([*arguments, source, out], [source, *arguments, out], [source, out, *arguments]):
                out.unlink(missing_ok=True)
                run(self.host, *order, cwd=self.work)
                self.assertEqual(out.read_bytes(), expected)
        # Many commands, so that their buffer has to grow.
        commands = [x for i in range(2000) for x in ('-i', f'db {i % 256}')]
        run(self.host, *commands, '-i', 'value = 7', source, out, cwd=self.work)
        self.assertEqual(out.read_bytes(), bytes(i % 256 for i in range(2000)) + expected)
        for wrong in ([], ['-x', source], ['-e'], ['-e', source], ['-e0', source], ['-p', '5x', source],
                      ['-e4294967296', source], ['-v3', source], ['-nn', source], [source, out, 'more'],
                      ['-'], ['-c1', source], ['-i'], ['-n']):
            with self.subTest(wrong=wrong):
                self.assertIn(b'Usage:', run(self.host, *wrong, cwd=self.work, code=1).stdout)
        self.assertIn(b'    -c flag', run(self.vt, cwd=self.work, code=1).stdout)
        shown = run(self.host, '-i', 'value = 7', source, out, cwd=self.work).stdout
        self.assertRegex(shown, rb'^flat assembler  version g\.\S+ \(Linux x64\)\n2 passes, 5 bytes\.\n$')
        # The name of the output follows from the source, without an extension.
        run(self.host, '-i', 'value = 7', 'options.asm', cwd=self.work)
        self.assertEqual((self.work / 'options.bin').read_bytes(), expected)

    def test_include_paths(self):
        first, second = self.work / 'first', self.work / 'second \u00e9'
        for folder in (first, second):
            folder.mkdir()
        (second / 'part.inc').write_text("db 'part'\n")
        (first / 'nested.inc').write_text("include '..\\second \u00e9\\part.inc'\n", encoding='utf-8')
        source = self.write('paths.asm', "include 'part.inc'\ninclude 'first\\nested.inc'\n")
        paths = f'{first};{second}'
        data, *_ = self.compare(source, env={'INCLUDED': '/', 'INCLUD': '/', 'INCLUDE': paths})
        self.assertEqual(data, b'partpart')
        # Names of variables depend on the case of letters.
        for env in ({}, {'INCLUDE': ''}, {'include': paths}, {'INCLUDED': paths}):
            self.compare(source, code=2, env=env)

    def test_files(self):
        self.write('data.bin', bytes(range(256)))
        source = self.write('files.asm', "file 'data.bin':10,20\nfile 'data.bin':250\nfile 'data.bin'\n"
                                         "include '/dev/null'\n")
        self.compare(source)
        for text in ("file 'data.bin':250,7\n", "file 'absent.bin'\n", "include 'absent.inc'\n",
                     "include '" + 'x' * 5000 + "'\n", "include '" + 'y' * 300 + "'\n"):
            with self.subTest(text=text[:40]):
                source = self.write('wrong.asm', text)
                # A path beyond PATH_MAX is out of memory for the 32-bit host.
                if len(text) > 4096:
                    run(self.host, source, cwd=self.work, code=2)
                else:
                    self.compare(source, code=2)
        (self.work / 'folder').mkdir()
        for text in ("include 'folder'\n", "file 'folder'\n"):
            result = run(self.host, self.write('folder.asm', text), cwd=self.work, code=2)
            self.assertIn(b"'folder' not found", result.stderr.replace(str(self.work).encode() + b'/', b''))
        if os.geteuid():
            (self.work / 'data.bin').chmod(0)
            self.compare(self.write('denied.asm', "file 'data.bin'\n"), code=2)
        # A source that cannot be measured, and outputs that cannot be written
        source = self.write('small.asm', 'db 1\n')
        with subprocess.Popen([self.host, '-n', '/dev/stdin', self.work / 'x'], stdin=subprocess.PIPE,
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as proc:
            _, stderr = proc.communicate(b'db 1\n')
        self.assertEqual((proc.returncode, stderr[:6]), (2, b'Error:'), stderr)
        for out in ('/dev/full', self.work / 'folder', self.work / 'absent/out'):
            result = run(self.host, source, out, cwd=self.work, code=3)
            self.assertIn(b'failed to write the output file', result.stderr)

    def test_permissions(self):
        for umask in (0o22, 0o77, 0o02):
            before = os.umask(umask)
            try:
                for source, wanted in ((SOURCE, 0o777), (self.write('plain.asm', 'db 1\n'), 0o666)):
                    out = self.work / f'mode{umask}{source.stem}'
                    run(self.host, source, out, cwd=self.work)
                    self.assertEqual(out.stat().st_mode & 0o777, wanted & ~umask)
            finally:
                os.umask(before)

    def test_mapped_sources(self):
        out = self.work / 'mapped.bin'
        run(self.host, '-m', SOURCE, out, cwd=self.work)
        self.assertEqual(out.read_bytes(), self.host.read_bytes())
        # End the file exactly on a page, and with everything that looks ahead.
        for tail in (b'1', b'1\r', b'1\n', b'1\r\n', b'1\0bad', b'1\x1abad', b'"' + b'x' * 4096 + b'"',
                     b"'it''s'", b"'broken"):
            with self.subTest(tail=tail[-8:]):
                source = self.write('tail.asm', b' ' * (65536 - 3 - len(tail)) + b'db ' + tail)
                code = 2 if tail == b"'broken" else 0
                data, _, _, stderr = self.compare(source, code=code)
                out.unlink(missing_ok=True)
                result = run(self.host, '-n', '-m', source, out, cwd=self.work, code=code)
                self.assertEqual(result.stderr, stderr)
                if not code:
                    self.assertEqual(out.read_bytes(), data)

    def test_address_space_limits(self):
        # Build machines and containers limit the address space.
        out = self.work / 'limited'
        for limit in (1 << 28, 1 << 30, 8 * GIB, 32 * GIB, 64 * GIB, 100 * GIB):
            with self.subTest(limit=limit >> 20):
                run(self.host, SOURCE, out, cwd=self.work, limit=limit)
                self.assertEqual(out.read_bytes(), self.host.read_bytes())
        source = self.write('grow.asm', 'virtual\n\trepeat 1 shl 20\n\t\temit 4096: 1\n\tend repeat\n'
                                        'end virtual\n')
        for limit in (1 << 22, 1 << 24, 1 << 28, 1 << 30):
            with self.subTest(limit=limit >> 20):
                result = run(self.host, source, cwd=self.work, limit=limit, code=3)
                self.assertIn(b'not enough memory', result.stderr)
        # One workspace beyond the size that such a limit permits
        source = self.write('wide.asm', 'x = 1 shl (1 shl 30)\n')
        run(self.host, source, cwd=self.work)
        run(self.host, source, cwd=self.work, limit=1 << 29, code=3)

    def test_large_files(self):
        big = self.work / 'big.bin'
        with big.open('wb') as stream:
            stream.truncate(5 * GIB)
            stream.seek(5 * GIB - 8)
            stream.write(b'the end!')
        source = self.write('tail.asm', f"file 'big.bin':{5 * GIB - 8}\nfile 'big.bin':{5 * GIB - 8},3\n")
        out = self.work / 'out.bin'
        run(self.host, source, out, cwd=self.work)
        self.assertEqual(out.read_bytes(), b'the end!the')
        # More than one call can transfer, both to read and to write
        source = self.write('most.asm', f"file 'big.bin':{5 * GIB // 2}\n")
        run(self.host, source, out, cwd=self.work)
        with out.open('rb') as stream:
            stream.seek(-8, os.SEEK_END)
            self.assertEqual((stream.tell() + 8, stream.read()), (5 * GIB // 2, b'the end!'))
        out.unlink()
        source = self.write('areas.asm', 'repeat 5\n\tvirtual\n\t\trb 1 shl 30\n\t\tdb %\n'
                                         '\t\tload x:1 from $$ + 1 shl 30\n\t\tassert x = %\n'
                                         '\tend virtual\nend repeat\n')
        run(self.host, source, cwd=self.work)

    def test_memory_discipline(self):
        probe = self.work / 'probe'
        run(self.host, '-i', 'VERIFY_MEMORY = 1', SOURCE, probe, cwd=self.work)
        out = self.work / 'out'
        for source, expected in ((SOURCE, self.host), (WINDOWS, ROOT / 'fasmg.exe')):
            run(probe, source, out, cwd=self.work)
            self.assertEqual(out.read_bytes(), expected.read_bytes())

    def test_allocator(self):
        # Blocks of all classes are released and used again between passes.
        rng = random.Random(1)
        lines = ['org 0'] + [f'virtual at 0\n a{i}:: db {rng.choice([1, 40, 900, 1100, 5000, 70000, 300000])}'
                             f' dup {i % 250}\nend virtual' for i in range(400)]
        lines += [f'load x:1 from a{i}:0\ndb x\nstore 1:1 at a{i}:0' for i in range(400)]
        lines += [f'v{i} = later shl {rng.randrange(1, 60000)}' for i in range(300)]
        source = self.write('blocks.asm', '\n'.join(lines) + '\ndd later\nlater = 1\n')
        data, *_ = self.compare(source)
        self.assertEqual(data[:400], bytes(i % 250 for i in range(400)))

    def test_interrupted_calls(self):
        # Stopping and continuing must not break a transfer.
        out = self.work / 'out'
        with subprocess.Popen([self.host, WINDOWS, out], stdout=subprocess.DEVNULL) as proc:
            while proc.poll() is None:
                proc.send_signal(signal.SIGSTOP)
                proc.send_signal(signal.SIGCONT)
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(out.read_bytes(), (ROOT / 'fasmg.exe').read_bytes())


def main():
    arguments = sys.argv[1:]
    if os.name == 'nt':
        raise SystemExit(run_in_wsl(arguments))
    if '--fuzz' not in arguments:
        unittest.main(verbosity=2)
    # The rest of the arguments is for tests/fuzz.py, like --memory or --seed.
    place = arguments.index('--fuzz')
    seconds = arguments[place + 1]
    del arguments[place:place + 2]
    Linux.setUpClass()
    try:
        raise SystemExit(subprocess.run(
            [sys.executable, ROOT / 'tests/fuzz.py', '--candidate', Linux.host, '--reference',
             Linux.reference, '--seconds', seconds, *arguments]).returncode)
    finally:
        Linux.tearDownClass()


if __name__ == '__main__':
    main()
