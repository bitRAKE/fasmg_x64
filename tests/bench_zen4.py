"""Paired end-to-end timings on a machine able to execute the fixed target."""
import argparse
import json
from pathlib import Path
from statistics import median, quantiles
import tempfile

from external import ROOT, Case, assemble, corpus, digest


def workloads(folder, projects):
    for name, data in (
        ('names', b'counter := 7\ndd later\n' + b'db counter\n' * 200000 + b'later:=1\n'),
        ('mixed-case', b'Accumulator? := 7\n' + b'db ACCUMULATOR\n' * 200000),
        ('literal', (b"db '" + b'x' * 127 + b"'\n") * 90000),
        ('escapes', (b"db '" + (b'a' * 47 + b"''") * 3 + b"b'\n") * 60000),
        ('multiply', b'repeat 150000\n dq 1.2345678 * 9.87654321\nend repeat\n'),
        ('nested', b'macro descend: n\n if n > 0\n descend n-1\n end if\n db 1\nend macro\n'
                   + b'descend 180\n' * 200),
        ('macros', b'macro wrap x\n db x\nend macro\n' + b'wrap 1\n' * 100000),
    ):
        src = name + '.asm'
        (folder / src).write_bytes(data)
        yield Case(folder, src, (), (), name + '.bin')
    yield Case(ROOT, 'core/x86_64/windows/fasmg.asm', (), (), 'fasmg.exe')
    if projects:
        for case in corpus(ROOT.parent, Path(r'C:\_0\gBASIC\001\project\fsprite')):
            if case.source in ('examples/d3d12/d3d12.asm', 'tests/vk/everything.asm') or case.output == 'fsprite.ir':
                yield case


def run(case, hosts, rounds, folder):
    expected = None
    pairs = []
    for i in range(rounds + 1):
        times = {}
        for key in (hosts if i % 2 else reversed(hosts)):
            with tempfile.TemporaryDirectory(dir=folder) as out:
                seconds, fingerprint = assemble(case, hosts[key], Path(out), 120)
            if expected is None:
                expected = fingerprint
            if expected != fingerprint:
                raise ValueError(f'{case.name} changed output on {key} run {i}')
            times[key] = seconds * 1000
        if i:
            pairs.append(times)
    delta = [100 * (p['zen4'] / p['reference'] - 1) for p in pairs]
    q1, mid, q3 = quantiles(delta, n=4, method='inclusive')
    print(f'{case.source:36} ' + ' '.join(f'{median(p[key] for p in pairs):8.2f}' for key in hosts)
          + f' ms   {q1:+.2f} {mid:+.2f} {q3:+.2f}%  faster {sum(x < 0 for x in delta)}/{rounds}', flush=True)
    return dict(source=case.source, ms=pairs, delta_pct=delta, output=expected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=ROOT/'fasmg.exe')
    parser.add_argument('--candidate', type=Path, default=ROOT/'build/fasmg_zen4.exe')
    parser.add_argument('--rounds', type=int, default=9)
    parser.add_argument('--projects', action='store_true')
    parser.add_argument('--report', type=Path, default=ROOT/'build/bench_zen4.json')
    parser.add_argument('--match', nargs='+', default=[])
    args = parser.parse_args()
    if args.rounds < 3 or not args.rounds % 2:
        parser.error('use an odd number of pairs, at least three')
    hosts = dict(reference=args.reference.resolve(), zen4=args.candidate.resolve())
    result = dict(hosts={name: digest(path) for name, path in hosts.items()}, cases=[])
    with tempfile.TemporaryDirectory(dir=ROOT/'build') as folder:
        for case in workloads(Path(folder), args.projects):
            if not args.match or any(s in case.source for s in args.match):
                result['cases'].append(run(case, hosts, args.rounds, folder))
                args.report.write_text(json.dumps(result, indent=2))
    if not result['cases']:
        parser.error('no matching workload')


if __name__ == '__main__':
    main()
