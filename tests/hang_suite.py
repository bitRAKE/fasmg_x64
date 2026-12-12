"""Compare the external odd_tests hang-suite using per-process timeouts."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def run(exe, source, work, timeout):
    target = work / 'output.bin'
    if target.exists():
        target.unlink()
    try:
        result = subprocess.run(
            [exe, '-n', source, target], cwd=work, env=dict(os.environ, INCLUDE=''),
            timeout=timeout, capture_output=True)
    except subprocess.TimeoutExpired:
        return ('TIMEOUT',)
    digest = None
    if target.exists():
        sha = hashlib.sha256()
        with target.open('rb') as output:
            for chunk in iter(lambda: output.read(65536), b''):
                sha.update(chunk)
        digest = sha.hexdigest()
    return result.returncode, result.stdout, result.stderr, digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path, help='Path to the hang-suite directory')
    parser.add_argument('--reference', type=Path, default=ROOT/'fasmg-win32x64.exe',
                        help='comparison executable (default Win32x64)')
    args = parser.parse_args()
    suite = args.suite.resolve()
    sources = sorted(path for path in suite.glob('*/*.asm')
                     if path != suite / 'include-cycle/b.asm')
    if not sources or not (suite / 'positive-control/petabyte-virtual.asm').is_file():
        parser.error('Expected the odd_tests hang-suite directory')

    failures = 0
    with tempfile.TemporaryDirectory() as folder:
        for source in sources:
            control = source.parent.name == 'positive-control'
            limit = 45 if control else 5
            ref = run(args.reference.resolve(), source, Path(folder), limit)
            native = run(ROOT / 'fasmg.exe', source, Path(folder), limit)
            match = ref == native and native[0] in (0, 2, 'TIMEOUT')
            if control:
                match = match and native[0] == 0
            print(f'{str(source.relative_to(suite)):48} {str(ref[0]):8} {str(native[0]):8}',
                  'OK' if match else 'DIFFERENCE', flush=True)
            failures += not match
    print(f'{len(sources) - failures}/{len(sources)} matched')
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
