"""Compare fasmg.exe with a reference on randomly generated sources.

Each seed yields sixty statements with edge-case operands. Statements with
errors are dropped and the rest is assembled again, until the source is valid
or nothing is left. Exit code, output file and messages have to agree.

A reference that times out or runs out of memory is inconclusive, since the
32-bit core does not terminate when zero is divided by a long divisor and has
less memory. A crash of the candidate always counts. Use --memory to build
the VERIFY_MEMORY variant and test that instead.
"""
import argparse
import concurrent.futures as futures
import os
from pathlib import Path
import random
import re
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
if os.name == 'nt':
    HOST, CANDIDATE, REFERENCE = 'windows', 'fasmg.exe', 'fasmg-win32x64.exe'
    CRASH = 0xC0000005, 0x80000003
else:
    # Use tests/linux.py --fuzz to provide both.
    HOST, CANDIDATE, REFERENCE = 'linux', 'build/fasmg', 'core/fasmg.x64'
    CRASH = tuple(2**32 - signal for signal in (4, 5, 6, 7, 8, 11))

EDGE=[0,1,2,3,7,8,15,16,31,32,33,63,64,65,127,128,255,256,257,0x7fff,0x8000,0xffff,0x10000,0x7fffffff,0x80000000,0xffffffff,0x100000000,0x7fffffffffffffff,1<<63,(1<<64)-1,1<<64,(1<<128)-1,1<<128]
def num(r):
    k=r.random()
    if k<.5: v=r.choice(EDGE)
    elif k<.8: v=r.randrange(40)
    else: v=r.getrandbits(r.choice([8,16,31,32,33,64,100,200,600]))
    return f'(-{v})' if r.random()<.25 else str(v)
def small(r): return str(r.choice([0,1,2,3,4,5,7,8,9,15,16,17,24,31,32,33]))
def fl(r): return r.choice(['0.0','1.0','-1.5','3.14159','1e300','1e-300','1e4900','1.5e-5000','0.1','65504.0','65520.0','5.9e-8','1f','2.5e-324'])
def st(r): return r.choice(["''","'a'","'ab'","'abcd'","'abcdefgh'","'it''s'","'0123456789abcdefXYZ'",'"\x80\xff"'])
SYM=['a','b','c','n.x','n.y','n','e1','e2','lab','fwd','fwd2','s1','str1','undefd','a?','r1','r2','area1','vv']
def ex(r,d=0):
    k=r.random()
    if d>3 or k<.3: return num(r)
    if k<.42: return r.choice(SYM)
    if k<.47: return fl(r)
    if k<.52: return st(r)
    if k<.55: return r.choice(['$','$$','%','%%','$%','$%%','+'+num(r),'-'+num(r)])
    if k<.75: return f'({ex(r,d+1)} {r.choice(["+","-","*","/","mod","and","or","xor"])} {ex(r,d+1)})'
    if k<.82: return f'({ex(r,d+1)} {r.choice(["shl","shr"])} {small(r)})'
    if k<.93: return f'({r.choice(["not","bsf","bsr","string","float","trunc","lengthof","sizeof","+","-"])} {ex(r,d+1)})'
    if k<.97: return f'({ex(r,d+1)} {r.choice(["scale","element","metadata","elementof","scaleof","metadataof","elementsof","bswap"])} {small(r)})'
    return f'({r.choice(["metadata","element","scale"])} {small(r)} {r.choice(["of",""])} {r.choice(["r1","r2","(r1*3+r2+7)"])})'
def cond(r):
    k=r.random()
    if k<.6: return f'{ex(r,1)} {r.choice(["=","<>","<",">","<=",">="])} {ex(r,1)}'
    if k<.7: return f'{ex(r,1)} eqtype {ex(r,1)}'
    if k<.8: return f'{ex(r,1)} relativeto {ex(r,1)}'
    if k<.9: return f'{r.choice(["defined","used","definite"])} {r.choice(SYM)}'
    return f'~ ({cond(r)}) {r.choice(["&","|"])} {cond(r)}'
def stm(r,i):
    k=r.randrange(26); s=r.choice(SYM)
    D=r.choice(['db','dw','dd','dp','dq','dt','ddq','dqq','ddqq'])
    if k<6: return f'{D} {", ".join(ex(r) for _ in range(r.randrange(1,4)))}'
    if k==6: return f'{D} {small(r)} dup ({ex(r,2)}, {ex(r,2)})'
    if k==7: return f'q{i} = {ex(r)}\n{D} q{i}'
    if k==8: return f'q{i} equ {ex(r)} + {r.choice(SYM)}\n{D} q{i}'
    if k==9: return f'if {cond(r)}\n db 1\nelse if {cond(r)}\n db 2\nelse\n db 3\nend if'
    if k==10: return f'repeat {small(r)}, k:{ex(r,2)}\n db k and 0FFh, % and 0FFh\nend repeat'
    if k==11: return f'rb {small(r)}\ndb 9'
    if k==12: return f'load w{i}:{small(r)} from {r.choice(["area1","lab","$$"])}:{small(r)}\ndb w{i}'
    if k==13: return f'load w{i}:{small(r)} from {ex(r,2)}\ndqq w{i}'
    if k==14: return f'store {ex(r,2)}:{small(r)} at {r.choice(["area1:",""])}{ex(r,2)}'
    if k==15: return f'virtual at {ex(r,2)}\n {D} {ex(r,2)}\n v{i}::\nend virtual\nload w{i}:{small(r)} from v{i}:{ex(r,2)}\ndqq w{i}'
    if k==16: return f"match x {r.choice([',','+','=a','(y)','y'])} z, {ex(r)} {r.choice([',','+','a'])} {ex(r)}\n db `x, `z\nend match"
    if k==17: return f"irp <p,t>, {', '.join(ex(r,2) for _ in range(r.randrange(1,6)))}\n db `p, `t\nend irp"
    if k==18: return f"eval 'db ', `{s}, ' , {num(r)} and 255'"
    if k==19: return f"t{i} {D} {ex(r,2)}\ndb sizeof t{i}, t{i} - $$ and 0FFh"
    if k==20: return f"calminstruction c{i} u*, t\n local v, z\n compute v, {ex(r)}\n compute z, u\n check {cond(r)}\n jyes k\n emit {small(r)}, v\n exit\nk: emit {small(r)}, z\n load v, $$, {small(r)}\n emit 8, v\nend calminstruction\nc{i} {ex(r,2)}, {ex(r,2)}"
    if k==21: return f"calminstruction c{i} u, t&\n local v\n {r.choice(['arrange v, u + =a','stringify u','transform u','transform u, n','take v, u','match v=+u, u','compute v, lengthof u'])}\n {r.choice(['stringify v','arrange v, v','compute v, v','arrange u, v'])}\n assemble v\nend calminstruction\nc{i} {ex(r,2)}, {ex(r,2)}"
    if k==22: return f'org {ex(r,2)}\nl{i} {D} ?\n {D} l{i}'
    if k==23: return f'section {ex(r,2)}\ndb $% and 255, $%% and 255'
    if k==24: return f'namespace {r.choice(["n","a","lab","m"])}\n dd {r.choice(["x","y","a","c"])}\n z{i} = {ex(r,2)}\nend namespace'
    return f'rmatch x {r.choice([",","+","(y)"])} z, {ex(r)} {r.choice([",","+"])} {ex(r)}\n db `x, `z\nend rmatch'
PRE='''element r1 : 5
element r2 : 'q'
a = 5
b := 300
namespace n
 x = 7
 y := -3
end namespace
e1 equ 2+3
e2 equ (a*b)
s1 equ some text
str1 = 'string value'
define vv a b
lab: dd 1,2
virtual at 100h
 area1:: db 'virtual area data', 16 dup 0AAh
end virtual
'''
POST='\nfwd = 1234\nfwd2 := -77\n'


def program(statements):
    return (PRE + '\n'.join(statements) + POST).encode('latin1')


def run(exe, folder, source, timeout):
    folder.mkdir(exist_ok=True)
    (folder / 'fuzz.asm').write_bytes(source)
    out = folder / 'fuzz.bin'
    out.unlink(missing_ok=True)
    try:
        p = subprocess.run([exe, '-n', '-e100000', '-p20', 'fuzz.asm', 'fuzz.bin'], cwd=folder,
                           env=dict(os.environ, INCLUDE=''), capture_output=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return None, b'', b'', None
    return (p.returncode & 0xffffffff, p.stdout, p.stderr,
            out.read_bytes() if out.exists() else None)


def check(seed, work, args):
    rng = random.Random(seed)
    lines = [stm(rng, i) for i in range(60)]
    for _ in range(14):
        ref = run(args.reference, work / f'{seed}r', program(lines), args.timeout)
        new = run(args.candidate, work / f'{seed}n', program(lines), args.timeout)
        if new[0] in CRASH:
            return seed, f'crash {new[0]:#x}', lines
        if ref[0] in (None, 3):
            return seed, None, lines
        if ref != new:
            return seed, f'reference {ref[0]}, candidate {new[0]}', lines
        if ref[0] != 2:
            return seed, '', lines
        bad = {int(n) for n in re.findall(rb'fuzz\.asm \[(\d+)\]', ref[2])}
        line, kept = PRE.count('\n') + 1, []
        for text in lines:
            end = line + text.count('\n') + 1
            if not any(line <= b < end for b in bad):
                kept.append(text)
            line = end
        lines = kept if len(kept) < len(lines) else lines[:len(lines) // 2]
    return seed, None, lines


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--candidate', type=Path, default=ROOT / CANDIDATE)
    parser.add_argument('--reference', type=Path, default=ROOT / REFERENCE)
    parser.add_argument('--memory', action='store_true')
    parser.add_argument('--seed', type=int, default=1, help='first seed')
    parser.add_argument('--seconds', type=float, default=45)
    parser.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) // 2))
    parser.add_argument('--timeout', type=float, default=8)
    args = parser.parse_args()
    args.reference = args.reference.resolve()
    args.candidate = args.candidate.resolve()
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build, prefix='fuzz ') as temp:
        work = Path(temp)
        if args.memory:
            probe = work / 'memory.exe'
            subprocess.run([args.candidate, '-n', '-i', 'VERIFY_MEMORY = 1',
                            ROOT / 'core/x86_64' / HOST / 'fasmg.asm', probe], check=True)
            args.candidate = probe
        stop = time.monotonic() + args.seconds
        agreed = unknown = 0
        failed = []
        with futures.ThreadPoolExecutor(args.jobs) as pool:
            seed, pending = args.seed, set()
            while pending or time.monotonic() < stop:
                while len(pending) < args.jobs and time.monotonic() < stop:
                    pending.add(pool.submit(check, seed, work, args))
                    seed += 1
                done, pending = futures.wait(pending, return_when=futures.FIRST_COMPLETED)
                for item in done:
                    number, verdict, lines = item.result()
                    agreed += verdict == ''
                    unknown += verdict is None
                    if verdict:
                        failed.append(number)
                        saved = build / f'fuzz-{number}.asm'
                        saved.write_bytes(program(lines))
                        print(f'seed {number}: {verdict}, saved as {saved}')
    print(f'{agreed} agreed, {unknown} inconclusive, {len(failed)} differ')
    raise SystemExit(bool(failed))


if __name__ == '__main__':
    main()
