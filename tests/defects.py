"""Run the defect cases in tests/defects.

Each source documents the syntax it affects, what to expect and why it failed.
It is self-contained, so a person can assemble it with any fasmg. The lines
"; x86_32: ..." and "; x86_64: ..." record the outcome of each core:

  pass        assembles, with all assertions met
  hang        does not terminate
  error TEXT  stops with a message that starts with TEXT
  exit CODE   stops with this code and no message, for example a crash
  varies      depends on what the memory contained before
  A | B       one of several outcomes

Without options, every host in this repository has to match its record. If a
32-bit core is fixed upstream, this fails, and the record needs an update.

  --host PATH   show the outcomes for another executable
  --history     also run each case on the native build before its fix
  --patched     also test the 32-bit core with tests/defects/x86_32.patch
"""
import argparse
import concurrent.futures as futures
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CASES = Path(__file__).resolve().with_suffix('')
PATCH = CASES / 'x86_32.patch'
HOSTS = [('Win32', ROOT / 'core/fasmg.exe', 'x86_32'),
         ('Win32x64', ROOT / 'fasmg-win32x64.exe', 'x86_32'),
         ('native', ROOT / 'fasmg.exe', 'x86_64'),
         ('native VT', ROOT / 'fasmg-vt.exe', 'x86_64')]


def field(text, name):
    found = re.search(rf'^; {name}: (.*)$', text, re.M)
    return found and found[1].strip()


def outcome(exe, case, work, timeout):
    """Assemble one case and describe the result like the records do."""
    text = case.read_text(encoding='utf-8')
    options = (field(text, 'options') or '').split()
    folder = Path(tempfile.mkdtemp(dir=work))
    try:
        result = subprocess.run([exe, '-n', *options, case, folder / 'out.bin'], cwd=folder,
                                env=dict(os.environ, INCLUDE='', NO_COLOR='1'),
                                capture_output=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return 'hang'
    code = result.returncode & 0xffffffff
    if code == 0:
        return 'pass'
    messages = re.findall(r'(?:Error|Custom error): (.*)\.', result.stderr.decode('utf-8', 'replace'))
    reject = field(text, 'reject')
    if reject and any(reject in message for message in messages):
        return f'error {reject}'
    return f'error {messages[0]}' if messages else f'exit {code:#x}'


def matches(record, result):
    if record == 'varies':
        return True
    if ' | ' in record:
        return any(matches(part, result) for part in record.split(' | '))
    return result.startswith(record) if record.startswith('error ') else result == record


def build_patched(work):
    """Build both 32-bit hosts from a copy of the sources with the patch applied."""
    tree = work / 'patched'
    shutil.copytree(ROOT / 'core', tree / 'core')
    shutil.copytree(ROOT / 'packages', tree / 'packages')
    # Upstream keeps these files in core/source. Work on LF copies.
    source = tree / 'core/source'
    source.mkdir()
    for name in ('expressions.inc', 'output.inc', 'directives.inc', 'calm.inc', 'floats.inc'):
        data = (ROOT / 'core/x86_32' / name).read_bytes().replace(b'\r\n', b'\n')
        (source / name).write_bytes(data)
    patch = tree / 'x86_32.patch'
    patch.write_bytes(PATCH.read_bytes().replace(b'\r\n', b'\n'))
    subprocess.run(['git', 'init', '-q'], cwd=tree, check=True)
    subprocess.run(['git', '-c', 'core.autocrlf=false', 'apply', patch.name], cwd=tree, check=True)
    for path in source.iterdir():
        shutil.copy(path, tree / 'core/x86_32')
    env = dict(os.environ, INCLUDE=str(tree / 'core/examples/x86/include'))
    hosts = []
    for name, main in (('Win32 fixed', 'windows/fasmg.asm'), ('Win32x64 fixed', 'windows/x64/fasmg.asm')):
        exe = work / f'{name}.exe'
        subprocess.run([ROOT / 'core/fasmg.exe', '-n', tree / 'core/x86_32' / main, exe],
                       env=env, check=True)
        hosts.append((name, exe))
    return hosts


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--host', type=Path, action='append', default=[])
    parser.add_argument('--history', action='store_true')
    parser.add_argument('--patched', action='store_true')
    parser.add_argument('--timeout', type=float, default=6)
    parser.add_argument('--jobs', type=int, default=8)
    args = parser.parse_args()
    cases = sorted(CASES.glob('*.asm'))
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    failed = 0
    with tempfile.TemporaryDirectory(dir=build, prefix='defects ', ignore_cleanup_errors=True) as temp:
        work = Path(temp)
        # host name, executable, case, record or None, whether it must not match
        jobs = []
        for case in cases:
            text = case.read_text(encoding='utf-8')
            if args.host:
                jobs += [(exe.name, exe.resolve(), case, None, False) for exe in args.host]
                continue
            jobs += [(name, exe, case, field(text, core), False) for name, exe, core in HOSTS]
            if args.history:
                fix = field(text, 'fixed')
                exe = work / f'before-{fix}.exe'
                if not exe.exists():
                    exe.write_bytes(subprocess.run(['git', 'show', f'{fix}^:fasmg.exe'], cwd=ROOT,
                                                   capture_output=True, check=True).stdout)
                jobs.append((f'before {fix}', exe, case, field(text, 'x86_64'), True))
        if args.patched:
            for name, exe in build_patched(work):
                jobs += [(name, exe, case, field(case.read_text(encoding='utf-8'), 'x86_64'), False)
                         for case in cases]
        with futures.ThreadPoolExecutor(args.jobs) as pool:
            results = pool.map(lambda job: outcome(job[1], job[2], work, args.timeout), jobs)
            for (name, _, case, record, differs), result in zip(jobs, results):
                good = record is None or matches(record, result) != differs
                failed += not good
                note = '' if good else f'   UNEXPECTED, record: {record}'
                print(f'{case.stem:28}{name:16}{result}{note}')
    print(f'{failed} unexpected' if failed else 'All outcomes as recorded')
    raise SystemExit(bool(failed))


if __name__ == '__main__':
    main()
