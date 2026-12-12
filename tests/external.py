"""Compare the two AMD64 hosts on real projects. Include Win32 for correctness."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from hashlib import sha256
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


@dataclass(frozen=True)
class Case:
    folder: Path
    source: str
    includes: tuple
    init: tuple
    output: str
    benchmark: bool = False

    @property
    def name(self):
        return f'{self.folder.name}/{self.source} -> {self.output}'


def corpus(git, fsprite):
    psdk = git / 'psdk.fasmg'
    vk = git / 'vk.fasmg'
    gui = git / 'vk.gui'
    game = git / 'vk.game'
    fasm = git / 'fasm2/include'
    # The PSDK supplies its own x86 language and format dispatcher.
    for stem in ('examples/dirlist/dirlist', 'examples/d3d12/d3d12',
                 'examples/fontstudio/fontstudio', 'examples/jsonlist/jsonlist',
                 'examples/imgconv/imgconv', 'examples/filehash/filehash',
                 'modules/directory', 'modules/sha256', 'modules/json/json_parse',
                 'modules/asmrl/trigonometry_f32', 'modules/edit/edit_view'):
        yield Case(psdk, stem + '.asm', (psdk/'include', psdk/'modules', vk), (),
                   Path(stem).name + '.obj', stem == 'modules/edit/edit_view')

    prelude = ("Include('fasm2.inc')",)
    for stem in ('tests/vk/everything', 'tests/vk/lazy_probe', 'tests/ranges_probe',
                 'examples/debug/00_lifecycle', 'examples/recipes/compute_noapi',
                 'examples/recipes/reduce_noapi', 'examples/loaders/dynamic_app',
                 'examples/loaders/dynamic_device', 'examples/loaders/static',
                 'examples/loaders/mixed', 'examples/loaders/iat',
                 'examples/loaders/comdat_device', 'examples/loaders/comdat_app'):
        yield Case(vk, stem + '.asm', (fasm, vk), prelude,
                   Path(stem).name + '.obj', stem == 'tests/vk/everything')

    for app in ('hello', 'studio', 'docking', 'fields', 'overlay'):
        for stem, output in [('header', 'vkgui_shared.slang'), ('form_file', 'form.bin'),
                             (app, app + '.obj')]:
            yield Case(gui, f'examples/{app}/{stem}.asm', (fasm, vk), prelude,
                       output, stem == 'studio')

    for stem, output in [('machine/records', 'game_shared.slang'),
                         ('build/sample/form-header', 'form.slang'),
                         ('build/sample/form-names', 'form_names.inc'),
                         ('build/sample/form-ui', 'form.obj'),
                         ('build/sample/editor', 'editor.obj')]:
        yield Case(game, stem + '.asm', (fasm, vk, gui), prelude,
                   output, stem.endswith('/editor'))

    basic = fsprite.parents[1] / 'basic'
    for program in ('fsprite', 'poses', 'states'):
        if program == 'states':
            targets = [('x64', '', '-x64.exe'), ('x86', '', '-x86.exe'),
                       ('wasm', '', '.wasm'), ('c', '', '.c'), ('ir', '', '.ir')]
        else:
            targets = [('x64', 'gfx/' + api, '-' + api + '.exe')
                       for api in ('vulkan', 'opengl', 'dx12')]
            targets += [('wasm', 'gfx/webgl', '.wasm'), ('ir', 'gfx/table', '.ir')]
        for backend, graphics, suffix in targets:
            modules = [backend, graphics, 'basic']
            init = tuple(f"include '{basic / name}.g'" for name in modules if name)
            yield Case(fsprite, program + '.gbas', (fasm,), prelude + init,
                       program + suffix, program == 'fsprite' and graphics == 'gfx/vulkan')


def digest(path):
    sha = sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            sha.update(chunk)
    return sha.hexdigest()


def assemble(case, exe, work, timeout, options=()):
    env = dict(os.environ, INCLUDE=os.pathsep.join(map(str, case.includes)))
    # Always give every host the same output name and an empty directory.
    dest = work / case.output
    args = [exe, *options, '-n', '-e50', '-i', 'define %t 0']
    # gBASIC selects the PE format while including the backend, so
    # __TIME__ must be pinned before loading any project headers.
    for command in ('__TIME__=0', *case.init):
        args += ['-i', command]
    args += [case.folder / case.source, dest]
    start = time.perf_counter()
    proc = subprocess.run(args, cwd=case.folder, env=env, capture_output=True, timeout=timeout)
    elapsed = time.perf_counter() - start
    if proc.returncode or not dest.is_file() or dest.stat().st_size == 0:
        message = (proc.stderr or proc.stdout)[:700].decode('utf-8', errors='replace')
        raise ValueError(f'exit {proc.returncode}, no usable output: {message}')
    files = {p.name: (p.stat().st_size, digest(p)) for p in work.iterdir() if p.is_file()}
    return elapsed, dict(files=files, stdout=sha256(proc.stdout).hexdigest(),
                         stderr=sha256(proc.stderr).hexdigest())


def check(case, hosts, repeat, timeout, options):
    samples = {name: [] for name in hosts}
    row = dict(case=case.name, seconds=samples)
    names = list(hosts)
    with tempfile.TemporaryDirectory(dir=ROOT/'build', prefix='external ') as folder:
        work = Path(folder) / 'out'
        for index in range(repeat):
            # Rotate which assembler goes first. Compare repeated runs too.
            for name in names:
                try:
                    work.mkdir()
                    elapsed, fingerprint = assemble(case, hosts[name], work, timeout,
                                                    options.get(name, ()))
                    samples[name].append(elapsed)
                    if 'expected' not in row:
                        row['expected'] = fingerprint
                    elif fingerprint != row['expected']:
                        row['actual'] = fingerprint
                        expected = row['expected']
                        actual = fingerprint['files']
                        changed = sorted(k for k in actual.keys() | expected['files'].keys()
                                         if actual.get(k) != expected['files'].get(k))
                        changed += [k for k in ('stdout', 'stderr') if fingerprint[k] != expected[k]]
                        raise ValueError('different ' + ', '.join(changed))
                    for output in work.iterdir():
                        output.unlink()
                    work.rmdir()
                except (OSError, ValueError, subprocess.TimeoutExpired) as error:
                    row['error'] = f'{name} round {index + 1}: {error}'
                    return row
            names = names[1:] + names[:1]
    row['medians'] = {name: statistics.median(values) for name, values in samples.items()}
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--git', type=Path, default=ROOT.parent)
    parser.add_argument('--fsprite', type=Path, default=Path(r'C:\_0\gBASIC\001\project\fsprite'))
    parser.add_argument('--reference', type=Path, help='override the default comparison hosts')
    parser.add_argument('--arena-mib', type=int, help='also test ordinary and large symbol arenas')
    parser.add_argument('--baseline', type=Path, help='earlier native build')
    parser.add_argument('--candidate', type=Path)
    parser.add_argument('--match', default='', help='case name contains this text')
    parser.add_argument('--jobs', type=int, default=1, help='parallel correctness checks')
    parser.add_argument('--benchmark', action='store_true', help='one workload per project')
    parser.add_argument('--repeat', type=int, help='rounds per case, default 3 for benchmark or 1')
    parser.add_argument('--timeout', type=int, default=120)
    parser.add_argument('--report', type=Path, help='write timings and fingerprints as JSON')
    args = parser.parse_args()
    repeat = args.repeat if args.repeat is not None else (3 if args.benchmark else 1)
    if min(repeat, args.jobs, args.timeout) < 1:
        parser.error('jobs, repeat and timeout must be positive')
    if args.jobs > 1 and (args.benchmark or repeat > 1):
        parser.error('repeat timing runs require --jobs 1')
    hosts = {}
    options = {}
    if args.reference:
        hosts['reference'] = args.reference.resolve()
    else:
        hosts['win32x64'] = ROOT/'fasmg-win32x64.exe'
        if not args.benchmark:
            hosts['win32'] = ROOT/'core/fasmg.exe'
    if args.baseline:
        hosts['baseline'] = args.baseline.resolve()
    if args.candidate:
        hosts['candidate'] = args.candidate.resolve()
    hosts['native'] = ROOT/'fasmg.exe'
    if args.arena_mib is not None:
        if not 1 <= args.arena_mib <= 4095 or args.jobs != 1:
            parser.error('--arena-mib requires a size of 1..4095 and --jobs 1')
        for name, switch in [('ordinary', '-a'), ('large', '-l')]:
            hosts[name] = hosts['native']
            options[name] = [f'{switch}{args.arena_mib}']
    for exe in hosts.values():
        if not exe.is_file():
            parser.error(f'missing assembler {exe}')
    cases = [c for c in corpus(args.git.resolve(), args.fsprite.resolve())
             if (not args.benchmark or c.benchmark) and args.match.lower() in c.name.lower()]
    if not cases:
        parser.error('no matching cases')
    (ROOT/'build').mkdir(exist_ok=True)
    results = []
    if args.jobs > 1:
        print('Parallel verification only. Use --benchmark for serial timings.')
    print('Seconds per host in order', *hosts, flush=True)
    with ThreadPoolExecutor(args.jobs) as pool:
        for row in pool.map(lambda c: check(c, hosts, repeat, args.timeout, options), cases):
            results.append(row)
            status = row.get('error') or ' '.join(f'{v:.3f}' for v in row['medians'].values())
            print(row['case'], status, flush=True)
    failures = sum('error' in row for row in results)
    if args.report:
        report = dict(hosts={k: digest(v) for k, v in hosts.items()}, jobs=args.jobs,
                      rounds=repeat, options=options, results=results)
        args.report.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(f'{len(cases)-failures}/{len(cases)} matched')
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
