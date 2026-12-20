"""Follow the cases in tests/limits along their dimension.

Each source describes one dimension, such as names, areas or the length of a
number, and takes its size as N, usually as a power of two. It is a complete
source, so a single size can be examined with any fasmg:

  fasmg -i "N := 18" tests/limits/names.asm out.bin

This script doubles the size until a host refuses the source, or until the
next step would exceed the limits on time and memory given here. Per size it
shows the seconds of the fastest run, the peak commit in MiB and the factor
since the previous size. A factor near 2 is linear, near 4 quadratic.

Runs shorter than 0.2 s include the start of the process, about 0.01 s.
"""
import argparse
import concurrent.futures as futures
import ctypes as c
import io
import json
from pathlib import Path
import re
import subprocess
import tempfile
import time

from large_buffers import MIB, ProcessMemory

ROOT = Path(__file__).resolve().parents[1]
CASES = Path(__file__).resolve().with_suffix('')


def field(text, name):
    found = re.search(rf'^; {name}: (.*)$', text, re.M)
    return found[1].strip() if found else ''


def label(exe):
    return exe.relative_to(ROOT).as_posix() if exe.is_relative_to(ROOT) else str(exe)


def run(exe, source, n, options, out, timeout):
    """Return seconds, peak commit in MiB and the reason for a failure."""
    out.unlink(missing_ok=True)
    start = time.perf_counter()
    with subprocess.Popen([exe, '-n', *options, '-i', f'N := {n}', source, out],
                          stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as proc:
        try:
            _, stderr = proc.communicate(timeout=timeout)
            failure = ''
        except subprocess.TimeoutExpired:
            proc.kill()
            _, stderr = proc.communicate()
            failure = f'no result within {timeout:g} s'
        seconds = time.perf_counter() - start
        counters = ProcessMemory()
        counters.cb = c.sizeof(counters)
        c.windll.psapi.GetProcessMemoryInfo(c.c_void_p(int(proc._handle)), c.byref(counters),
                                            counters.cb)
    if proc.returncode and not failure:
        messages = re.findall(rb'(?:Error|Custom error): (.*)\.', stderr)
        failure = messages[0].decode('latin1') if messages else f'exit {proc.returncode:#x}'
    return seconds, counters.peak_commit / MIB, failure


def sweep(case, hosts, args, work):
    text = case.read_text(encoding='utf-8')
    first, last = map(int, field(text, 'sweep').split('..'))
    options = field(text, 'options').split()
    result = {'case': case.stem, 'size': field(text, 'size'), 'hosts': {}}
    for exe in hosts:
        rows, end = [], f'end of the sweep at N = {last}'
        for n in range(first, last + 1):
            if rows:
                # Expect the growth of the last step to continue.
                seconds, commit = rows[-1][1:]
                faster = seconds / rows[-2][1] if len(rows) > 1 else 2
                larger = commit / rows[-2][2] if len(rows) > 1 else 2
                if seconds > .05 and seconds * max(2, faster) > args.seconds:
                    end = f'N = {n} would take about {seconds * max(2, faster):.1f} s'
                    break
                if commit * min(larger, 4) > args.memory:
                    end = f'N = {n} would need about {commit * min(larger, 4):,.0f} MiB'
                    break
            out = work / f'{case.stem}.bin'
            best, commit, failure = run(exe, case, n, options, out, args.seconds * 4)
            for _ in range(args.repeat - 1):
                if not failure and best < 1:
                    best = min(best, run(exe, case, n, options, out, args.seconds * 4)[0])
            out.unlink(missing_ok=True)
            if failure:
                end = f'N = {n}: {failure}'
                break
            rows.append((n, best, commit))
        result['hosts'][label(exe)] = {'rows': rows, 'end': end}
    return result


def show(result, hosts):
    text = io.StringIO()
    print(f"\n{result['case']}: {result['size']}", file=text)
    print('   N' + ''.join(f'{label(exe)[-28:]:>30}' for exe in hosts), file=text)
    columns = [{row[0]: row for row in result['hosts'][label(exe)]['rows']} for exe in hosts]
    for n in sorted(set().union(*columns)):
        line = f'{n:4}'
        for column in columns:
            row, before = column.get(n), column.get(n - 1)
            factor = f'x{row[1] / before[1]:.1f}' if row and before else ''
            line += f'{row[1]:10.3f} s{row[2]:9,.0f} MiB{factor:>5}' if row else ' ' * 30
        print(line, file=text)
    for exe in hosts:
        print(f"     {label(exe)}: {result['hosts'][label(exe)]['end']}", file=text)
    return text.getvalue().rstrip()


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('cases', nargs='*', help='parts of case names, default all')
    parser.add_argument('--host', type=Path, action='append',
                        help='executable, repeatable; default Win32x64 and native')
    parser.add_argument('--seconds', type=float, default=1, help='longest expected run')
    parser.add_argument('--memory', type=float, default=6144, help='largest expected commit, MiB')
    parser.add_argument('--repeat', type=int, default=3, help='runs for each size below 1 s')
    parser.add_argument('--jobs', type=int, default=1,
                        help='cases at a time; more than one disturbs the timings')
    parser.add_argument('--report', type=Path, help='write all values as JSON')
    args = parser.parse_args()
    hosts = [exe.resolve() for exe in
             args.host or (ROOT / 'fasmg-win32x64.exe', ROOT / 'fasmg.exe')]
    cases = [case for case in sorted(CASES.glob('*.asm'))
             if not args.cases or any(part in case.stem for part in args.cases)]
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    results = []
    with tempfile.TemporaryDirectory(dir=build, prefix='limits ') as temp:
        with futures.ThreadPoolExecutor(args.jobs) as pool:
            for result in pool.map(lambda case: sweep(case, hosts, args, Path(temp)), cases):
                print(show(result, hosts), flush=True)
                results.append(result)
    if args.report:
        args.report.write_text(json.dumps(results, indent=1), encoding='utf-8')


if __name__ == '__main__':
    main()
