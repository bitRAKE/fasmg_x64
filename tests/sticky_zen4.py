"""Check the sticky-bit reduction in the actual console host, including rounding."""
import json
from pathlib import Path
import subprocess
import tempfile

from bench_zen4 import ROOT, Case, run

SOURCE = ROOT / 'core/x86_64/windows/fasmg.asm'
PROBE = """
    mov r12d,1048576
  repeat_conversion:
    lea rsi,[sticky_input]
    mov rdi,[temporary_floats]
    call number_to_float
    cmp dword [rdi+FloatData.mantissa+12],1
    jne bad_sticky
    dec r12d
    jnz repeat_conversion
    jmp assemble
  bad_sticky:
    winapi ExitProcess,7
"""


def main():
    results = []
    with tempfile.TemporaryDirectory(dir=ROOT/'build') as temp:
        folder = Path(temp)
        (folder/'fasmg.manifest').write_bytes(SOURCE.with_suffix('.manifest').read_bytes())
        asm = folder/'probe.asm'
        # 4,096 discarded bytes, four rounding bytes at the tie, 16
        # mantissa bytes with only their most significant bit set.
        for label, offset in [('bottom', 0), ('top', 4095)]:
            data = f"""
    mov dword [sticky_input],4116
    mov byte [sticky_input+4+{offset}],1
    mov byte [sticky_input+4+4099],80h
    mov byte [sticky_input+4+4115],80h
"""
            text = SOURCE.read_text().replace('  assemble:', data + PROBE + '  assemble:')
            asm.write_text(text.replace("  include '../variables.inc'", "  include '../variables.inc'\n  sticky_input rb 4120"))
            hosts = {}
            for name, options in [('reference', []), ('zen4', ['-i', 'FASMG_ZEN4 = 1'])]:
                hosts[name] = folder/(name+'.exe')
                subprocess.run([ROOT/'fasmg.exe', '-n', *options, asm, hosts[name]], cwd=SOURCE.parent, check=True)
            src = label+'.asm'
            (folder/src).write_text('db 1')
            results.append(run(Case(folder, src, (), (), 'probe.bin'), hosts, 9, folder))
    (ROOT/'build/sticky_zen4.json').write_text(json.dumps(results, indent=2))


if __name__ == '__main__':
    main()
