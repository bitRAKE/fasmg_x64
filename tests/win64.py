"""Regression tests for the Windows AMD64 fasmg host. Uses only Python 3."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'fasmg.exe'
REFERENCE = ROOT / 'core/fasmg.exe'
HEADERS = ROOT / 'core/examples/x86/include'


class WindowsAMD64(unittest.TestCase):
    def setUp(self):
        build = ROOT / 'build'
        build.mkdir(exist_ok=True)
        temp = tempfile.TemporaryDirectory(dir=build, prefix='test with spaces ')
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name)

    def run_assembler(self, *args, code=0, exe=NATIVE, include=HEADERS):
        result = subprocess.run(
            [exe, '-n', *args], cwd=self.work, timeout=60, capture_output=True,
            env=dict(os.environ, INCLUDE=str(include)))
        self.assertEqual(result.returncode, code, (result.args, result.stdout[:256],
                                                   result.stderr[:512]))
        return result

    def compare(self, source, *options):
        files = []
        for exe, name in [(REFERENCE, 'reference.bin'), (NATIVE, 'native.bin')]:
            dest = self.work / name
            if dest.exists():
                dest.unlink()
            result = self.run_assembler(*options, source, dest, exe=exe)
            self.assertEqual(result.stderr, b'')
            files.append((dest.read_bytes(), result.stdout))
        self.assertEqual(files[0], files[1], str(source))
        return files[1]

    def test_examples(self):
        sources = sorted((ROOT / 'core/examples').rglob('*.asm'))
        self.assertGreaterEqual(len(sources), 11)
        for src in sources:
            with self.subTest(source=src.name):
                # Pin the timestamp for PE examples so two builds can be compared.
                options = ['-i', 'PE.Settings.Stamp = 0'] if src.stem.startswith('win') else []
                self.compare(src, *options)

    def test_build_hosts(self):
        for host in ['linux', 'linux/x64', 'windows', 'windows/x64']:
            with self.subTest(host=host):
                binary, _ = self.compare(ROOT / 'core/source' / host / 'fasmg.asm')
                if host == 'windows/x64':
                    self.assertEqual(binary, NATIVE.read_bytes())

    def test_options_and_include(self):
        inc = self.work / 'include path'
        inc.mkdir()
        (inc / 'constants.inc').write_text('db x, y, x+y')
        (self.work / 'input file.asm').write_text(
            "include 'constants.inc'\ndisplay 'done'\n")
        result = self.run_assembler('-i', 'x = 5', '-i', 'y = 37', '-v', '1',
                                    '-e2', '-r100', '-p10', 'input file.asm',
                                    'out file.bin', include=inc)
        self.assertEqual(result.stdout, b'done\r\n')
        self.assertEqual((self.work / 'out file.bin').read_bytes(), bytes([5, 37, 42]))

    def test_file_and_arenas(self):
        data = bytes(range(256)) * 64
        (self.work / 'input data').write_bytes(data)
        src = self.work / 'test.asm'
        src.write_text("file 'input data':4093,8201\ndb 8000000 dup 5Ah\n")
        binary, _ = self.compare(src)
        self.assertEqual(binary, data[4093:12294] + b'Z' * 8000000)

    def test_display_chunks(self):
        src = self.work / 'test.asm'
        src.write_text("repeat 4096\n display '0123456789abcdef'\nend repeat\n")
        _, text = self.compare(src)
        self.assertEqual(text, b'0123456789abcdef' * 4096 + b'\r\n')

    def test_pass_limit(self):
        src = self.work / 'test.asm'
        src.write_text('db next-$\nnext:\n')
        result = self.run_assembler('-p1', src, 'out', code=2)
        self.assertIn(b'allowed number of passes', result.stderr)
        self.assertFalse((self.work / 'out').exists())
        self.assertEqual(self.compare(src)[0], b'\x01')

    def test_failures(self):
        self.assertIn(b'Usage:', self.run_assembler('-p0', code=1).stdout)
        self.assertIn(b'Error:', self.run_assembler('missing.asm', code=2).stderr)
        (self.work / 'bad.asm').write_text("err 'expected diagnostic'\n")
        result = self.run_assembler('bad.asm', 'out', code=2)
        self.assertIn(b'expected diagnostic', result.stderr)
        self.assertFalse((self.work / 'out').exists())
        (self.work / 'ok.asm').write_text('db 1')
        result = self.run_assembler('ok.asm', 'missing/out.bin', code=3)
        self.assertIn(b'failed to write', result.stderr)


if __name__ == '__main__':
    unittest.main(verbosity=2)
