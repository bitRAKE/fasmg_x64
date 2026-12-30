"""Self-host, ABI and edge cases for the Windows Zen 4 console builds.

Run build.ps1 -Target Zen4 first. The machine must support the target ISA.
"""
import unittest

import diagnostics
import win64

BUILD = win64.ROOT / 'build'
VT = BUILD / 'fasmg_vt_zen4.exe'


class Zen4(win64.WindowsAMD64):
    host = BUILD / 'fasmg_zen4.exe'
    source = win64.SOURCE64.with_name('fasmg_zen4.asm')
    profile = ('-i', 'FASMG_ZEN4 = 1')

    def test_targets(self):
        for image, source in ((self.host, self.source), (VT, self.source.with_name('fasmg_vt_zen4.asm'))):
            with self.subTest(image=image):
                self.assertEqual(self.compare(source)[0], image.read_bytes())

    def test_name_masks(self):
        # BZHI's count uses only the low byte. Include names of 256 bytes
        # and above and true FNV collisions at both sides of the mask boundary.
        lines, expected = [], bytearray()
        for n in (1, 2, 7, 31, 32, 33, 63, 64, 65, 255, 256, 257, 512):
            name = 'a' * n
            lines.extend((f'{name}? := 23', f'db {name}, {name.upper()}'))
            expected.extend((23, 23))
        for n in (0, 48, 49, 50, 241, 242):
            a, b = (stem + 'x' * n for stem in ('colb6336bc8b860', 'col870b7371502e'))
            lines.extend((f'{a} := 11', f'{b} := 19', f'db {b},{a}'))
            expected.extend((19, 11))
        source = self.work / 'names.asm'
        source.write_text('\n'.join(lines))
        self.assertEqual(self.compare(source)[0], bytes(expected))

    def test_masked_eof(self):
        # All final mask lengths, with and without a closing quote, on a
        # 64 KiB view. A partial vector must never need a padding byte.
        probe = self.work / 'mapped.exe'
        self.run_assembler('-i', 'VERIFY_MAPPING = 1', self.source, probe)
        source = self.work / 'last.asm'
        out = self.work / 'last.bin'
        for n in range(64):
            value = b'a' * 80 + b'x' * n
            for suffix in (b"'", b''):
                with self.subTest(n=n, suffix=suffix):
                    source.write_bytes((b"db '" + value + suffix).rjust(65536))
                    result = self.run_assembler('-m', source, out, exe=probe, code=0 if suffix else 2)
                    if suffix:
                        self.assertEqual(out.read_bytes(), value)
                    else:
                        ref = self.run_assembler(source, out, exe=win64.NATIVE, code=2)
                        self.assertEqual((result.stdout, result.stderr), (ref.stdout, ref.stderr))


if __name__ == '__main__':
    diagnostics.NATIVE, diagnostics.VT = Zen4.host, VT
    Diagnostics = diagnostics.Diagnostics
    unittest.main(verbosity=2)
