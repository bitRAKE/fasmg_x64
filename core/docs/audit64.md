# AMD64 core audit

Both Windows AMD64 builds are self-contained in this repository.
The native core shares the upstream g.l8vn baseline at `e888130`
with the Win32x64 projection imported in `699b214`. The native
source tree assumes single-threaded execution on a modern x64 machine with ample memory. The original
`core/x86_32` is the compact implementation.

The 64-bit core includes the workspace fix (`d3280c0`), the wide
integer fix (`ba977f8`), full-width growth checks, ordinary loads and
stores at every former memory exchange and a new symbol-tree layout.
See [the implementation](#throughput-changes) and [the comparison
with Win32x64](#win32x64-and-memory-layout). The current build also
uses [stable workspaces](#stable-workspaces-and-cache-lines), bounded
file views and CPU dispatch for two variable-length operations.

A [second audit](limits-and-hosts.md) covers the limits compared with the
32-bit core, Linux and UEFI hosts, later defects and newer timings.

## Source layout and synchronization

[The native tree](../x86_64) contains the AMD64 counterparts of the
same-named files in [the original tree](../x86_32). The reorganization in
`6f56756` left the executable byte-identical. Git reports the same tree object
for `e888130:core/source` and `d3280c0:core/source`. Since then, only
`windows/x64` has been added to the original tree. The trees were later
renamed from `core/source` and `core/source64` to `core/x86_32` and
`core/x86_64`, at the same depth, without a change to either executable.
Use the old names for paths in commits before the rename.

[Win32x64](../x86_32/windows/x64/fasmg.asm) is a PE32+ program. It
uses the original core and [use32on64 macros](../x86_32/linux/x64/selfhost.inc).
Its fixed base is `0x400000`, its subsystem version is 6.0 and it has
NX but no ASLR. [system.inc](../x86_32/windows/x64/system.inc) searches
for memory ranges whose one-past-end address fits in 32 bits. Handles,
stack addresses and file positions are 64-bit. The host keeps the ANSI
command-line and path conventions. Its three files and resulting binary
match the original `2d99541` import. The old checkout is unnecessary.

| Change under review | Where to compare |
| --- | --- |
| Language semantics, parsing, arithmetic, CALM | Compare matching `.inc` files in the two trees by routine label. Carry changes across explicitly. |
| Windows command line, PE layout, system services | Compare [windows](../x86_64/windows) with [Win32x64](../x86_32/windows/x64). The latter still uses 32-bit core pointers. |
| Version and diagnostics | [version.inc](../x86_64/version.inc) and [messages.inc](../x86_64/messages.inc) are independent copies, identical to upstream at this baseline. Update them with the corresponding language changes. |
| Allocation | The Windows projection implements the heap interface in [system.inc](../x86_64/windows/system.inc). There is no native dependency on `core/x86_32/malloc.inc`. |

The native host builds with the two include trees `core/examples/x86/include`
and `packages/x86/include` alongside `core/x86_64`. This was tested with
`core/x86_32` absent and `INCLUDE` empty. The entry point is
[windows/fasmg.asm](../x86_64/windows/fasmg.asm). Only Windows currently
projects this core. The Linux and macOS x64 directories in the original
tree use their own host arrangements.

For an upstream sync, use the previous upstream commit as the left side
of the diff. Review the old and new versions of a routine before translating
its operands. A textual register substitution can change a carry chain,
a signed comparison or a length field.

```powershell
git diff -M e888130 HEAD -- core/source core/x86_32
git diff --no-index -- core/x86_32/expressions.inc core/x86_64/expressions.inc
git diff -M 699b214 HEAD -- core/source/windows/x64 core/x86_32/windows/x64
```

The middle command normally returns 1 because the files differ.

## Correctness findings

### Fixed — address record moved while appending label metadata

[output.inc](../x86_64/output.inc) returns the start of the assembly
workspace in RSI and the address length in ECX from
`get_current_address_value`. In [directives.inc](../x86_64/directives.inc),
`define_data_label` reserves another 16 bytes for the data-unit size and
terminator. The old `reserve_workspace` adjusted RDI to the new end of used
data and left RSI untouched. Subtracting the old RSI from the new RDI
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
[floats.inc](../x86_64/floats.inc). A minimal reproducer is independent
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

### Fixed — reservations that could wrap before allocation

In `b856cfc`, [expressions.inc](../x86_64/expressions.inc)
`convert_number_back` computes `length * 4 + 8` with a 64-bit LEA. A
length of `0x3ffffffe` requires exactly 4 GiB. The former dword shift
wrapped that reserve to zero. [directives.inc](../x86_64/directives.inc)
`add_directive_block` now rounds the payload to four bytes in RCX, adds
the source snapshot and header, and accounts for the live stack prefix.
A zero-byte payload still contributes zero bytes.

The shared `growth_capacity` routine checks the full minimum before
adding 50% headroom. Only the headroom can be clipped. The Windows
heap rounds the result up to 16 bytes. Workspace, stack, value
expansion and initialized output growth use this calculation. A 3 GiB
minimum now produces `0xfffffff0` instead of wrapping to zero.
`test_capacity_limits` runs the actual routines in a probe. It checks
the growth calculation, the maximum plus one, a synthetic 4 GiB
directive payload and the numeric conversion above. Each oversized
request must produce exit 3 and the memory diagnostic. These tests do
not allocate a multi-gigabyte block.

### Stable workspaces and cache lines

The ten workspaces and the OutputArea array use `allocate_span`,
`extend_span` and `release_span` in [system.inc](../x86_64/windows/system.inc).
Each span reserves 4 GiB plus a page. Windows commits 4 KiB of usable
space initially, with another page where needed for the base offset.
For all eleven spans this is 44 GiB plus 44 KiB reserved and 84 KiB
committed. Physical pages are populated on demand. A workspace retains
the 50% growth policy, then rounds to a 64 KiB boundary. Output appends
commit the next 64 KiB directly. Both clip usable capacity to `0xfffffff0`.
Releasing a span recovers the page-aligned reservation base.

The existing capacity checks decide when to commit. Failure still takes
the normal exit 3 path. Windows handles demand-zero faults. There is no
process-wide access violation handler. This keeps erroneous pointers
distinguishable from legitimate growth and follows Microsoft's caution
against allocation inside a [vectored exception handler](https://learn.microsoft.com/en-us/windows/win32/api/winnt/nc-winnt-pvectored_exception_handler).
See also [reserving and committing pages](https://learn.microsoft.com/en-us/windows/win32/memory/reserving-and-committing-memory).

A growing workspace can now leave every interior pointer intact at the
134 direct call sites. CF still reports expansion. The capacity test
checks RDI, the base, a stored byte, fresh zeroes and an overflow after
growth. [output.inc](../x86_64/output.inc) uses the same storage for
16-byte OutputArea entries. It drops the grow-copy, two cursor repairs
and manual tail clear. Cached offsets and the running uninitialized
length now use qword arithmetic. A forward-reference test emits 9,000
areas and compares their contents after a second pass.

All span bases are 64-byte aligned. They advance by five cache lines
modulo one 4 KiB page. This spreads simultaneously hot prefixes across
different page offsets. Equal page offsets cost time in a three-round
spot check on the 7945HX. PSDK edit_view went from 2.141 to 2.023 s
and fsprite Vulkan from 2.588 to 2.106 s with the stagger. These are
observed prototype timings. No hardware counters were collected to
separate cache conflicts from other address-dependent effects.

| Access pattern | Layout decision on a 64-byte line |
| --- | --- |
| Hash chains in [map.inc](../x86_64/map.inc) | Both 4 KiB block paths align the first MapEntry to 32. Each 32-byte entry fits one line. The block link and alignment leave 127 usable nodes at either heap parity. |
| OutputArea indexing and traversal | Aligned base and 16-byte stride give four entries per line. Keep sequential access dense. |
| Symbol lookups | The initial foliage and leaf share an allocation. Additional leaves and definitions are separate. Aligning independent allocations also changes how many fit in a block. See the selective trials below. |
| Source snapshots, expression terms and CALM | Preserve the packed 48-, 20- and 12-byte strides. Bulk copies and linear walks consume adjacent data. Rounding every record up would also require changing embedded offsets and readers. |
| FloatData | A few 24-byte scratch records are repeatedly reused. Precision, operand aliasing and carry order dominate the arithmetic. No padding change. |

The non-straddling guarantee requires **both** a stride dividing 64
and a base aligned to that stride. It applies to MapEntry and OutputArea.
It does not extend to the mixed-size symbol pool.

### Source mapping and token capacity

`-m` tries CreateFileMappingW and MapViewOfFile on sources of at least
64 KiB. A setup failure falls back to ReadFile. The original file handle
remains open without write sharing during tokenization. Only the resulting
tokens survive in the source cache. Binary `file` reads keep their separate
range cache. The switch is optional because a [file view](https://learn.microsoft.com/en-us/windows/win32/memory/reading-and-writing-from-a-file-view)
can raise EXCEPTION_IN_PAGE_ERROR on subsequent I/O failure. The host
has no structured exception recovery for that condition.

R11 holds the exclusive end of input, rebuilt after a token reallocation.
The logical NUL needs no readable byte there. Name hashing, CR/LF pairs,
doubled quotes, broken literals and every vector load check that boundary.
`test_mapped_sources` uses exact 64 KiB files, a probe that rejects mapping
setup failure, embedded control bytes and a mapped self-build.

Initial token capacity includes the remaining input with a logical NUL,
22 bytes for token overhead and at most 8 MiB of speculative headroom.
The old 2× estimate rejected a 2 GiB source before inspecting it. Growth
now adds 50% to the required live prefix plus unread bytes and overhead.
A dense name stream can still exhaust the single-buffer limit. Profile
the reallocation cost for mixed dense and literal inputs before changing
the 8 MiB cap.

The Windows allocator accepts at most `0xfffffff0` bytes per request,
rounds up to 16 and returns the capacity in ECX. Smaller allocations can also fail. Individual value
lengths, source offsets and area lengths are still dwords. File positions
and aggregate output offsets are qwords. The [buffer test](#capacity-and-large-inputs)
measures simultaneously live data separately from sparse file offsets.

## AMD64 implementation notes

### Register and system interface

* The core uses a private register convention. RSI and RDI usually walk
  packed streams. RBP must point at `characters` before `assembly_init`.
  [reader.inc](../x86_64/reader.inc) zero-extends both the source byte
  and its table translation for the two FNV hashes. R8 through R11 and
  vector registers 0–5 and K1–K2 are volatile scratch. The host reserves R12 through R15.
* [selfhost.inc](../x86_64/windows/selfhost.inc) saves RSP in R15, aligns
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
  [tables.inc](../x86_64/tables.inc). The command line and environment
  cross into the core as UTF-8. Source text and display output are byte
  streams. [directives.inc](../x86_64/directives.inc) still splits INCLUDE
  on semicolons and accepts both slash directions. A future Unix projection
  should review these policies, path construction and file-open semantics.
* The PE requests OS and subsystem 10.0, a console, large-address awareness,
  high-entropy ASLR and NX. The preferred base is `0x140000000`.
  RIP-relative references coexist with absolute qword entries. The PE
  has 203 DIR64 fixups, ten in code and 193 in read-only data. The load
  configuration references a writable cookie. There is no exception
  directory or general stack-cookie checking in the private routines.
  Review unwind metadata before exposing this code through a DLL.
* Windows filename conversion uses UTF-8 with flags zero. Document a
  policy for malformed sequences before making it strict. Console writes
  use WriteFile in chunks of at most 51,200 bytes. Test interactive
  non-ASCII output separately from captured byte output. The manifest
  declares long-path awareness. The current Unicode test uses short paths.

### Records and packed streams

The sizes below were read with `sizeof` after including each Windows
entry point. The private `struct` macro adds no implicit alignment.
Changing a field can affect both the record stride and any manually
encoded copies of it.

| Record | Original bytes | AMD64 bytes | Important detail |
| --- | ---: | ---: | --- |
| Workspace | 8 | 16 | Two pointers |
| SourceContext / SourceEntry | 4 / 36 | 4 / 48 | A count followed by entries. Offsets within source text stay dwords. |
| RecognitionContext / LineExcerpt | 8 / 16 | 16 / 32 | Namespace and label pointers. Several iterator paths scale the excerpt index by 32. |
| SymbolTree_Foliage / SymbolTree_Leaf | 24 / 32 | 48 / 56 | An abstract name can use both name fields as full-width identifiers. |
| ValueDefinition | 32 | 48 | `value` can be a pointer, handler or inline value. Lengths, pass and reference count stay dwords. |
| ExpressionTerm | 12 | 20 | A dword of attributes and two qwords for metadata and value |
| CompiledMacroHeader / CompiledMacroArgument | 16 / 16 | 24 / 20 | Symbol leaves are pointers. Literal and default-value offsets stay dwords. |
| DirectiveBlock / Error | 24 / 24 | 32 / 40 | Associated variable-size source snapshots use the new SourceEntry stride. |
| Map / MapEntry | 16 / 16 | 24 / 32 | Pointer-sized buckets and links, dword hash mask and key length |
| OutputArea / AreaHeader | 12 / 12 | 16 / 12 | Cached position and definition pointer are qwords. The header retains three dwords. |
| FileData / FileCache | 12 / 16 | 16 / 20 | File length and cache offset are qwords. A cache chunk has a dword length. |
| FloatData | 24 | 24 | Dword flags and exponent, four 32-bit mantissa segments |

**Keep the producer and consumer together when editing the following formats.**

* `reader.inc` emits a name tag, dword length, bytes, two dword hashes
  and a qword cache slot. Preprocessed name and string references use
  one tag byte plus a qword. A context switch is one byte plus a
  RecognitionContext. Check `assembler.inc`, [console.inc](../x86_64/console.inc)
  and [calm.inc](../x86_64/calm.inc) when changing token sizes.
* The evaluation stack uses ExpressionTerm. The compiled expression stream
  uses a dword tag and one or two qword operands, with a lone zero tag at
  the end. Parser operator entries occupy 12 bytes. A saved parenthesis
  link is a four-byte relative position. Review `parse_expression`,
  `calculate_parsed_expression`, [conditions.inc](../x86_64/conditions.inc)
  and `convert_parsed_expression` together.
* Numeric values begin with a dword length and signed integer bytes.
  Additional polynomial terms carry a qword symbol reference followed by
  a length and coefficient. The reference list ends in a zero qword.
  A dword arithmetic limb and a qword reference can occur consecutively.
  Keep the carry and sign behavior in [floats.inc](../x86_64/floats.inc)
  and the integer routines when changing address arithmetic.
* A CALM execution unit has a dword source line and a qword handler.
  `emit_calm_jump` emits another qword for the target. Before resolution
  this can hold a symbol leaf. Afterwards `calm_jump` adds the relative
  target to the macro value base. The patch location in UnresolvedJump
  remains a dword. CALM bytecode contains live addresses and is private
  to one process.

## Throughput changes

### Single-threaded state

The core has one owner for its globals, stacks and heap records. The
executable uses no memory-form XCHG in the core. `6a9eed2` completed the
conversion of the original 104 sites, including stack operands and
indirect fields. Where a register already holds the new value, a load
and store suffice. Otherwise a volatile register holds the old value.
MOV preserves flags, which matters where the surrounding code consumes
carry or zero. Register-to-register exchanges remain valid. A future
parallel host would need isolated assembly state per worker.

### Native arithmetic and copying

* `c91eee3` replaces sixteen partial dword products and a global scratch
  accumulator with four full-width products. [floats.inc](../x86_64/floats.inc)
  rotates each pair of high-first dwords by 32 bits, combines the cross
  products with carry and restores the original ordering. Inputs may
  alias the destination. The original loop also ORs the low halves of
  three intermediate dword products into its sticky bit. Three IMULs
  preserve this behavior. Omitting them changed `trunc (3335.456e51)`.
  `test_mantissa_products` includes that case, both operand orders,
  low-bit rounding boundaries and decimal exponent scaling.
* `b856cfc` clears and copies each 48-byte SourceEntry with three
  unaligned 16-byte SSE2 stores. The four-byte SourceContext header
  precludes assuming 16-byte alignment. A size assertion protects the
  unrolled code. `create_source_entry` now uses `grow_stack` after
  exhausting the initial 4,000 bytes. `test_deep_source_context` checks
  350 nested macro calls, each with a conditional and a source snapshot.
* `3ede5ed` emits a direct JRCXZ for in-range destinations and keeps
  the flag-preserving trampoline for longer distances. The changes
  use the AMD64 baseline instruction set.

### CPU dispatch and long quoted strings

The [separate Zen 4 build](audit_zen4.md) fixes the ISA at assembly time.
The portable host selects a width once. CPUID leaf 1 must advertise AVX and
OSXSAVE before XGETBV. XCR0 bits 1 and 2 and leaf 7 AVX2 permit 32
bytes. XCR0 mask `0xe6` and AVX512F plus AVX512BW permit 64 bytes.
See the [Intel architecture manual](https://cdrdv2-public.intel.com/843827/253665-sdm-vol-1-dec-24.pdf#page=386).
The 16-byte fallback uses SSE2 for strings and ordinary integer loads
for the rounding reduction. AVX alone lacks the required 256-bit integer
operations. The wide loops issue VZEROUPPER before returning to legacy
code. Build with `-i "VECTOR_LIMIT=256"` to cap width. This never forces
unsupported instructions.

* [reader.inc](../x86_64/reader.inc) starts with 16 scalar literal
  bytes, then copies simple runs with 16-, 32- or 64-byte loads and
  stores. A quote or byte below space sends the chunk back to scalar
  handling. Tests cover both quotes, escapes, high bytes, control bytes,
  page ends and six ways to terminate a broken string.
* [floats.inc](../x86_64/floats.inc) keeps the four-dword mantissa
  and four rounding bytes. In `number_to_float`, the remaining integer
  bytes contribute one sticky bit. AVX-512 tests sixteen dwords with
  VPTESTMD and KORTESTW. AVX2 uses VPTEST. Qword and byte tails never
  read beyond the input. The first nonzero block suffices. The dispatch
  probe checks exact ties and a low set bit at every length from 1 to
  320 discarded bytes, directly in the internal result at each supported
  width. A 512-bit mantissa would change the rounding contract.
* Single-value add, normalize, multiply and divide have carry or remainder
  dependencies. Preserve the existing order. BMI2 MULX and ADX dual
  carry chains are candidates for a separately measured multiply kernel.
  For expression and CALM dispatch, profile indirect branches before
  widening operands. Symbol lookup follows dependent pointers. FNV
  multiplication depends on the prior byte. Neither presents an independent
  vector of records. Keep source snapshot copies at three SSE2 operations
  until a 32+16-byte alternative wins on nested macro workloads.

**Width comparison.** In an isolated Windows host probe, each process
called `number_to_float` 262,144 times on the same 4,116-byte unsigned
integer. It had a normalized high bit, a rounding dword of `0x80000000`
and a single set bit at the bottom of the remaining 4,096 bytes. The
probe required a final low mantissa dword of one. With six runs in all
orders, median process time was 48.1 ms for the baseline qword scan,
20.1 ms for AVX2 and 20.0 ms for AVX-512. This is a cache-hot full scan.
Ordinary short values bypass it.

A separate eight-round comparison on the 256 MiB literal source gave
0.296, 0.295 and 0.296 s with the 128-, 256- and 512-bit caps respectively,
versus 0.307 s for `6000ded`. Each capped executable also reproduced the
uncapped binary. Neither measurement establishes a meaningful AVX-512
advantage over AVX2 on this machine.

### Symbol lookup and traversal

`722a1a2` aligns qword globals and the pointer fields in the symbol
arena and maps. Arena elements start after an eight-byte block link.
The leaf's last-use pass fills the space before its first pointer.
The name hashes still use FNV-1a. Tokenization, concatenation and map
hashing use zero-extended bytes, and the abstract key path unrolls
the hash of both eight-byte identifiers.

In `3ede5ed` ordinary namespaces use three levels of 32 slots. Local
namespaces use one level of the same node type. The three dependent
lookups are unrolled. Each 264-byte node has a qword mask after its
pointers. Insertion sets one bit for each newly populated slot. Slots
are append-only. At the end of each pass `detect_mispredictions` uses
BSF and BTR on a private copy of the mask to visit only populated
slots in ascending order. The traversal stack saves the remaining
mask across each descent. The full hash in SymbolTree_Foliage rejects
unrelated keys sharing the 15-bit path. Matching hashes still require
a key comparison. `test_namespace_traversal` exercises nested forward
references and two distinct names with the same `0x4afdb298` hash.

**Layout experiment.** Before adding the full-hash check, one serial
run per layout on the five projects favored three levels of 32 slots
in every case. Peak process working sets in MiB were measured separately
from the final timing comparison with GetProcessMemoryInfo.

| Workload | 4 × 32 | 3 × 64 | 3 × 32 |
| --- | ---: | ---: | ---: |
| PSDK edit_view | 217.8 | 255.5 | 165.0 |
| vk.fasmg everything | 160.8 | 194.9 | 117.0 |
| vk.gui studio | 293.7 | 354.4 | 222.2 |
| vk.game editor | 235.0 | 284.1 | 176.2 |
| fsprite Vulkan | 168.3 | 178.1 | 150.2 |

There is a cost for dense namespaces. A source with 200,000 forward
references (`dd sym0` through `dd sym199999`) followed by corresponding
integer definitions favored three levels of 64 slots. The 32-slot tree
has more collisions. On a follow-up run caching the full hash in four
bytes of existing padding reduced two 32-slot runs from 0.373 and
0.391 s to 0.349 and 0.353 s. The old four-exchange build took 0.337 s.
Slots with a long list of names are now [split on demand](limits-and-hosts.md#changes-in-this-round),
so the fanout of large flat namespaces no longer needs a compromise.

## Earlier optimization experiments

In the original layout these qwords began at byte 60 of a 64-byte
cache line. The implicit locks of the four memory exchanges crossed
a line boundary. The RVAs below are historical.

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

The three MOVs preserve flags and use R11 as temporary storage.
The current implementation can use a shorter load and store pair
when the incoming value is already held in another register.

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

The early four-site trial ranged from 0.516 to 1.479 seconds.
The branch timing difference was inconclusive. The subsequent project
benchmarks below used the corrected builds.

### Other opportunities

* [map.inc](../x86_64/map.inc) `create_string_map` starts with four
  buckets and shifts by CL. The four callers request 10, 12, 10 and 7,
  giving 25,088 qword buckets (196 KiB) before any entries. Measure
  collision chains, startup and resident memory before changing the rule.
* Replace repeated literal strides with named sizes or assembly-time
  assertions. Start with the 12-byte operator entries, the 12-byte CALM
  prefix, 16-byte macro parameter slots and the tokenizer's 22-byte
  reserve. Keep the existing `sizeof.LineExcerpt` and
  `sizeof.MatchedParameter` assertions as examples.

## External projects

[tests/external.py](../../tests/external.py) uses Win32x64 as the
performance reference. Correctness runs also include Win32. Both modes
accept `--reference` to choose a comparison executable explicitly.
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

### Win32x64 and memory layout

Four serial rounds rotated the two AMD64 hosts and the native executable
from `6000ded` on Windows 11, Ryzen 9 7945HX. All 60 runs matched. Times
are median wall seconds including process startup and I/O. The normal
native build used the detected 512-bit path and buffered source reads.

| Workload | Win32x64 | Native `6000ded` | Native with staggered workspaces and dispatch |
| --- | ---: | ---: | ---: |
| PSDK edit_view | 1.873 | 2.070 | 2.041 |
| vk.fasmg everything | 0.370 | 0.411 | 0.408 |
| vk.gui studio | 2.094 | 2.264 | 2.229 |
| vk.game editor | 2.131 | 2.230 | 2.192 |
| fsprite Vulkan | 2.140 | 2.156 | 2.168 |
| Sum of unrounded medians | 8.608 | 9.131 | 9.038 |

The sum fell 1.0% versus the previous native build and remained 5.0%
above Win32x64. The fsprite median rose 0.6% versus `6000ded`. These
small differences need replication on other machines. The larger
workspace offset effect was isolated separately above.

**Selective symbol alignment.** A separate four-round trial changed one
allocation class at a time in `6000ded`. Each variant rounded the bump
pointer to a 64-byte boundary on allocation and charged the gap to
the same block. Across the five workloads the baseline totaled 9.072 s.
Aligning 48-byte ValueDefinition allocations took 9.158 s, aligning
104-byte foliage/first-leaf pairs took 9.127 s and aligning standalone
56-byte leaves took 9.162 s. The pair spans two lines, placing the
first 16 leaf bytes with the foliage. These results include the
allocation branch and space lost to padding. None justified changing
the default. A segregated pool with fixed 64-byte slots could avoid
that allocation branch and merits a separate test if these lookups
dominate a profile.

### Earlier symbol arena comparison

On Windows 11 with a Ryzen 9 7945HX, four serial rounds rotated Win32x64,
the default native host and two 64 MiB initial symbol arenas. The table
gives median wall seconds, including process startup, allocation, input,
assembly, output and teardown. Hashing ran outside the timer. All 80
runs reproduced the Win32x64 files, display output and diagnostics.

| Workload | Win32x64 | Native default | Native `-a64` | Native `-l64` |
| --- | ---: | ---: | ---: | ---: |
| PSDK edit_view | 2.125 | 2.382 | 2.206 | 2.187 |
| vk.fasmg everything | 0.431 | 0.471 | 0.414 | 0.386 |
| vk.gui studio | 2.364 | 2.671 | 2.425 | 2.765 |
| vk.game editor | 2.471 | 2.718 | 2.526 | 2.907 |
| fsprite Vulkan | 2.854 | 2.813 | 3.159 | 2.903 |
| Sum of unrounded medians | 10.244 | 11.054 | 10.729 | 11.148 |

The native default took 7.9% longer than Win32x64. The ordinary
64 MiB arena took 2.9% less time than the native default, while large
pages took 0.8% more. Large pages had the best native median on PSDK
and vk.fasmg. They trailed the heap on the two larger Vulkan applications.
Timings varied substantially. For example, studio took 2.308–2.827 s
with the default allocator and 2.186–2.989 s with large pages.

In a separate run before the literal-copy change (`852ef6b`), the
totals in the same order were 9.338, 9.681, 9.825 and 9.491 s.
The ordering of the three native modes changed. Keep the normal
heap as the default and test arenas on the user's workload. These
measurements do not isolate a universal advantage for large pages.
The earlier 7.4% figure used Win32 as the reference.

**Cache alignment experiment.** In a separate three-round comparison
against `3ede5ed`, the experimental build aligned each tree block's
first element to 64 bytes and padded Root, Node, Foliage, Leaf and
ValueDefinition to 64, 320, 64, 64 and 64 bytes. It kept the original
allocation pointer for release. The five medians totaled 9.434 s with
padding, 8.988 s with the existing eight-byte alignment and 8.510 s
on Win32x64. Padding cost 5.0% and slowed every workload. The production
layout keeps the eight-byte alignment. The selective trials above
test the smaller records separately.

**Arena ownership.** [The Windows projection](../x86_64/windows/system.inc)
allocates one zero-filled, nonmoving region for the symbol tree if
requested. Subsequent overflow uses the existing 64 KiB blocks. The
region is separate from the HeapFree list and is released by VirtualFree.
The setting does not change the allocator for output, source text or
stable workspaces. `-a` uses ordinary committed pages, and `-l`
requires a multiple of GetLargePageMinimum (2 MiB here). Both sizes
are in MiB.

The large-page path temporarily enables an existing SeLockMemoryPrivilege
on this process and restores its prior state after the single allocation.
Failure to acquire large pages yields exit 3 so benchmark reports cannot
silently include ordinary pages. Large pages consume nonpageable memory
which is excluded from the Windows working set. The allocation size
matters when interpreting memory figures. See Microsoft's
[large-page guidance](https://learn.microsoft.com/en-us/windows/win32/memory/large-page-support)
and [AdjustTokenPrivileges contract](https://learn.microsoft.com/en-us/windows/win32/api/securitybaseapi/nf-securitybaseapi-adjusttokenprivileges).

### Capacity and large inputs

[tests/large_buffers.py](../../tests/large_buffers.py) fills the last
byte after a gap in each 128 MiB virtual area. This materializes the
gap. It retains all areas, then reads the first, middle and last bytes
from each one. Output is three bytes per area. Both hosts succeeded
with 512 MiB. The optional 33-area case retained 4,224 MiB with the
native core. Win32x64 reached its allocation limit and exited with
the expected memory diagnostic. This demonstrates aggregate capacity.
A single buffer still has a dword length. The successful 33-area run
peaked at 4,230 MiB working set and 6,350 MiB commit, including unused
growth capacity. It returned the 99 expected marker bytes.

The `--over-4g` option also maps a sparse 2 GiB source with a logical
EOF after `db 42`. It produced one byte with 5 MiB peak working set
and 2,066 MiB peak commit. This exercises the initial size calculation
and address range. Only the prefix is parsed.

The optional `--large-source` run generates 65,536 literal lines of
4,096 bytes each and samples the first and last expanded byte of each
MiB. Six serial rounds use every host order. Times exclude source
generation and include reading, assembly and teardown.

| Host | Median seconds | Peak working set MiB | Peak commit MiB |
| --- | ---: | ---: | ---: |
| Win32x64 | 0.334 | 773 | 1,028 |
| Native buffered | 0.303 | 742 | 860 |
| Native `-m` | 0.319 | 742 | 861 |

Buffered native took about 9% less time than Win32x64 on this input.
The view avoids a heap copy, but the later output expansion still
determines the peak. Mapping remains optional. This sample has very
little symbol processing.

### Earlier measurements at `3ede5ed`

Four serial rounds per workload on the Ryzen 9 7945HX running Windows 11
rotated the hosts through all four positions. The columns show median
wall seconds. The starting build was `363c494`, the four-exchange build
was `e84a156` and the optimized executable was `3ede5ed`. Each assembly
included process startup and file I/O. Hashing ran outside the timer.
All 80 runs matched their case's Win32 output and diagnostics.

| Workload | Win32 | Starting AMD64 | Four exchanges | Optimized AMD64 | Time saved vs start |
| --- | ---: | ---: | ---: | ---: | ---: |
| PSDK edit_view | 1.851 | 4.001 | 2.358 | 2.025 | 49.4% |
| vk.fasmg everything | 0.367 | 0.823 | 0.469 | 0.401 | 51.3% |
| vk.gui studio | 2.028 | 4.870 | 2.521 | 2.230 | 54.2% |
| vk.game editor | 2.055 | 4.193 | 2.449 | 2.185 | 47.9% |
| fsprite Vulkan | 2.050 | 5.041 | 2.293 | 2.127 | 57.8% |
| Sum of unrounded medians | 8.352 | 18.927 | 10.090 | 8.968 | 52.6% |

The optimized host saved 11.1% against the four-site change alone.
It still took 7.4% longer than Win32 on this measure. The medians
combine five specific inputs with equal weight per build. System
load and clock speeds can vary considerably. Compare columns within
a run and repeat on other CPUs before generalizing.

### Earlier timings at `ba977f8` and `0aa869a`

The table gives median wall seconds for three serial rounds per case on
the Ryzen 9 7945HX. The hosts rotated through first, second and third place.
Times include process startup, reading the inputs, assembly and output
writes. The runner hashes the products after stopping the timer. Each of
the 45 assemblies had to match the first Win32 run for its case.

| Input | Win32 | AMD64 baseline | Four exchanges | Time saved vs baseline |
| --- | ---: | ---: | ---: | ---: |
| `psdk.fasmg/modules/edit/edit_view.asm` | 2.795 | 4.772 | 2.965 | 37.9% |
| `vk.fasmg/tests/vk/everything.asm` | 0.446 | 1.023 | 0.608 | 40.6% |
| `vk.gui/examples/studio/studio.asm` | 3.267 | 5.680 | 3.323 | 41.5% |
| `vk.game/build/sample/editor.asm` | 2.719 | 5.246 | 2.888 | 45.0% |
| `fsprite/fsprite.gbas` (Vulkan) | 2.715 | 6.488 | 2.938 | 54.7% |

Those earlier runs used the same two native binaries as the starting
and four-exchange columns above. The comparison within the earlier
run gave a 45.2% reduction in the sum of medians.

## Verification

Run from the repository root. The last command requires the external
odd_tests checkout.

```powershell
.\build.ps1
.\build.ps1 -Bootstrap .\fasmg.exe
py -3 tests\win64.py
py -3 tests\hang_suite.py 'C:\git\!bitRAKE\odd_tests\hang-suite'
```

The two AMD64 executables have distinct image requirements. `build.ps1`
checks each before accepting a self-build. A temporary copy of the
tracked files alone reproduced both executables from Win32. Each AMD64
host also rebuilt the other, with identical results.

| Image | Bytes | SHA-256 |
| --- | ---: | --- |
| `fasmg.exe` | 84,992 | `008E5073C1A7691CC66002A7EA62432A88392EFD5AF834E469B39313512F591B` |
| `fasmg-win32x64.exe` | 73,728 | `F7EA44E8CC3462E184E0397AE1602A87FC7FA08C899B19E192131B4D8A3733E4` |

* [win64.py](../../tests/win64.py) passed 31 native groups and 17
  Win32x64 groups. Both hosts assembled five host sources, the bundled
  examples, arithmetic and collision tests. The native run included
  `FASMG_TEST_LARGE_PAGES=1`, exercising the transition from a small
  initial arena to ordinary heap blocks with 32,000 definitions.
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
