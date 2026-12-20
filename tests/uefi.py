"""Test the UEFI host of the AMD64 core in the shell of QEMU's firmware.

Builds core/x86_64/uefi/fasmg.asm, boots QEMU with a disk that holds the sources
and compares the files written by the guest with those of fasmg.exe. Nothing
outside build/ is written, and the disk is a disposable image.

  --qemu FOLDER   location of qemu-system-x86_64.exe, default QEMU or C:/third_party/qemu
  --accel NAME    whpx (default) or tcg, which is slower and needs no hypervisor
  --memory MIB    memory of the guest, at least 256
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'fasmg.exe'
HEADERS = ROOT / 'core/examples/x86/include'
SOURCE = ROOT / 'core/x86_64/uefi/fasmg.asm'


SOURCES = {
    'hello.asm': "db 'hi'\ndisplay 'bare',10,'line',13,10,'\u00e9\u20ac'\n",
    'stamp.asm': 'dq %t\n',
    'error.asm': "macro outer\n\tdb undefined_name\nend macro\nouter\n",
    'deep.asm': f"opening = '('\nclosing = ')'\nrepeat 16\n"
                '\topening = opening or opening shl (8*(1 shl (%-1)))\n'
                '\tclosing = closing or closing shl (8*(1 shl (%-1)))\nend repeat\n'
                "eval 'dd ', string opening, '7', string closing\n"
                'macro descend: level\n\tif level\n\t\tdescend level-1\n\tend if\nend macro\n'
                'descend 800\n',
    'file.asm': "file 'hello.asm':3,4\nfile 'hello.asm'\ninclude 'sub/../hello.asm'\n",
    'huge.asm': 'virtual\n\trepeat 1 shl 20\n\t\temit 4096: 1\n\tend repeat\nend virtual\n',
    'loop.asm': 'x = y\ny = x + 1\ndb 1\n',
}
# output to compare, command line, result, text to find
TESTS = [
    ('win.exe', r'src\core\x86_64\windows\fasmg.asm win.exe', 0, 'passes'),
    ('self.efi', r'src\core\x86_64\uefi\fasmg.asm self.efi', 0, 'passes'),
    ('life.com', r'src\core\examples\x86\life.asm life.com', 0, 'passes'),
    ('avx.exe', r'src\core\examples\x86\win64avx.asm avx.exe', 0, 'passes'),
    ('hello.bin', 'hello.asm hello.bin', 0, 'bare\r\nline\r\n'),
    ('deep.bin', 'deep.asm deep.bin', 0, 'passes'),
    ('file.bin', 'file.asm file.bin', 0, 'passes'),
    ('long.bin', '-n -i "db 1" -i "db 2" -e 3 hello.asm long.bin', 0, 'bare'),
    ('stamp.bin', '-n stamp.asm stamp.bin', 0, ''),
    (None, 'error.asm none.bin', 2, "symbol 'undefined_name' is undefined or out of scope."),
    (None, 'missing.asm none.bin', 2, "source file 'missing.asm' not found."),
    (None, 'huge.asm none.bin', 3, 'not enough memory to complete the assembly.'),
    (None, '-p 5 loop.asm none.bin', 2, 'could not generate code'),
    (None, '', 1, 'Usage:'),
    (None, '-x hello.asm', 1, 'Usage:'),
    # Everything again, with the memory that the first run left behind.
    ('win2.exe', r'src\core\x86_64\windows\fasmg.asm win2.exe', 0, 'passes'),
]


def read_file(image, name):
    """Read a file with a short name from the root of the FAT16 partition."""
    with image.open('rb') as disk:
        def read(offset, size):
            disk.seek(offset)
            return disk.read(size)
        start = struct.unpack_from('<I', read(446, 16), 8)[0] * 512
        boot = read(start, 64)
        per_cluster, reserved, tables, entries = struct.unpack_from('<BHBH', boot, 13)
        per_table = struct.unpack_from('<H', boot, 22)[0]
        table = read(start + reserved * 512, per_table * 512)
        root = start + (reserved + tables * per_table) * 512
        data = root + entries * 32
        stem, _, extension = name.upper().partition('.')
        wanted = (stem.ljust(8) + extension.ljust(3)).encode('ascii')
        for record in struct.iter_unpack('<11sB14sHI', read(root, entries * 32)):
            if record[0] == wanted and record[1] & 0x18 == 0:
                cluster, size = record[3:]
                parts = []
                while 2 <= cluster < 0xfff0:
                    parts.append(read(data + (cluster - 2) * per_cluster * 512, per_cluster * 512))
                    cluster = struct.unpack_from('<H', table, cluster * 2)[0]
                return b''.join(parts)[:size]
    return None


def timeless(data):
    """Clear the time stamp and the checksum of a PE file."""
    if not data or data[:2] != b'MZ':
        return data
    data = bytearray(data)
    header = struct.unpack_from('<I', data, 60)[0]
    data[header+8:header+12] = data[header+88:header+92] = bytes(4)
    return data


def assemble(source, dest, *options, code=0):
    result = subprocess.run([NATIVE, '-n', *options, source, dest], cwd=source.parent,
                            env=dict(os.environ, INCLUDE=str(HEADERS)), capture_output=True)
    if result.returncode != code:
        raise SystemExit(result.stderr.decode('utf-8', 'replace'))


def boot(args, work, timeout):
    """Run startup.nsh in the guest and return the text on its serial line."""
    qemu = args.qemu
    disk = work / 'disk.img'
    subprocess.run([qemu / 'qemu-img.exe', 'convert', '-f', 'vvfat', '-O', 'raw',
                    f'fat:{(work / "esp").as_posix()}', disk], check=True, capture_output=True)
    variables = work / 'vars.fd'
    shutil.copyfile(qemu / 'share/edk2-i386-vars.fd', variables)
    serial, debug = work / 'serial.log', work / 'debug.log'
    accel = 'whpx,kernel-irqchip=off' if args.accel == 'whpx' else args.accel
    command = [qemu / 'qemu-system-x86_64.exe', '-machine', 'q35', '-accel', accel, '-cpu', 'max',
               '-m', f'{args.memory}M', '-display', 'none', '-net', 'none', '-no-reboot',
               '-drive', 'if=pflash,format=raw,unit=0,readonly=on,file='
                         + (qemu / 'share/edk2-x86_64-code.fd').as_posix(),
               '-drive', f'if=pflash,format=raw,unit=1,file={variables.as_posix()}',
               '-drive', f'format=raw,file={disk.as_posix()}',
               '-serial', f'file:{serial.as_posix()}',
               '-debugcon', f'file:{debug.as_posix()}', '-global', 'isa-debugcon.iobase=0x402']
    with (work / 'qemu.log').open('wb') as log:
        with subprocess.Popen(command, stdout=log, stderr=log) as proc:
            stop = time.monotonic() + timeout
            crash = False
            # An exception leaves the guest in a loop. Do not wait for it.
            while proc.poll() is None and not crash and time.monotonic() < stop:
                time.sleep(.2)
                crash = serial.exists() and b'!!!! X64 Exception' in serial.read_bytes()
            finished = proc.poll() is not None
            if not finished:
                time.sleep(.5)
                proc.kill()
    text = serial.read_bytes().decode('utf-8', 'replace') if serial.exists() else ''
    text = re.sub(r'\x1b\[[0-9;=]*[A-Za-z]', '', text)
    if not finished:
        asserts = re.findall(rb'ASSERT[^\r\n]*', debug.read_bytes()) if debug.exists() else []
        raise SystemExit(f"{text[-3000:]}\n{(work / 'qemu.log').read_text()}\n{asserts[-1:]}\n"
                         'The guest crashed or did not finish')
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--qemu', type=Path,
                        default=Path(os.environ.get('QEMU', 'C:/third_party/qemu')))
    parser.add_argument('--accel', default='whpx')
    parser.add_argument('--memory', type=int, default=2048)
    parser.add_argument('--timeout', type=float, default=100)
    args = parser.parse_args()
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build, prefix='uefi-', ignore_cleanup_errors=True) as temp:
        work = Path(temp)
        esp = work / 'esp'
        ignore = shutil.ignore_patterns('docs', 'x86_32', 'fasmg', 'fasmg.x64', '*.exe')
        shutil.copytree(ROOT / 'core', esp / 'src/core', ignore=ignore)
        shutil.copytree(ROOT / 'packages', esp / 'src/packages')
        (esp / 'sub').mkdir()
        for name, text in SOURCES.items():
            (esp / name).write_text(text, encoding='utf-8', newline='\n')
        assemble(SOURCE, esp / 'fasmg.efi')
        shutil.copyfile(esp / 'fasmg.efi', build / 'fasmg.efi')
        script = ['@echo -off', 'fs0:', r'set -v INCLUDE fs0:\src\core\examples\x86\include']
        script += ['echo [memory', 'memmap', 'echo memory]']
        for i, (_, command, _, _) in enumerate(TESTS):
            script += [f'echo [{i}', f'fasmg.efi {command}', f'echo {i}]%lasterror%']
        script += ['echo [memory', 'memmap', 'echo memory]', 'reset -s']
        (esp / 'startup.nsh').write_text('\r\n'.join(script) + '\r\n', encoding='ascii', newline='')
        start = time.monotonic()
        text = boot(args, work, args.timeout)
        print(f'{args.accel}, {args.memory} MiB, {time.monotonic() - start:.1f} s')
        failed = 0
        for i, (name, command, code, expected) in enumerate(TESTS):
            found = re.search(rf'\[{i}\r\n(.*?){i}\]0x([0-9A-F]+)', text, re.S)
            shown, result = (found[1], int(found[2], 16)) if found else ('', None)
            problem = ''
            if result != code:
                problem = f'code {result}, expected {code}: {shown[-400:]!r}'
            elif expected not in shown:
                problem = f'no {expected!r} in {shown[-400:]!r}'
            elif name:
                data = read_file(work / 'disk.img', name)
                if name == 'stamp.bin':
                    # The guest clock runs in UTC.
                    away = abs(struct.unpack('<q', data)[0] - time.time())
                    problem = '' if away < 3600 else f'clock is {away:.0f} s away'
                else:
                    options, source = [], command.split()[-2].replace('\\', '/')
                    if '-i' in command:
                        options = ['-i', 'db 1', '-i', 'db 2']
                    assemble(esp / source, work / name, *options)
                    same = timeless((work / name).read_bytes()) == timeless(data)
                    problem = '' if same else 'output differs from fasmg.exe'
            failed += bool(problem)
            ticks = re.search(r'(\d+) million ticks', shown)
            print(f"{'FAIL' if problem else 'ok':5}{command or '(no arguments)'}"
                  f"{'  ' + ticks[0] if ticks else ''}  {problem}")
        # Memory of the loader type belongs to applications. None may be left.
        left = re.findall(r'LoaderData:\s+([\d,]+) Pages', text)
        leaked = len(left) != 2 or left[0] != left[1]
        failed += leaked
        print(f"{'FAIL' if leaked else 'ok':5}pages left allocated before and after: {left}")
    raise SystemExit(bool(failed))


if __name__ == '__main__':
    main()
