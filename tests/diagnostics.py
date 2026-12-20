"""Tests for error reporting in the x86_64 core. Uses only Python 3.

Every source in tests/diagnostics names the message it must produce in a line
"; expect: ..." and may add "; options: ...". Pass --show to view all of them
in this terminal with fasmg-vt.exe, or --show NAME for matching names. Further
options go to the assembler, as in --show nested -v1.
"""
import ctypes
from ctypes import wintypes
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[1]
CASES = Path(__file__).resolve().with_suffix('')
REFERENCE = ROOT / 'core/fasmg.exe'
NATIVE = ROOT / 'fasmg.exe'
VT = ROOT / 'fasmg-vt.exe'
MESSAGES = ROOT / 'core/x86_64/messages.inc'
SGR = re.compile(rb'\x1b\[[0-9;]*m')


def cases():
    for path in sorted(CASES.glob('*.asm')):
        text = path.read_text(encoding='utf-8')
        options = re.search(r'^; options: (.*)$', text, re.M)
        yield path, re.search(r'^; expect: (.*)$', text, re.M)[1], options[1].split() if options else []


def run(exe, *args, cwd=CASES, **env):
    env = {**os.environ, 'INCLUDE': '', 'NO_COLOR': '', **env}
    with tempfile.TemporaryDirectory() as work:
        return subprocess.run([exe, '-n', *args, Path(work) / 'out.bin'], cwd=cwd, env=env,
                              timeout=60, capture_output=True)


def run_console(exe, *args, columns=80, **env):
    """Run in a pseudoconsole. Return the exit code and what a terminal receives."""
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreatePseudoConsole.argtypes = [wintypes.DWORD, wintypes.HANDLE, wintypes.HANDLE,
                                      wintypes.DWORD, ctypes.POINTER(ctypes.c_void_p)]
    k.ClosePseudoConsole.argtypes = [ctypes.c_void_p]
    k.ClosePseudoConsole.restype = None
    k.UpdateProcThreadAttribute.argtypes = [ctypes.c_void_p, wintypes.DWORD, ctypes.c_size_t,
                                            ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p,
                                            ctypes.c_void_p]

    class StartupInfo(ctypes.Structure):
        _fields_ = [('cb', wintypes.DWORD), ('names', ctypes.c_void_p * 3),
                    ('sizes', wintypes.DWORD * 8), ('show', wintypes.WORD * 2),
                    ('reserved', ctypes.c_void_p), ('handles', wintypes.HANDLE * 3),
                    ('attributes', ctypes.c_void_p)]

    class ProcessInformation(ctypes.Structure):
        _fields_ = [('process', wintypes.HANDLE), ('thread', wintypes.HANDLE),
                    ('pid', wintypes.DWORD), ('tid', wintypes.DWORD)]

    def check(ok):
        if not ok:
            raise ctypes.WinError(ctypes.get_last_error())

    pipes = [wintypes.HANDLE() for _ in range(4)]
    check(k.CreatePipe(ctypes.byref(pipes[0]), ctypes.byref(pipes[1]), None, 0))
    check(k.CreatePipe(ctypes.byref(pipes[2]), ctypes.byref(pipes[3]), None, 0))
    console = ctypes.c_void_p()
    if k.CreatePseudoConsole(columns | 200 << 16, pipes[0], pipes[3], 0, ctypes.byref(console)):
        raise unittest.SkipTest('pseudoconsole unavailable')
    k.CloseHandle(pipes[0])
    k.CloseHandle(pipes[3])
    output = bytearray()

    def drain():
        block = ctypes.create_string_buffer(65536)
        count = wintypes.DWORD()
        while k.ReadFile(pipes[2], block, len(block), ctypes.byref(count), None) and count.value:
            output.extend(block.raw[:count.value])

    reader = threading.Thread(target=drain, daemon=True)
    reader.start()
    size = ctypes.c_size_t()
    k.InitializeProcThreadAttributeList(None, 1, 0, ctypes.byref(size))
    attributes = ctypes.create_string_buffer(size.value)
    check(k.InitializeProcThreadAttributeList(attributes, 1, 0, ctypes.byref(size)))
    check(k.UpdateProcThreadAttribute(attributes, 0, 0x20016, console, 8, None, None))
    info = StartupInfo()
    info.cb = ctypes.sizeof(info)
    info.show[0] = 0x100        # STARTF_USESTDHANDLES with nulls: do not inherit the pipes
    info.sizes[7] = 0x100
    info.attributes = ctypes.cast(attributes, ctypes.c_void_p)
    process = ProcessInformation()
    variables = {**os.environ, 'INCLUDE': '', 'NO_COLOR': '', **env}
    block = ctypes.create_unicode_buffer(''.join(f'{a}={b}\0' for a, b in variables.items()) + '\0')
    command = ctypes.create_unicode_buffer(subprocess.list2cmdline([str(exe), '-n', *args]))
    check(k.CreateProcessW(None, command, None, None, False, 0x80400, block, str(CASES),
                           ctypes.byref(info), ctypes.byref(process)))
    code = wintypes.DWORD()
    k.WaitForSingleObject(process.process, 30000)
    k.GetExitCodeProcess(process.process, ctypes.byref(code))
    k.CloseHandle(process.thread)
    k.CloseHandle(process.process)
    k.ClosePseudoConsole(console)
    reader.join(10)
    k.CloseHandle(pipes[1])
    k.CloseHandle(pipes[2])
    return code.value, bytes(output)


class Diagnostics(unittest.TestCase):
    def render(self, name, *options, **env):
        result = run(VT, '-c1', *options, CASES / name, **env)
        self.assertEqual(result.returncode, 2)
        return SGR.sub(b'', result.stderr).decode().replace('\r\n', '\n')

    def test_plain_parity(self):
        # Scripts parse this text. Compare bytes with the Win32 reference.
        for path, message, options in cases():
            for extra in ([], ['-v1'], ['-e100'], ['-e100', '-v2']):
                expected = run(REFERENCE, *options, *extra, path)
                for exe in (NATIVE, VT):
                    with self.subTest(source=path.name, options=extra, exe=exe.name):
                        result = run(exe, *options, *extra, path)
                        self.assertEqual((result.returncode, result.stdout, result.stderr),
                                         (2, expected.stdout, expected.stderr))
                        self.assertIn(message.encode(), result.stderr)

    def test_message_coverage(self):
        # Every message other than a read failure, which needs a locked file.
        text = MESSAGES.read_text()
        templates = re.findall(r'^_\w+ db "(.*)",0$', text, re.M)
        self.assertGreater(len(templates), 30)
        expected = [message for _, message, _ in cases()]
        missing = [t for t in templates
                   if not any(re.search(re.sub(r'%[si]', '.*', re.sub(r'([()])', r'\\\1', t)), e)
                              for e in expected)]
        self.assertEqual(missing, ["error reading file '%s'"])

    def test_read_failure(self):
        import msvcrt
        with tempfile.TemporaryDirectory() as work:
            source = Path(work) / 'locked.asm'
            source.write_text('db 1\n' * 10)
            with source.open('rb') as stream:
                msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 20)
                expected = run(REFERENCE, source)
                for exe in (NATIVE, VT):
                    result = run(exe, source)
                    self.assertIn(b'error reading file', result.stderr)
                    self.assertEqual(result.stderr, expected.stderr)
                # Closing the file releases the lock.

    def test_terminal_text(self):
        for path, message, options in cases():
            with self.subTest(source=path.name):
                text = self.render(path.name, *options)
                self.assertNotRegex(text, r'[\x00-\x09\x0b-\x1f\x7f-\x9f]')
                headline = message.replace('Custom error', 'custom error')
                if not headline.startswith('custom error'):
                    headline = 'error: ' + headline
                self.assertTrue(text.startswith(headline), text[:200])
                lines = text.split('\n')
                self.assertTrue(all(len(line) < 100 for line in lines), text)
                # Carets stay below the text of the preceding row.
                for above, line in zip(lines, lines[1:]):
                    if re.fullmatch(r' *\| [ ^]*\^[ ^]*', line):
                        self.assertLessEqual(len(line.rstrip()), len(above) + 1, text)

    def test_marks(self):
        expected = {
            'undefined-symbol': 'countr', 'undefined-in-namespace': 'hieght',
            'value-out-of-range': '256', 'illegal-instruction': 'mvo',
            'assertion-failed': '$ = 4', 'misused-variable-term': 'eax + 1',
            'invalid-argument': '5 6', 'conflicting-definition': 'item',
            'cannot-apply-to-constant': 'value', 'missing-end-quote': "'unterminated",
            'unexpected-instruction': 'end if', 'nested-macros': 'undefined_size',
            'long-line': 'absent', 'line-continuation': 'absent', 'missing-argument': '',
            'unicode-text': "'gr\u00fc\u00dfe \u6e90' = 'x'", 'nested-include': 'inner'}
        for name, token in expected.items():
            with self.subTest(source=name):
                lines = self.render(name + '.asm').split('\n')
                index = next(i for i, line in enumerate(lines) if re.fullmatch(r' *\| [ ^]*\^', line))
                first = lines[index].index('^')
                self.assertEqual(lines[index].count('^'), lines[index].rindex('^') - first + 1)
                self.assertEqual(lines[index - 1][first:lines[index].rindex('^') + 1].rstrip(), token)

    def test_no_misleading_marks(self):
        # The position is unknown when an evaluator finds the error.
        for name in ('indeterminate-result', 'nonlinear-polynomial', 'custom-error', 'calm-error'):
            self.assertNotIn('^', self.render(name + '.asm'))

    def test_styles(self):
        result = run(VT, '-c1', 'undefined-symbol.asm')
        self.assertEqual(result.stdout, b'')
        self.assertIn(b'\x1b[0;1;31merror', result.stderr)
        self.assertIn(b'\x1b[0;32m; a misspelled name', result.stderr)
        self.assertEqual(SGR.findall(result.stderr)[-1], b'\x1b[m')
        for option in ('-c2', '-cx', '-c'):
            self.assertEqual(run(VT, option, 'undefined-symbol.asm').returncode, 1)
        self.assertEqual(run(NATIVE, '-c1', 'undefined-symbol.asm').returncode, 1)

    def test_stack_folding(self):
        text = self.render('stack-limit.asm', '-r100')
        self.assertEqual(text.count('= in macro descend [2]'), 7)
        self.assertIn('92 more frames', text)
        text = self.render('stack-limit.asm', '-r100', '-v1')
        self.assertEqual(text.count('in macro descend [2]'), 99)

    def test_verbose_stack(self):
        # -v1 has to show a source line for exactly the entries which have one
        # in plain output, and the default has to agree as well.
        changed = set()
        for path, _, options in cases():
            shown = []
            for extra in ([], ['-v1']):
                with self.subTest(source=path.name, options=extra):
                    plain = run(NATIVE, *options, *extra, path).stderr.decode()
                    plain = [int(n) for n in re.findall(r'\[(\d+)\]:\r\n\t', plain)]
                    text = self.render(path.name, *options, *extra)
                    lines = [int(n) for n in re.findall(r'^ *(\d+) \| ', text, re.M)]
                    if path.stem == 'line-continuation':
                        lines = lines[:1]
                    self.assertEqual(lines, plain)
                    shown.append(lines)
            if shown[0] != shown[1]:
                changed.add(path.stem)
        self.assertEqual(changed, {'custom-error', 'nested-include', 'nested-macros',
                                   'stack-limit', 'control-characters'})

    def test_limits(self):
        with tempfile.TemporaryDirectory() as work:
            source = Path(work) / 'flood.asm'
            source.write_text('bad line\n' * 5000)
            text = self.render(source, '-e7')
            self.assertEqual(text.count('error: illegal'), 7)
            self.assertIn('\n4993 more not shown', text)
            for exe in (NATIVE, VT):
                self.assertEqual(run(exe, '-e5000', source).stderr,
                                 run(REFERENCE, '-e5000', source).stderr)
            # Errors of an abandoned pass must leave no trace.
            source.write_text('if ~ defined later\nbad line\nbad line\nend if\ndd later\nlater = 1\n')
            for exe in (NATIVE, VT):
                result = run(exe, '-e9', source)
                self.assertEqual((result.returncode, result.stderr), (0, b''))
            # Text wider than any buffer, without breaking a UTF-8 sequence.
            source.write_text("err '" + '\u6e90' * 20000 + "', 13, 10, 'second', 10\n", encoding='utf-8')
            text = self.render(source)
            self.assertTrue(text.startswith('custom error: ' + '\u6e90' * 20000 + '\nsecond\n'))
            source.write_text('dd ' + '1 + ' * 300000 + '1, missing\n')
            self.assertIn("'missing' is undefined", self.render(source))

    def test_fatal_errors(self):
        with tempfile.TemporaryDirectory() as work:
            source = Path(work) / 'loop.asm'
            source.write_text('db next-$\nnext:\n')
            result = run(VT, '-c1', '-p1', source)
            self.assertEqual(result.returncode, 2)
            self.assertIn(b'could not generate code', result.stderr)
            self.assertIn(b'-p raises the limit', result.stderr)
            for exe in (NATIVE, VT):
                self.assertEqual(run(exe, '-p1', source).stderr, run(REFERENCE, '-p1', source).stderr)

    def test_console(self):
        code, text = run_console(VT, 'undefined-symbol.asm')
        self.assertEqual(code, 2)
        self.assertIn(b'\x1b[', text)
        self.assertIn(b'-->', text)
        self.assertIn(b'countr', text)
        # Opting out gives the plain text even on a terminal.
        for options, env in ((['-c0'], {}), ([], {'NO_COLOR': '1'})):
            code, text = run_console(VT, *options, 'undefined-symbol.asm', **env)
            self.assertEqual(code, 2)
            self.assertIn(b'Processed:', text)
            self.assertNotIn(b'-->', text)
        # UTF-8 arrives intact whatever the output code page is, and the
        # window follows the width of the terminal.
        self.assertIn('gr\u00fc\u00dfe \u6e90'.encode(), run_console(VT, 'unicode-text.asm')[1])
        self.assertIn(b'absent', run_console(VT, 'long-line.asm', columns=50)[1])


def show(pattern, *extra):
    for path, _, options in cases():
        if pattern in path.name:
            print(f'\n\x1b[0;7m {path.name} \x1b[m', flush=True)
            subprocess.run([VT, '-n', '-c1', *options, *extra, path.name, os.devnull], cwd=CASES)


if __name__ == '__main__':
    if sys.argv[1:2] == ['--show']:
        names = sys.argv[2:]
        show(names.pop(0) if names and not names[0].startswith('-') else '', *names)
    else:
        unittest.main(verbosity=2)
