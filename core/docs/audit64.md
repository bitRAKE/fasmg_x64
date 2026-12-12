# AMD64 core audit

Reviewed the g.l8vn Windows console port at `d3280c0` against upstream
`e888130` and the earlier Windows AMD64 host at `2d99541` in fasmg_x86.
The external-project follow-up covers the wide integer fix at `ba977f8`.
This review covers the native core, its Windows projection and the emitted
PE. The other hosts are comparison targets.

**Main findings.** The data-label workspace fix is in `d3280c0`.
The fsprite tests exposed a second pointer error in wide integer to
float conversion, fixed in `ba977f8`. The next correctness work is to
check large reservations before narrowing them. Four changes to memory
exchanges more than halved median self-build time on the test machine.
The [external measurements](#external-projects) compare the same
optimization on project builds. It remains on a separate branch.

## Source layout and synchronization

[The native tree](../source64) contains the AMD64 counterparts of the
same-named files in [the original tree](../source). The reorganization in
`6f56756` left the executable byte-identical. Git reports the same tree object
for `e888130:core/source` and `d3280c0:core/source`.

| Change under review | Where to compare |
| --- | --- |
| Language semantics, parsing, arithmetic, CALM | Compare matching `.inc` files in the two trees by routine label. Carry changes across explicitly. |
| Windows command line, PE layout, system services | Compare [windows](../source64/windows) with `core/source/windows/x64` in fasmg_x86 at `2d99541`. The latter still uses 32-bit core pointers. |
| Version and diagnostics | [version.inc](../source64/version.inc) and [messages.inc](../source64/messages.inc) are independent copies, identical to upstream at this baseline. Update them with the corresponding language changes. |
| Allocation | The Windows projection implements the heap interface in [system.inc](../source64/windows/system.inc). There is no native dependency on `core/source/malloc.inc`. |

The native host builds with the two include trees `core/examples/x86/include`
and `packages/x86/include` alongside `core/source64`. This was tested with
`core/source` absent and `INCLUDE` empty. The entry point is
[windows/fasmg.asm](../source64/windows/fasmg.asm). Only Windows currently
projects this core. The Linux and macOS x64 directories in the original
tree use their own host arrangements.

For an upstream sync, use the previous upstream commit as the left side
of the diff. Review the old and new versions of a routine before translating
its operands. A textual register substitution can change a carry chain,
a signed comparison or a length field.

```powershell
git diff e888130 HEAD -- core/source
git diff --no-index -- core/source/expressions.inc core/source64/expressions.inc
git -C C:\git\fasmg_x86 diff 2d99541 HEAD -- core/source
```

The middle command normally returns 1 because the files differ.

## Correctness findings

### Fixed — address record moved while appending label metadata

[output.inc](../source64/output.inc) returns the start of the assembly
workspace in RSI and the address length in ECX from
`get_current_address_value`. In [directives.inc](../source64/directives.inc),
`define_data_label` reserves another 16 bytes for the data-unit size and
terminator. A growing `reserve_workspace` adjusts RDI to the new end of used
data and leaves RSI untouched. Subtracting the old RSI from the new RDI
then gave an invalid length and the value copy read from the old block.

This valid source reproduced an access violation on the pre-fix build.

```asm
org 1 shl (4072*8)
item db 42
assert item = 1 shl (4072*8)
assert sizeof item = 1
```

The constant takes 4,073 bytes. The four-byte length and eight-byte
terminator bring the record to 4,085 bytes. The address fits the initial
4,096-byte workspace. The extra reservation takes it to 4,101 bytes.
The fix reloads RSI from the workspace descriptor after the call.
`test_label_after_workspace_growth` covers six sizes around that boundary
and checks the address, data-unit size and output bytes.

### Fixed — wide integer conversion truncated an AMD64 pointer

All 15 fsprite builds reached the same failure in
[floats.inc](../source64/floats.inc). A minimal reproducer is independent
of the gBASIC macros.

```asm
dq ((1 shl 160) + 1) + 0.0
```

`number_to_float` keeps a 16-byte mantissa and four bytes of rounding
information. For longer integers `unsigned_tail_contraction` scans the
remaining low bytes to determine whether any bits are set. The loop
decremented EBX, clearing the high half of the address before the byte
load through RBX. The fix decrements RBX. The limb and flag operations
retain their original widths.

`test_wide_integer_to_float` checks 14 signed cases against both the
Win32 assembler and Python's binary64 conversion. The test covers short
tails, the first byte beyond the rounding tail, and values up to 1,001 bits.

### Open — large allocations and moving buffers

These are code-review findings. The multi-gigabyte cases have not been
run with real allocations.

| Priority | Routine and observation | Proposed change and verification |
| --- | --- | --- |
| High | [expressions.inc](../source64/expressions.inc) `convert_number_back` computes `(length + 2) * 4` using `shl ecx,2`. For a length of `0x3ffffffe` the reserve becomes zero. The later LEA computes the destination with a full-width index. | Shift RCX and reject an unrepresentable capacity before any copy. Test the size calculation independently at the last fitting length and the next two lengths. |
| High | [directives.inc](../source64/directives.inc) `add_directive_block` rounds additional data to four bytes with DEC, AND and ADD on ECX. The caller `conditionally_repeated_block` has already added header and optional context bytes in RCX. | Round in RCX, check the whole frame including the source snapshot and then narrow. Preserve the zero-byte case. Exercise counts near the capacity limit with a test allocator. |
| High | The core has 134 direct calls to `reserve_workspace` in [assembler.inc](../source64/assembler.inc) and its callers. A saved pointer can survive in another register, on the stack or in a global when a block moves. | Add a test allocator that always moves on growth, copies the valid bytes and retires the old allocation. Stress nested MATCH, CALM literal conversion, error snapshots and labels. Use offsets or reload bases across calls. |
| Medium | `reserve_workspace`, `grow_stack`, [symbols.inc](../source64/symbols.inc) `expand_value` and [output.inc](../source64/output.inc) `initialize_output` each round capacity using bit scans and shifts. For example, a 3 GiB request in `reserve_workspace` rounds to 4 GiB and the dword result fails the growth check. | Check the minimum in 64 bits first. If the preferred growth exceeds the limit, consider an exact aligned allocation when it fits. Test both successful growth and controlled failure. |
| Medium | [reader.inc](../source64/reader.inc) `tokenize_source` initially asks for twice the source length including NUL plus 22. Even a mostly literal source near 2 GiB can exceed the buffer ceiling before tokenization. | Separate the initial estimate from the necessary reserve. Measure expansion on identifier-heavy and literal-heavy files before changing the growth rule. |

The Windows allocator accepts at most `0xfffffff0` bytes per request,
rounds up to 16 and returns the capacity in ECX. Smaller allocations can also fail. Individual value
lengths, source offsets and area lengths are still dwords. File positions
and aggregate output offsets are qwords. The high-address probe and the
sparse-file test exercise different properties. Neither measures a live
heap exceeding 4 GiB.

## AMD64 implementation notes

### Register and system interface

* The core uses a private register convention. RSI and RDI usually walk
  packed streams. RBP must point at `characters` before `assembly_init`.
  [reader.inc](../source64/reader.inc) uses AH with `[rbp+rax]`. An extended
  base or index would require a REX prefix, which excludes AH. R10 is
  scratch for widened operands. The host uses R12 through R15.
* [selfhost.inc](../source64/windows/selfhost.inc) saves RSP in R15, aligns
  the stack and uses `invoke` from the bundled `proc64.inc` for Win64
  arguments and home space. Stack saves occupy eight bytes. For example,
  `symbols.inc` reads ECX from `[rsp]` to recover the low dword of a saved
  string length. `std` regions in token comparison and float shifting
  restore direction with `cld`. Keep calls out of those regions.
* `malloc`, `malloc_fixed` and `malloc_growable` share one implementation.
  `realloc` can change the base. `open` and `create` return the handle in
  RBX. `read` and `write` expect an exact byte count. `lseek` joins the
  EDX:EAX pair for SetFilePointerEx and splits the result again. The
  seemingly redundant `mov eax,eax` clears the upper half before the OR.
* The Windows host supplies `LINE_FEED` and `emit_include_name`. The latter
  writes a UTF-16 environment key at `include_variable` in
  [tables.inc](../source64/tables.inc). The command line and environment
  cross into the core as UTF-8. Source text and display output are byte
  streams. [directives.inc](../source64/directives.inc) still splits INCLUDE
  on semicolons and accepts both slash directions. A future Unix projection
  should review these policies, path construction and file-open semantics.
* The PE requests OS and subsystem 10.0, a console, large-address awareness,
  high-entropy ASLR and NX. The preferred base is `0x140000000`.
  RIP-relative references coexist with absolute qword entries. The PE
  has 199 DIR64 fixups, six in code and 193 in read-only data. The load
  configuration references a writable cookie. There is no exception
  directory or general stack-cookie checking in the private routines.
  Review unwind metadata before exposing this code through a DLL.
* Windows filename conversion uses UTF-8 with flags zero. Document a
  policy for malformed sequences before making it strict. Console writes
  use WriteFile in chunks of at most 51,200 bytes. Test interactive
  non-ASCII output separately from captured byte output. The manifest
  declares long-path awareness. The current Unicode test uses short paths.

### Packed records and streams

The sizes below were read with `sizeof` after including each Windows
entry point. The private `struct` macro adds no implicit alignment.
Changing a field can affect both the record stride and any manually
encoded copies of it.

| Record | Original bytes | AMD64 bytes | Important detail |
| --- | ---: | ---: | --- |
| Workspace | 8 | 16 | Two pointers |
| SourceContext / SourceEntry | 4 / 36 | 4 / 48 | A count followed by entries. Offsets within source text stay dwords. |
| RecognitionContext / LineExcerpt | 8 / 16 | 16 / 32 | Namespace and label pointers. Several iterator paths scale the excerpt index by 32. |
| SymbolTree_Foliage / SymbolTree_Leaf | 24 / 32 | 44 / 56 | An abstract name can use both name fields as full-width identifiers. |
| ValueDefinition | 32 | 44 | `value` can be a pointer, handler or inline value. Lengths, pass and reference count stay dwords. |
| ExpressionTerm | 12 | 20 | A dword of attributes and two qwords for metadata and value |
| CompiledMacroHeader / CompiledMacroArgument | 16 / 16 | 24 / 20 | Symbol leaves are pointers. Literal and default-value offsets stay dwords. |
| DirectiveBlock / Error | 24 / 24 | 32 / 40 | Associated variable-size source snapshots use the new SourceEntry stride. |
| Map / MapEntry | 16 / 16 | 24 / 28 | Pointer-sized buckets and links, dword hash mask and key length |
| OutputArea / AreaHeader | 12 / 12 | 16 / 12 | Cached position and definition pointer are qwords. The header retains three dwords. |
| FileData / FileCache | 12 / 16 | 16 / 20 | File length and cache offset are qwords. A cache chunk has a dword length. |
| FloatData | 24 | 24 | Dword flags and exponent, four 32-bit mantissa segments |

**Keep the producer and consumer together when editing the following formats.**

* `reader.inc` emits a name tag, dword length, bytes, two dword hashes
  and a qword cache slot. Preprocessed name and string references use
  one tag byte plus a qword. A context switch is one byte plus a
  RecognitionContext. Check `assembler.inc`, [console.inc](../source64/console.inc)
  and [calm.inc](../source64/calm.inc) when changing token sizes.
* The evaluation stack uses ExpressionTerm. The compiled expression stream
  uses a dword tag and one or two qword operands, with a lone zero tag at
  the end. Parser operator entries occupy 12 bytes. A saved parenthesis
  link is a four-byte relative position. Review `parse_expression`,
  `calculate_parsed_expression`, [conditions.inc](../source64/conditions.inc)
  and `convert_parsed_expression` together.
* Numeric values begin with a dword length and signed integer bytes.
  Additional polynomial terms carry a qword symbol reference followed by
  a length and coefficient. The reference list ends in a zero qword.
  A dword arithmetic limb and a qword reference can occur consecutively.
  Keep the carry and sign behavior in [floats.inc](../source64/floats.inc)
  and the integer routines when changing address arithmetic.
* A CALM execution unit has a dword source line and a qword handler.
  `emit_calm_jump` emits another qword for the target. Before resolution
  this can hold a symbol leaf. Afterwards `calm_jump` adds the relative
  target to the macro value base. The patch location in UnresolvedJump
  remains a dword. CALM bytecode contains live addresses and is private
  to one process.

## Optimization experiments

**Try the four global exchanges first.** In the reviewed image the
following qwords start at byte 60 of a 64-byte cache line. Each
memory-form XCHG performs a locked read-modify-write spanning two lines.
All four sites operate on private state in the single-threaded console host.

| Global | RVA | Use sites |
| --- | ---: | --- |
| `outer_expression` | `0x1357c` | `conditions.inc` at `check_expression_end` |
| `stored_position` | `0x136fc` | `directives.inc` at `retract_match` and `calm.inc` at `calm_retract_match` |
| `label_leaf` | `0x133bc` | `calm.inc` at the exchange immediately before `call use_available_value` |

The trial replaced `xchg rsi,[stored_position]` with three MOVs.

```asm
mov r11,[stored_position]
mov [stored_position],rsi
mov rsi,r11
```

The three MOVs preserve flags and use R11 as temporary storage. They
give up atomicity. For the sites with a zero input, the next experiment
can load the old value and explicitly clear the slot. Another option is
to align the qword globals in [variables.inc](../source64/variables.inc)
without changing the packed stream formats. Recheck all addresses after
a layout change. Aligning just one field can move the problem elsewhere.

### Measurements

The trials used the byte-identical reorganization at `6f56756`, before
the label fix. Each executable rebuilt its own variant and then assembled
the unchanged baseline source. Both outputs were checked against the
corresponding expected bytes. Six runs per variant used all six orders
of three executables in each group. Times are median wall seconds on one
Ryzen 9 7945HX running Windows 11, including process startup and file I/O.
The two groups had separate baseline runs.

| Group | Variant | Median seconds | Bytes in .text | PE bytes |
| --- | --- | ---: | ---: | ---: |
| A | Baseline | 1.442 | 70,204 | 80,896 |
| A | Use short JRCXZ when in range | 1.408 | 70,041 | 80,384 |
| A | Replace all 104 memory exchanges | 0.573 | 71,144 | 81,408 |
| B | Baseline | 1.550 | 70,204 | 80,896 |
| B | Replace the 28 memory exchanges in symbols.inc only | 1.619 | 70,426 | 80,896 |
| B | Replace the four exchanges above only | 0.688 | 70,247 | 80,896 |

For the exchange trials, replace each memory XCHG with the sequence above
using R11B, R11D or R11 according to operand width. Leave register-register
exchanges alone. In the branch trial, use a direct JRCXZ when
`target - ($ + 2)` fits a signed byte and retain the existing trampoline
otherwise. Disassembly of the baseline showed 38 of 40 sites in range.
A flag-changing TEST/JZ substitution would require checking each caller.

These results identify candidates for follow-up. The four-site trial
ranged from 0.516 to 1.479 seconds. The small branch timing difference
is inconclusive, though the size saving is measurable. Repeat on other
machines and on a symbol-heavy input, an arithmetic input and both
petabyte controls before choosing a default. Run the full regression
suite on any candidate. The later four-site branch received additional
coverage as described below.

### Other opportunities

* [map.inc](../source64/map.inc) `create_string_map` shifts by CL and
  then by two more bits. The four callers request 10, 12, 10 and 7,
  giving 25,088 qword buckets (196 KiB) before any entries. This matches
  the original bucket counts. Measure collision chains, startup and
  resident memory before changing the sizing rule.
* `create_source_entry` grows to the next requested entry with 16-byte
  heap rounding. Beyond the initial 4,000 bytes, each 48-byte entry can
  require another reallocation. Try geometric growth using `grow_stack`.
  Compare allocation counts on the include cycle and ensure the same
  recursion-limit diagnostic and source chain.
* Replace repeated literal strides with named sizes or assembly-time
  assertions. Start with the 12-byte operator entries, the 12-byte CALM
  prefix, 16-byte macro parameter slots and the tokenizer's 22-byte
  reserve. Keep the existing `sizeof.LineExcerpt` and
  `sizeof.MatchedParameter` assertions as examples.

## External projects

[tests/external.py](../../tests/external.py) runs the reference
`core/fasmg.exe`, the corrected native host at `ba977f8` and optionally an
experimental executable. The four-exchange trial at `0aa869a` on
`perf/four-exchanges` includes the same wide-integer fix. Only the
four exchange sequences and the R11 comment differ in the core sources.
The [README](../../README.md#external-projects) gives reproduction commands.

The runner uses the project's own includes for PSDK, the local fasm2
headers for the Vulkan and gBASIC projects, and the existing generated
shader, form and editor inputs. It does not link or execute the products.
It sets `%t` and `__TIME__` to zero **before** including the project
headers. gBASIC opens the PE format in the backend include. Pinning time
afterwards let the timestamp and checksum differ in `states-x64.exe`.
There is no postprocessing or masking of the bytes.

The working copies used PSDK `168b9a76`, vk.fasmg `56a0ffb`, vk.gui
`198d1ff` and fasm2 `4c7f374` as their Git baselines. The fsprite
working copy contained local changes on top of `0835728`. The vk.game
directory had no Git metadata. Generated inputs and local modifications
can change the measurements. Rerun the comparison when those inputs change.

### Output comparison

Both AMD64 builds matched Win32 on all 59 cases. Each host produced
67 files totaling 86,466,335 bytes. The names, sizes and SHA-256 hashes
matched, as did standard output and diagnostics.

| Project | Cases | Products |
| --- | ---: | --- |
| psdk.fasmg | 11 | 11 objects and 6 response files |
| vk.fasmg | 13 | 13 objects and 2 .vkuse files |
| vk.gui | 15 | 5 shader headers, 5 binary forms and 5 objects |
| vk.game | 5 | 2 shader headers, a form name include and 2 objects |
| fsprite | 15 | 8 PE executables, 3 WebAssembly modules, 3 IR files and 1 C source |

The fsprite cases cover the assembler targets for `fsprite`, `poses`
and `states` in `make.cmd`. HTML wrapping is outside the comparison.

### Timings

The table gives median wall seconds for three serial rounds per case on
the Ryzen 9 7945HX. The hosts rotated through first, second and third place.
Times include process startup, reading the inputs, assembly and output
writes. The runner hashes the products after stopping the timer. Each of
the 45 assemblies had to match the first Win32 run for its case.

| Input | Win32 | AMD64 main | Four exchanges | Time saved vs main |
| --- | ---: | ---: | ---: | ---: |
| `psdk.fasmg/modules/edit/edit_view.asm` | 2.795 | 4.772 | 2.965 | 37.9% |
| `vk.fasmg/tests/vk/everything.asm` | 0.446 | 1.023 | 0.608 | 40.6% |
| `vk.gui/examples/studio/studio.asm` | 3.267 | 5.680 | 3.323 | 41.5% |
| `vk.game/build/sample/editor.asm` | 2.719 | 5.246 | 2.888 | 45.0% |
| `fsprite/fsprite.gbas` (Vulkan) | 2.715 | 6.488 | 2.938 | 54.7% |

The five medians sum to 23.210 s on main and 12.722 s on the trial
branch, a 45.2% reduction. Win32 totaled 11.942 s. The trial was faster
than main in every case, with no overlap between the observed native
and trial time ranges within each case. Win32 still had the lowest
median on all five. The trial is worth carrying forward for the
single-threaded host. The measurements do not establish the same gains
on other processors or with a different data layout.

## Verification

Run from the repository root. The last command requires the external
odd_tests checkout.

```powershell
.\build.ps1
.\build.ps1 -Bootstrap .\fasmg.exe
py -3 tests\win64.py
py -3 tests\hang_suite.py 'C:\git\!bitRAKE\odd_tests\hang-suite'
```

Both tested AMD64 executables are 80,896 bytes. Their SHA-256 digests are

* `ba977f8` — `EAA6319A5045D9CCF693821B2285C739EED1EAC4F8F21C2D7C6187B53E8B141F`
* `0aa869a` — `FEAF8BA36C7CC1E503D50BBC40F83D0B070EA7AE3A23FA57F92FD54983B62E9F`

Both builds passed the following checks.

* All 15 groups in [win64.py](../../tests/win64.py) passed. They include
  53 examples, four host builds, 6,150 arithmetic cases, 14 wide
  integer conversions, the large-label
  boundary, Unicode paths and reads across 4 GiB in a sparse file.
  The instrumented build rejects low heap addresses, requires a rebased
  image above 4 GiB and follows the live addition handler through the
  operator table. It also tests the float converter with dirty scratch
  attributes.
* All 17 cases matched in [hang_suite.py](../../tests/hang_suite.py).
  Five completed successfully, five produced assembly errors and seven
  exceeded five seconds in both builds. The two petabyte controls had
  45-second budgets and succeeded. Their virtual address totals do not
  represent committed memory. A matching timeout only establishes that
  both runs exceeded the budget. The pass and recursion limits do not
  stop an infinite loop inside one pass.
