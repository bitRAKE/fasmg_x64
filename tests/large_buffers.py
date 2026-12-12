"""Exercise live virtual areas in the two Windows AMD64 assemblers."""
import argparse
import ctypes as c
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
MIB = 1 << 20
AREA = 128 * MIB


class ProcessMemory(c.Structure):
    _fields_ = [('cb', c.c_uint32), ('faults', c.c_uint32),
                ('peak_working_set', c.c_size_t), ('working_set', c.c_size_t),
                ('pool_counters', c.c_size_t * 4), ('commit', c.c_size_t),
                ('peak_commit', c.c_size_t)]


def make_source(path, count):
    # Initializing the last byte forces backing storage for the gap.
    # Keep every area live until we have generated the last one.
    lines = []
    checks = []
    expected = bytearray()
    for i in range(count):
        lines.extend(['virtual at 0', f'block{i}::', f'db {i + 1}',
                      f'rb {AREA - 2}', f'db {255 - i}', 'end virtual'])
        for index, offset in enumerate((0, AREA // 2, AREA - 1)):
            name = f'byte{i}_{index}'
            checks.extend([f'load {name}:byte from block{i}:{offset}', f'db {name}'])
        expected.extend((i + 1, 0, 255 - i))
    path.write_text('\n'.join(lines + checks), encoding='ascii')
    return bytes(expected)


def make_literal_source(path):
    # Each line is exactly 4096 bytes. Sample the start and end of
    # each MiB of source without writing the 255+ MiB expansion to disk.
    expected = bytearray()
    with path.open('wb') as stream:
        stream.write(b'virtual at 0\nstrings::\n')
        for i in range(256):
            marker = bytes([65 + i % 26])
            stream.write((b"db '" + marker * 4090 + b"'\n") * 256)
            expected.extend(marker * 2)
        stream.write(b'end virtual\n')
        for i in range(256):
            for j, offset in enumerate((i * 4090 * 256, (i + 1) * 4090 * 256 - 1)):
                stream.write(f'load v{i}_{j}:byte from strings:{offset}\ndb v{i}_{j}\n'.encode())
    return bytes(expected)


def run(source, host, expected, minimum_commit, expect_limit=False):
    folder = source.parent
    dest = folder / f'{host}.bin'
    dest.unlink(missing_ok=True)
    start = time.perf_counter()
    with subprocess.Popen([ROOT / host, '-n', source, dest], cwd=folder,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
        try:
            stdout, stderr = proc.communicate(timeout=120)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.communicate()
            raise
        elapsed = time.perf_counter() - start
        counters = ProcessMemory()
        counters.cb = c.sizeof(counters)
        if not c.windll.psapi.GetProcessMemoryInfo(c.c_void_p(int(proc._handle)),
                                                  c.byref(counters), counters.cb):
            raise c.WinError()
    print(f'{host}  {source.name}  {elapsed:.3f} s  '
          f'peak working set {counters.peak_working_set / MIB:.1f} MiB  '
          f'peak commit {counters.peak_commit / MIB:.1f} MiB  exit {proc.returncode}',
          flush=True)
    if expect_limit:
        if proc.returncode != 3 or b'not enough memory' not in stderr or dest.exists():
            raise RuntimeError((stdout, stderr))
    elif proc.returncode or stderr or stdout or dest.read_bytes() != expected:
        raise RuntimeError((host, stdout, stderr))
    elif counters.peak_commit < minimum_commit:
        raise RuntimeError('The process did not commit all requested areas')
    return elapsed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--over-4g', action='store_true',
                        help='also retain 4,224 MiB in 33 initialized areas')
    parser.add_argument('--large-source', action='store_true',
                        help='also time a generated source with 256 MiB of literal lines')
    args = parser.parse_args()
    if args.over_4g:
        # MEMORYSTATUSEX contains two DWORDs followed by seven DWORDLONGs.
        status = (c.c_uint64 * 8)()
        status[0] = c.sizeof(status)
        if not c.windll.kernel32.GlobalMemoryStatusEx(c.byref(status)):
            raise c.WinError()
        if min(status[2], status[4]) < 10 * 1024 * MIB:
            parser.error('The large test needs 10 GiB of available RAM and commit headroom')
    (ROOT/'build').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT/'build') as folder:
        hosts = ['fasmg-win32x64.exe', 'fasmg.exe']
        for count in ([4, 33] if args.over_4g else [4]):
            source = Path(folder) / f'areas-{count * AREA // MIB}MiB.asm'
            expected = make_source(source, count)
            for host in hosts:
                run(source, host, expected, count * AREA,
                    expect_limit=count == 33 and host == hosts[0])
        if args.large_source:
            source = Path(folder) / 'literal-256MiB.asm'
            expected = make_literal_source(source)
            samples = {host: [] for host in hosts}
            for index in range(4):
                for host in (hosts if index % 2 == 0 else reversed(hosts)):
                    samples[host].append(run(source, host, expected, 256 * MIB))
            for host in hosts:
                print(host, 'literal median', round(statistics.median(samples[host]), 3), 's')


if __name__ == '__main__':
    main()
