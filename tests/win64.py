"""Regression tests for both Windows AMD64 fasmg hosts. Uses only Python 3."""
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'fasmg.exe'
WIN32X64 = ROOT / 'fasmg-win32x64.exe'
SOURCE32X64 = ROOT / 'core/x86_32/windows/x64/fasmg.asm'
REFERENCE = ROOT / 'core/fasmg.exe'
HEADERS = ROOT / 'core/examples/x86/include'
SOURCE64 = ROOT / 'core/x86_64/windows/fasmg.asm'


class WindowsHost:
    def setUp(self):
        build = ROOT / 'build'
        build.mkdir(exist_ok=True)
        temp = tempfile.TemporaryDirectory(dir=build, prefix='test with spaces ')
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name)

    def run_assembler(self, *args, code=0, exe=None, include=HEADERS):
        result = subprocess.run(
            [exe or self.host, '-n', *args], cwd=self.work, timeout=60, capture_output=True,
            env=dict(os.environ, INCLUDE=str(include)))
        self.assertEqual(result.returncode, code, (result.args, result.stdout[:256],
                                                   result.stderr[:512]))
        return result

    def compare(self, source, *options, include=HEADERS):
        files = []
        for exe, name in [(REFERENCE, 'reference.bin'), (self.host, 'native.bin')]:
            dest = self.work / name
            if dest.exists():
                dest.unlink()
            result = self.run_assembler(*options, source, dest, exe=exe, include=include)
            self.assertEqual(result.stderr, b'')
            files.append((dest.read_bytes(), result.stdout))
        self.assertEqual(files[0], files[1], str(source))
        return files[1]

    def test_deep_source_context(self):
        # Cross the original 4,000-byte source stack several times and
        # exercise snapshot/restore while all of the parents are live.
        src = self.work / 'nested.asm'
        src.write_text('macro descend: n\n if n > 0\n  descend n-1\n end if\n'
                       ' db 42\nend macro\ndescend 350\n')
        data, _ = self.compare(src, '-r500')
        self.assertEqual(data, b'*' * 351)

    def test_namespace_traversal(self):
        # The first pair shares 18 low FNV-1a bits. The second pair has
        # the same full hash (0x4afdb298) and length. Exercise every slot
        # at each level, nested namespaces and multipass traversal.
        names = ['name06722', 'name02599', 'colb6336bc8b860', 'col870b7371502e']
        names.extend(f'slot{i:04d}' for i in range(2048))
        lines = ['namespace outer']
        for level in range(12):
            lines += [f'dd future{level}', f'namespace child{level}']
        lines += [f'dd {name}' for name in names]
        lines += [f'{name} = {n}' for n, name in enumerate(names)]
        for level in reversed(range(12)):
            lines += ['end namespace', f'future{level} = {level}']
        lines += ['end namespace']
        source = self.work / 'slots.asm'
        source.write_text('\n'.join(lines))
        data, _ = self.compare(source)
        self.assertEqual(data, b''.join(struct.pack('<I', i)
                                        for i in [*range(12), *range(len(names))]))

    def test_packages(self):
        packages = ROOT / 'packages'
        include = os.pathsep.join(map(str, [packages / 'x86/include', packages / 'utility']))
        sources = sorted(packages.rglob('*.asm'))
        self.assertGreaterEqual(len(sources), 42)
        for src in sources:
            with self.subTest(source=src.relative_to(packages)):
                # PE resources also use %t separately from the file header.
                init = ("include 'format/format.inc'" if src.parent.name == 'x32'
                        else 'PE.Settings.Stamp = 0')
                data, _ = self.compare(src, '-i', 'define %t 0', '-i', init, include=include)
                if src.name == 'basecode.asm':
                    (self.work / 'BASECODE.BIN').write_bytes(data)

    def test_wide_integer_to_float(self):
        # The first 16 bytes of precision and a 4-byte rounding tail
        # leave a variable number of low bytes to scan, starting at 21.
        values = [sign * ((1 << bit) + 1) for bit in (128, 144, 152, 160, 161, 512, 1000)
                  for sign in (1, -1)]
        src = self.work / 'wide.asm'
        src.write_text('\n'.join(f'dq ({value}) + 0.0' for value in values))
        data, _ = self.compare(src)
        self.assertEqual(data, b''.join(struct.pack('<d', float(n)) for n in values))

    def test_mantissa_products(self):
        # Check the low bits of the internal 128-bit result before it is
        # reduced to a standard floating-point format. Include both orders
        # because the reference accumulates partial products in order.
        rng = random.Random(314159)
        cases = ['dqq trunc (3335.456e51)']
        for i in range(512):
            a = (rng.getrandbits(127) | (1 << 127) | 1)
            b = (rng.getrandbits(127) | (1 << 127) | 1)
            if i < 128:
                a = (a >> i) << i
                shift = 127 - i
                b = (b >> shift) << shift
            for x, y in ((a, b), (b, a)):
                cases.append(f'dqq trunc (({x} + 0.0) * ({y} + 0.0))')
        for exponent in range(-120, 121):
            cases.append(f'ddq (1.234567890123456789e{exponent}) * (-8.7654321e{-exponent})')
        source = self.work / 'mantissa.asm'
        source.write_text('\n'.join(cases))
        data, _ = self.compare(source)
        self.assertEqual(len(data), 1025 * 32 + 241 * 16)

    def test_arithmetic(self):
        rng = random.Random(17)
        rand = rng.randrange
        expressions = []
        for op in ['+', '-', '*', '/', 'mod', 'xor', 'and', 'or', 'shl', 'shr']:
            for i in range(450):
                bits = 114 if i % 3 else 32
                a = rand(-2**bits, 2**bits)
                b = rand(112) if op in ('shl', 'shr') else rand(-2**112, 2**112)
                expressions.append(f'dqq ({a}) {op} ({b})')
        for op in ['+', '-', '*', '/']:
            for _ in range(300):
                a, b = (f'{rng.uniform(-100, 100):.8f}e{rand(-40, 40)}' for _ in range(2))
                expressions.append(f'dq ({a}) {op} ({b})')
        expressions.extend(f'dqq -({1 << i})' for i in range(250))
        for _ in range(200):
            expressions.append(f'dqq trunc ({rand(-10000, 10000)}.456e{rand(-10, 65)})')
        source = self.work / 'arithmetic.asm'
        source.write_text('\n'.join(expressions))
        self.compare(source)


    def test_literal_blocks(self):
        # Put closing quotes, escapes, control bytes and high bytes at
        # each possible position in and around several 16-byte blocks.
        src = self.work / 'literals.asm'
        lines = []
        expected = bytearray()
        for quote in (b"'", b'"'):
            for size in range(97):
                for tail in (b'', quote + b'a' * 35, b'\t\x80\xff' + b'x' * 32):
                    value = b'x' * size + tail
                    lines.append(b'db ' + quote + value.replace(quote, quote * 2) + quote)
                    expected.extend(value)
        src.write_bytes(b'\r\n'.join(lines))
        self.assertEqual(self.compare(src)[0], bytes(expected))

    def test_literal_termination(self):
        src = self.work / 'broken.asm'
        for index, ending in enumerate((b'', b'\x00', b'\x1a', b'\n', b'\r', b'\r\n')):
            src.write_bytes(b"db '" + b'x' * (47 + index) + ending + b';' * (32 if ending else 0))
            result = self.run_assembler(src, 'broken.bin', code=2)
            reference = self.run_assembler(src, 'broken.bin', exe=REFERENCE, code=2)
            self.assertEqual(result.stderr, reference.stderr)
            self.assertEqual(result.stdout, reference.stdout)

    def test_examples(self):
        sources = sorted((ROOT / 'core/examples').rglob('*.asm'))
        self.assertGreaterEqual(len(sources), 11)
        for src in sources:
            with self.subTest(source=src.name):
                # Pin the timestamp for PE examples so two builds can be compared.
                options = ['-i', 'PE.Settings.Stamp = 0'] if src.stem.startswith('win') else []
                self.compare(src, *options)

    def test_build_hosts(self):
        for host in ['linux', 'linux/x64', 'windows']:
            with self.subTest(host=host):
                self.compare(ROOT / 'core/x86_32' / host / 'fasmg.asm')
        binary, _ = self.compare(SOURCE32X64)
        self.assertEqual(binary, WIN32X64.read_bytes())
        binary, _ = self.compare(SOURCE64)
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

    def test_file_above_4g(self):
        import ctypes
        import msvcrt

        with (self.work / 'sparse.bin').open('wb') as stream:
            handle = ctypes.c_void_p(msvcrt.get_osfhandle(stream.fileno()))
            returned = ctypes.c_ulong()
            # FSCTL_SET_SPARSE must succeed before extending the file.
            if not ctypes.windll.kernel32.DeviceIoControl(
                    handle, 0x900C4, None, 0, None, 0, ctypes.byref(returned), None):
                self.skipTest('Sparse files unavailable on this volume')
            stream.seek(2**32 - 4)
            stream.write(b'abcdefghijk')
        src = self.work / 'test.asm'
        src.write_text("file 'sparse.bin':4294967294,6\n"
                       "file 'sparse.bin':4294967298\n"
                       "file 'sparse.bin':4294967292,7\n")
        self.assertEqual(self.compare(src)[0], b'cdefghghijkabcdefg')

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


class Windows32x64(WindowsHost, unittest.TestCase):
    host = WIN32X64

    def test_fixed_image(self):
        image = self.host.read_bytes()
        pe, = struct.unpack_from('<I', image, 0x3c)
        self.assertEqual(struct.unpack_from('<4sH', image, pe), (b'PE\0\0', 0x8664))
        opt = pe + 24
        self.assertEqual(struct.unpack_from('<H', image, opt)[0], 0x20b)
        self.assertEqual(struct.unpack_from('<Q', image, opt + 24)[0], 0x400000)
        self.assertEqual(struct.unpack_from('<H', image, opt + 70)[0] & 0x160, 0x100)
        self.assertEqual(struct.unpack_from('<II', image, opt + 112 + 5 * 8), (0, 0))


class WindowsAMD64(WindowsHost, unittest.TestCase):
    host = NATIVE
    source = SOURCE64
    profile = ()

    def test_growing_output_table(self):
        # Fill several commit regions and reuse their definitions on pass 2.
        source = self.work / 'areas.asm'
        source.write_text('dd later\nrepeat 9000\norg 0\ndb % and 255\nend repeat\nlater = 123')
        data, _ = self.compare(source)
        self.assertEqual(data, struct.pack('<I', 123) + bytes(i % 256 for i in range(1, 9001)))

    def test_mapped_sources(self):
        self.assertIn(b'Usage:', self.run_assembler('-mx', code=1).stdout)
        probe = self.work / 'mapped.exe'
        self.run_assembler('-i', 'VERIFY_MAPPING = 1', self.source, probe)
        src = self.work / 'mapped.asm'
        out = self.work / 'mapped.bin'
        # End the view exactly on a page. Exercise every one-byte lookahead
        # plus a long literal, paired quotes, embedded EOF and a broken string.
        for tail in [b'1', b'1\r', b'1\n', b'1\r\n', b'1\x00bad', b'1\x1abad',
                     b'"' + b'x'*4096 + b'"', b"'it''s'", b"'broken"]:
            with self.subTest(tail=tail[-10:]):
                src.write_bytes(b' '*(65536-3-len(tail)) + b'db ' + tail)
                code = 2 if tail == b"'broken" else 0
                ref = self.run_assembler(src, out, exe=REFERENCE, code=code)
                if not code:
                    expected = out.read_bytes()
                    out.unlink()
                result = self.run_assembler('-m', src, out, exe=probe, code=code)
                self.assertEqual((result.stdout, result.stderr), (ref.stdout, ref.stderr))
                if not code:
                    self.assertEqual(out.read_bytes(), expected)
        self.run_assembler('-M', self.source, out, exe=probe)
        self.assertEqual(out.read_bytes(), self.host.read_bytes())

    def test_vector_dispatch(self):
        # Inspect the 128-bit result directly. Output conversion to binary64
        # would round away the sticky-bit differences we want to test.
        hook = '  assemble:'
        harness = """
        mov ebx,1
    next_length:
        lea rsi,[tail_input]
        lea eax,[rbx+20]
        mov [rsi],eax
        mov byte [rsi+rbx+7],80h
        mov byte [rsi+rbx+23],80h
        mov rdi,[temporary_floats]
        push rbx rsi
        call number_to_float
        pop rsi rbx
        cmp dword [rdi+FloatData.mantissa+12],0
        jne bad_rounding
        mov byte [rsi+4],1
        push rbx rsi
        call number_to_float
        pop rsi rbx
        cmp dword [rdi+FloatData.mantissa+12],1
        jne bad_rounding
        mov byte [rsi+4],0
        mov byte [rsi+rbx+7],0
        mov byte [rsi+rbx+23],0
        inc ebx
        cmp ebx,320
        jbe next_length
        jmp tails_checked
    bad_rounding:
        winapi ExitProcess,7
    tails_checked:
        """
        asm = self.work / 'vector.asm'
        asm.write_text(SOURCE64.read_text().replace(hook, harness + hook).replace(
            "  include '../variables.inc'", "  include '../variables.inc'\n  tail_input rb 344"))
        (self.work / 'fasmg.manifest').write_bytes(SOURCE64.with_suffix('.manifest').read_bytes())
        src = self.work / 'literal.asm'
        src.write_bytes(b"db '" + b"x"*4096 + b"''y'")
        for width in ((None,) if self.profile else (128, 256, 512)):
            with self.subTest(width=width):
                probe = self.work / f'vector{width}.exe'
                options = self.profile or ('-i', f'VECTOR_LIMIT={width}', '-i', f'VERIFY_VECTOR={width}')
                self.run_assembler(*options, asm, probe, include=SOURCE64.parent)
                out = self.work / f'vector{width}.bin'
                result = subprocess.run([probe, '-n', src, out], timeout=30, capture_output=True)
                if result.returncode == 5 and width and width > 128:
                    self.skipTest(f'{width}-bit path unavailable on this host')
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(out.read_bytes(), b'x'*4096 + b"'y")

    def test_image(self):
        image = self.host.read_bytes()
        def read(fmt, offset):
            return struct.unpack_from('<' + fmt, image, offset)

        pe, = read('I', 0x3c)
        signature, machine, sections = read('4sHH', pe)
        self.assertEqual((signature, machine), (b'PE\0\0', 0x8664))
        size, attributes = read('HH', pe + 20)
        self.assertEqual(attributes & 0x21, 0x20)  # large address aware, relocations present
        opt = pe + 24
        self.assertEqual(read('H', opt), (0x20b,))
        self.assertGreater(read('Q', opt + 24)[0], 0xffffffff)
        self.assertEqual(read('HH', opt + 40), (10, 0))
        self.assertEqual(read('HH', opt + 48), (10, 0))
        subsystem, features = read('HH', opt + 68)
        self.assertEqual(subsystem, 3)
        self.assertEqual(features & 0x160, 0x160)
        reloc, length = read('II', opt + 112 + 5 * 8)
        self.assertGreater(length, 8)
        for index in range(sections):
            rva, raw_size, raw = read('III', opt + size + 40 * index + 12)
            if rva <= reloc and reloc + length <= rva + raw_size:
                pos = raw + reloc - rva
                break
        else:
            self.fail('Base relocations are missing from the image')
        end = pos + length
        types = set()
        while pos < end:
            _, block = read('II', pos)
            self.assertTrue(8 <= block <= end - pos and block % 4 == 0)
            for entry in range(pos + 8, pos + block, 2):
                types.add(read('H', entry)[0] >> 12)
            pos += block
        self.assertEqual(types - {0}, {10})  # padding and DIR64 only

    def test_symbol_arena(self):
        for option in [('-a0',), ('-l0',), ('-a4096',), ('-l2', '-a2')]:
            self.assertIn(b'Usage:', self.run_assembler(*option, SOURCE64, code=1).stdout)
        # Definitions alone exceed 2 MiB. This also tests the transition
        # to heap-backed tree blocks and the two release paths.
        source = self.work / 'arena.asm'
        source.write_text('\n'.join(f'arena{i} = {i}\n dd arena{i}' for i in range(32000)))
        expected = b''.join(struct.pack('<I', i) for i in range(32000))
        modes = ['-a2']
        if os.environ.get('FASMG_TEST_LARGE_PAGES') == '1':
            modes.append('-l2')
        for mode in modes:
            dest = self.work / (mode + '.bin')
            self.run_assembler(mode, source, dest)
            self.assertEqual(dest.read_bytes(), expected)

    def test_relocated_self_host(self):
        # The probe rejects its preferred base and low image/heap addresses.
        probe = self.work / 'probe.exe'
        rebuilt = self.work / 'rebuilt.exe'
        self.run_assembler('-i', 'VERIFY_HIGH_ADDRESSES = 1', self.source, probe)
        self.run_assembler(self.source, rebuilt, exe=probe)
        self.assertEqual(rebuilt.read_bytes(), self.host.read_bytes())
        literal = self.work / 'float.asm'
        literal.write_text('dq (-85.95224645e-39) + (-98.14005730e10)')
        self.run_assembler(literal, 'float.bin', exe=probe)
        self.assertEqual((self.work / 'float.bin').read_bytes(), struct.pack('<d', -981400573000.0))

    def test_capacity_limits(self):
        # Run the real sizing routines in an instrumented host. Use -p to
        # select each overflow path. No multi-gigabyte allocations needed.
        hook = '  assemble:'
        harness = """
        mov ecx,4000
        call growth_capacity
        cmp rcx,6000
        jne probe_failed
        mov ecx,0C0000000h
        call growth_capacity
        mov eax,MAX_BLOCK_SIZE
        cmp rcx,rax
        jne probe_failed
        mov ecx,[maximum_number_of_passes]
        cmp ecx,1
        je check_size
        cmp ecx,2
        je check_directive
        cmp ecx,4
        je check_span
        lea rdx,[temporary_value]
        mov dword [rdx],03FFFFFFEh
        call convert_number_back
        jmp probe_failed
    check_span:
        lea rdx,[assembly_workspace]
        mov rbx,[rdx+Workspace.memory_start]
        mov byte [rbx],42
        lea rdi,[rbx+1]
        mov ecx,20000h
        call reserve_workspace
        jnc probe_failed
        cmp rbx,[rdx+Workspace.memory_start]
        jne probe_failed
        lea rax,[rbx+1]
        cmp rdi,rax
        jne probe_failed
        cmp byte [rbx],42
        jne probe_failed
        cmp byte [rbx+20000h],0
        jne probe_failed
        mov ecx,MAX_BLOCK_SIZE
        call reserve_workspace
        jmp probe_failed
    check_directive:
        mov rax,[directives_stack_base]
        mov [directives_stack],rax
        mov rax,[source_context]
        mov [rax+SourceContext.number_of_entries],0
        mov rcx,100000000h
        mov dl,DBLOCK_CONTROL
        call add_directive_block
        jmp probe_failed
    check_size:
        mov ecx,MAX_BLOCK_SIZE+1
        call growth_capacity
    probe_failed:
        winapi ExitProcess,4
        """
        text = SOURCE64.read_text()
        self.assertEqual(text.count(hook), 1)
        source = self.work / 'capacity.asm'
        source.write_text(text.replace(hook, harness + hook))
        (self.work / 'fasmg.manifest').write_bytes(SOURCE64.with_suffix('.manifest').read_bytes())
        exe = self.work / 'capacity.exe'
        self.run_assembler(*self.profile, source, exe, include=SOURCE64.parent)
        for mode in (1, 2, 3, 4):
            result = self.run_assembler(f'-p{mode}', source, 'unused.bin', code=3, exe=exe)
            self.assertIn(b'not enough memory', result.stderr)

    def test_unicode_paths(self):
        inc = self.work / '\u03b1 \u6e90'
        inc.mkdir()
        (inc / '\u03b2.inc').write_bytes(b'db 42')
        source = self.work / '\U0001f600.asm'
        source.write_text("include '\u03b2.inc'\n", encoding='utf-8')
        dest = inc / '\u0432\u044b\u0445\u043e\u0434.bin'
        self.run_assembler(source, dest, include=inc)
        self.assertEqual(dest.read_bytes(), b'*')

    def test_label_after_workspace_growth(self):
        # At 4072 the address fits in 4096 bytes, but adding the label
        # metadata forces a second reserve. Check both sides of that window.
        for size in [4060, 4068, 4072, 4079, 4080, 4096]:
            with self.subTest(size=size):
                src = self.work / 'address.asm'
                src.write_text(f'org 1 shl ({size}*8)\n'
                               'item db 42\n'
                               f'assert item = 1 shl ({size}*8)\n'
                               'assert sizeof item = 1\n'
                               'space rw 3\n'
                               'assert space = item + 1\n'
                               'assert sizeof space = 2\n')
                self.run_assembler(src, 'address.bin')
                self.assertEqual((self.work / 'address.bin').read_bytes(), b'*')

    def check_values(self, lines, expected, exe=None, code=0):
        """Assemble lines and compare the output with signed 16-byte values."""
        src = self.work / 'values.asm'
        out = self.work / 'values.bin'
        src.write_text('\n'.join(lines) + '\n')
        self.run_assembler(src, out, exe=exe, code=code)
        self.assertEqual(out.read_bytes(),
                         b''.join(v.to_bytes(16, 'little', signed=True) for v in expected))

    def test_division_with_long_divisor(self):
        # A zero dividend used to send the search for its top byte in front
        # of the buffer. The 32-bit core does not terminate on these either.
        rng = random.Random(4)
        pairs = [(0, d) for d in (1 << 32, (1 << 32) + 1, -(1 << 40), (1 << 96) - 1)]
        for _ in range(300):
            d = rng.getrandbits(rng.choice([33, 40, 63, 64, 65, 96])) | 1 << 32
            n = rng.choice([0, 1, d - 1, d, d + 1, d * 3, rng.getrandbits(120)])
            pairs.append((rng.choice([-n, n]), rng.choice([-d, d])))
        lines, expected = [], []
        for n, d in pairs:
            q = abs(n) // abs(d) * (1 if (n < 0) == (d < 0) else -1)
            lines.append(f'ddq ({n}) / ({d}), ({n}) mod ({d})')
            expected += [q, n - q * d]
        self.check_values(lines, expected)

        # The remainder decides whether a polynomial coefficient is divisible.
        self.check_values(['element e', 'x = (e*(6 shl 70) + (4 shl 70)) / (2 shl 70)',
                           'y = (e*(6 shl 70)) / (-(2 shl 70))', 'ddq x scale 1, x scale 0, y scale 1'],
                          [3, 2, -3])
        src = self.work / 'remainder.asm'
        src.write_text('element e\nx = (e*(3 shl 70)) / (2 shl 70)\n')
        result = self.run_assembler(src, code=2)
        self.assertIn(b'cannot subdivide variable term', result.stderr)

    def test_value_workspace_accounting(self):
        # Duplicated expressions accumulate values until the line ends. Both
        # forms advanced the cursor too far and ran past the workspace.
        for count in (15, 16, 24, 200, 300, 5000):
            with self.subTest(count=count):
                src = self.work / 'values.asm'
                src.write_text(f'db 1\nrb 2\ndb 5\ndb {count} dup (not 0, $% and 255, (-$%%) and 255)\n')
                self.compare(src)

    def test_base_address_while_area_moves(self):
        # $$ is stored in front of the data whose block moves as it grows.
        for base in ('5', '-5', '1 shl 100', '1 shl 2000'):
            for count in (0, 1, 8, 100, 5000):
                with self.subTest(base=base, count=count):
                    src = self.work / 'base.asm'
                    src.write_text(f'org {base}\ndb {count} dup 1\n'
                                   'emit 300: $$\nemit 300: $$, $\n'
                                   'calminstruction item\n emit 600, $$\nend calminstruction\nitem\n'
                                   'assert $$ = ' + base + '\n')
                    data, _ = self.compare(src)
                    value = eval(base.replace('shl', '<<'))
                    self.assertEqual(data[count:count+300], value.to_bytes(300, 'little', signed=True))

    def test_offsets_past_2g(self):
        # The 32-bit core sign-extends an offset once it reaches 2 GiB.
        for offset in (0x7fffffff, 0x80000000, 0xfffffff0):
            for base in (0, -5, 1 << 40):
                with self.subTest(offset=offset, base=base):
                    self.check_values(['virtual at ' + str(base), f'rb {offset}', 'here:', 'x = $',
                                       'end virtual', 'ddq here, x'], [base + offset] * 2)

    def test_crowded_namespaces(self):
        # Lists that outgrow a slot are split, both below the regular levels
        # of a namespace and below the single level of a local one.
        src = self.work / 'crowded.asm'
        src.write_text('macro many n\n repeat n, i:0\n  local x#i\n  x#i = i*3\n end repeat\n'
                       ' repeat n, i:0\n  dw x#i\n end repeat\nend macro\nmany 3000\nmany 40\n'
                       'repeat 150000, i:0\n s#i = i\nend repeat\n'
                       'repeat 150000, i:0\n dd s#i\nend repeat\n'
                       'repeat 3000, i:0\n dd later#i, later#i.inner\nend repeat\n'
                       'repeat 3000, i:0\n later#i = i\n namespace later#i\n  inner = i*7\n'
                       ' end namespace\nend repeat\n')
        data, _ = self.compare(src)
        self.assertEqual(data[6080:6080 + 600000], struct.pack('<150000I', *range(150000)))

    def test_memory_discipline(self):
        # This build moves and spoils every reallocated block, fills new ones
        # with junk and stops when data exceeds the space it asked for.
        probe = self.work / 'memory.exe'
        out = self.work / 'memory.bin'
        self.run_assembler('-i', 'VERIFY_MEMORY = 1', self.source, probe)
        self.run_assembler(self.source, out, exe=probe)
        self.assertEqual(out.read_bytes(), self.host.read_bytes())
        for name in ('win64avx.asm', 'life.asm', 'mandel.asm'):
            with self.subTest(name=name):
                src = HEADERS.parent / name
                self.run_assembler(src, out, exe=REFERENCE)
                expected = out.read_bytes()
                self.run_assembler(src, out, exe=probe)
                self.assertEqual(out.read_bytes(), expected)

        # Data that could not be stored may be loaded again. What the memory
        # held before must not decide which message is displayed.
        src = self.work / 'unit.asm'
        src.write_text('virtual at 0\n v::\n ddqq 5.5\n dw 70000\nend virtual\n'
                       'load x:34 from v:0\ncalminstruction c\n emit 2, 70000\n'
                       ' emit 2, "long"\nend calminstruction\nc\nif x\n err "junk"\nend if\n')
        runs = {self.run_assembler('-e99', src, exe=exe, code=2).stderr
                for exe in (self.host, probe) for _ in range(3)}
        self.assertEqual(len(runs), 1)
        self.assertNotIn(b'junk', runs.pop())


if __name__ == '__main__':
    unittest.main(verbosity=2)
