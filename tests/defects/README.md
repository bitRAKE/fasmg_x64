# Defect cases

Each source in this folder shows one defect that was found in a core of this
repository. The comment at its top names the syntax it affects, what to expect
and the cause. The source checks itself with `assert`, so any fasmg can run it:

```powershell
core\fasmg.exe tests\defects\polynomial-by-long-divisor.asm build\out.bin
```

[defects.py](../defects.py) runs all cases on every host and compares the
outcomes with the records in the sources:

```powershell
py -3 tests\defects.py --history --patched
```

`--history` also runs each case on the native build before its fix, to prove that
the case detects the defect. `--patched` builds both 32-bit hosts with
[x86_32.patch](x86_32.patch) and expects them to behave like the AMD64 core.

## For upstream

Seven of the cases concern the original 32-bit core, version g.l8vn. Six fail
visibly, and one is a read of released memory without a known symptom. The
sources in `core/x86_32` are unchanged here.

| Case | g.l8vn (32-bit) | Where |
| --- | --- | --- |
| [zero-by-long-divisor](zero-by-long-divisor.asm) | Does not terminate | `divide_term_values` in `expressions.inc` |
| [label-of-long-address](label-of-long-address.asm) | Access violation or "not enough memory" | `define_data_label` in `directives.inc` |
| [polynomial-by-long-divisor](polynomial-by-long-divisor.asm) | Rejects a valid division | `test_remainder` in `expressions.inc` |
| [offset-past-2g](offset-past-2g.asm) | Address is 4 GiB too low | `get_current_address_value` in `output.inc`, `push_current_address` in `expressions.inc` |
| [not-zero-cursor](not-zero-cursor.asm) | "Not enough memory" with 10 million units | `invert_zero` in `expressions.inc` |
| [load-after-failed-data](load-after-failed-data.asm) | Result depends on old memory contents | `fit_float` in `floats.inc`, `calm_emit` in `calm.inc`, data directives in `directives.inc` |
| [base-address-moves](base-address-moves.asm) | Reads a released block, result still correct | `area_address_value` in `expressions.inc` |

The patch also corrects the cursor of
[computed-value-cursor](computed-value-cursor.asm), which only wastes a few
bytes in the 32-bit core. [integer-to-float](integer-to-float.asm) was an error
of the AMD64 port alone.

The paths in the patch are those of the upstream repository. Apply it there with
`git apply x86_32.patch`. The smallest examples:

```
dd 0 mod (1 shl 32)                             ; does not terminate

base = 0                        ; access violation or "not enough memory"
repeat 453
	element section_base#%
	base = base + section_base#%
end repeat
org base
item db 42
assert item - base = 0

element e                                       ; cannot subdivide variable term
x = (e*(6 shl 70) + (4 shl 70)) / (2 shl 70)

virtual at 0                                    ; assertion failed
	rb 1 shl 31
	assert $ = 1 shl 31
end virtual
```

## Adding a case

Keep the source independent of other files. Describe syntax, expectation and
cause, and record the outcome of each core. The fields `x86_32`, `x86_64`,
`fixed`, `options` and `reject` are explained in `defects.py`. `fixed` names the
commit with the correction, and its parent has to fail.
