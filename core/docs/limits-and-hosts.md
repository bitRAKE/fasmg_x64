# AMD64 core: limits, hosts and performance

This audit follows [the first one](audit64.md), which covers the port itself.
It asks three questions. What can the AMD64 core do that the 32-bit core
cannot, and where does it still stop? What does a Linux or a UEFI host need?
Where does the time go?

Everything marked *measured* was run on a Ryzen 9 7945HX with Windows 11.

## Summary

* Nine defects have documented [cases](../../tests/defects/README.md). Seven of
  them exist in the original 32-bit core. A tested patch for upstream is included.
* Sizes of single objects are still 32-bit. Only totals exceed 4 GiB.
  [Cases for 24 dimensions](#following-one-dimension) show how time and memory
  grow and where each core stops.
* The unmodified core runs on Linux and in the UEFI shell. Both hosts
  reproduce `fasmg.exe` byte for byte. The [Linux host](#linux) is complete, the
  UEFI host is experimental.
* Over five real projects the native build went from 4.3% behind
  Win32x64 to 1.0% behind. A namespace with a million names is four times
  as fast as before.

## Defects found

The sources in [tests/defects](../../tests/defects) document the syntax, the
expectation and the cause of each one. This is the overview. "Before" is the
native build `af740a4`, except for the last two lines.

| Source | Native before | 32-bit core |
| --- | --- | --- |
| `0 mod (1 shl 32)`, zero divided by any number beyond 32 bits | Access violation | Does not terminate |
| `(e*(6 shl 70) + (4 shl 70)) / (2 shl 70)` with an element `e` | Valid division rejected | Same |
| `rb 80000000h`, then a label or `$` | Address 4 GiB too low | Same |
| `dw 24 dup (not 0)` | "Not enough memory" | Same with 10 million units |
| A value that does not fit, then `load` from its place | Result depends on old memory contents | Same |
| `emit 1000000: $$` | Wrong value or access violation | Reads a released block. No wrong result is known. |
| `dd 135 dup ($% - $%%)` | "Not enough memory" | Wastes eight bytes per value |
| A label of data whose address value is itself about 4 KiB long, such as a sum of 453 relocatable terms (fixed in `d3280c0`) | Access violation | Same |
| `float` of an integer beyond 128 bits (fixed in `ba977f8`) | Access violation | Not affected |

The sources in `core/x86_32` are unchanged.
[x86_32.patch](../../tests/defects/x86_32.patch) corrects all of them there. Its
paths are those of the upstream repository, whose head is still our baseline
`e888130`. With the patch, the 32-bit hosts agree with the native build on all
cases. They also agreed on 1,800 of 1,877 random sources. The other 77 needed
more memory than a 32-bit process has, with and without the patch.

### How they were found

[tests/fuzz.py](../../tests/fuzz.py) generates sources from edge-case operands,
removes the statements with errors and compares the rest with Win32x64.

`VERIFY_MEMORY` is a build option for the native host:

```powershell
.\fasmg.exe -i "VERIFY_MEMORY = 1" core\x86_64\windows\fasmg.asm build\memory.exe
```

That build moves every reallocated block and spoils the old one, fills new
blocks with junk, and stops if data in a workspace extends beyond the space
that was requested. Run `tests\fuzz.py --memory` after any change to
allocation, output or the expression evaluator. At the time of writing 499
seeds agreed, 113 were inconclusive because of the reference, and none
differed. A reference with the patch leaves almost no seed inconclusive.

## Limits compared with the 32-bit core

| Quantity | 32-bit core | AMD64 core | Field that decides |
| --- | --- | --- | --- |
| Memory of the process | 2 GiB or 4 GiB, depending on image and system | Commit limit of the system | Pointers |
| Total output, all areas | Limited by memory | Beyond 4 GiB (measured 4,224 MiB of live areas) | `OutputArea.cached_offset`, qword |
| One output area | Limited by memory | 4 GiB - 16, initialized and reserved bytes together | `ValueDefinition.value_length`, `AreaHeader.uninitialized_length` |
| One number, string or symbolic value | Limited by memory | 4 GiB - 16 | `value_length` |
| Workspaces, each of ten | Limited by memory, can move | 4 GiB - 16, never moves | `MAX_BLOCK_SIZE` |
| Source file | Limited by memory | Below 4 GiB, and its tokens must fit a buffer of 4 GiB | Token offsets in `SourceEntry` |
| `file` of a larger file | Parts by offset, any position | Same. One piece below 4 GiB | `data_length` |
| Line number, passes, errors, `repeat` count, stack depth | 32 bits | Same | Dword counters |
| Source path | 260 characters | Long paths work when Windows enables them (measured 400) | `wide_path` |

Points that are easy to miss:

* **The message for a size limit is "not enough memory".** Including a
  whole 5 GiB file exits with code 3 at once, although memory is free.
  A separate message would help. The check is in `round_allocation` and
  `growth_capacity`.
* **Memory use is higher.** Pointers double. A million symbols take 340 MiB
  against 205 MiB, about 1.7 times as much (*measured*).
* **Address space is reserved up front.** Eleven spans of 4 GiB, 44 GiB in
  total. Windows does not charge for that. See the Linux section.
* **The native stack is not a limit.** Nesting lives in workspaces. The
  self-build and sources with 64,000 nested parentheses, 20,000 nested `if`
  blocks or 3,000 nested macros all pass with a 64 KiB stack (*measured*).
* **Deep recursion needs memory for open blocks.** Every `if`, `repeat` or other
  block that is open keeps a copy of the complete source stack. A macro that
  calls itself 4,096 times from within two blocks takes 1.8 GiB, and 3.9 GiB in
  Win32x64. A CALM instruction that calls itself as often, without an open
  block, takes 3 MiB.
* A file name must be valid UTF-8, as in both 32-bit hosts. A byte order mark at
  the start of a source is an illegal instruction in all of them.

### Following one dimension

Each source in [tests/limits](../../tests/limits) grows along one dimension, after the
model of the `vareas` sources in odd_tests. The size is a power of two, given
as `N`, so that one case can be examined with any fasmg:

```powershell
.\fasmg.exe -i "N := 18" tests\limits\names.asm build\out.bin
```

[limits.py](../../tests/limits.py) doubles the size until a host refuses the source
or the next step would exceed a given time or amount of memory. It shows time,
peak memory and the growth per step for each host:

```powershell
py -3 tests\limits.py names areas
py -3 tests\limits.py area-size --seconds 6 --memory 14000 --host core\fasmg.exe --host fasmg.exe
```

The second command shows that one area ends at 2 GiB in the 32-bit hosts and at
4 GiB in the native one. Most dimensions are linear. These are not:

| Case | Growth per doubling | Reason |
| --- | --- | --- |
| `number-multiply`, `number-divide` | x3 to x4 | Schoolbook algorithms with 32-bit digits |
| `polynomial-terms` | x3 to x4.5 | The list of terms is copied for each addition |
| `namespace-depth` | x4 | The parents are visited for each level |
| `macro-depth` | x4, also in memory | Copies of the source stack, see above |
| `passes` | x4 | One more link and one more pass |
| `names`, `names-local`, `names-forward` | up to x2.4 from 100,000 on | Cache and TLB misses |

With 130,000 to a million names, the cases `names`, `names-local` and
`names-forward` take 17% to 35% longer than in Win32x64 and 1.5 to 1.7 times
the memory. Denser symbol records are the best candidate for improvement.

### Raising the 4 GiB limits

I recommend against widening the fields in general. `ValueDefinition`,
tokens, numbers and compiled CALM code all share the dword length format, and
wider records cost speed in every assembly. An area is the one object where
more than 4 GiB is plausible. The programmer can already divide
such output into several `section` or `org` areas. If this becomes a real
need, widen only `value_length`, `block_length` and `uninitialized_length`
for `VALTYPE_AREA`, and review each use in `output.inc` and the `load` and
`store` paths, which compute in 32 bits and rely on the carry.

## What a host provides

This list was derived by assembling the core without a host.

| Group | Symbols |
| --- | --- |
| Memory | `malloc`, `malloc_fixed`, `malloc_growable`, `realloc`, `mfree`, `MAX_BLOCK_SIZE` |
| Stable ranges | `allocate_span`, `extend_span`, `release_span` |
| Symbol arena | `initialize_tree_arena`, `release_tree_arena`. Both may be a plain `retn`. |
| Files | `open`, `create`, `read`, `write`, `close`, `lseek` |
| Mapped sources | `map_source`, `unmap_source`, variable `map_sources`. Leave the variable zero to opt out. |
| Text | `display_string`, `display_error_string`, `LINE_FEED` |
| Environment | `get_environment_variable`, `get_timestamp`, macro `emit_include_name` |
| Control | `out_of_memory`, variable `vector_bytes` (16, 32 or 64) |
| Assembler macros | `struct`, `align`, `jrcxz` for long distances |

The contract, in addition to the notes in [audit64.md](audit64.md#register-and-system-interface):

* RBP holds the address of `characters` before `assembly_init`.
* A host function preserves RBX, RSI and RDI unless it returns a value there.
  R12 to R15 belong to the host. The core never keeps anything in them.
  RAX, RCX, RDX, R8 to R11 and XMM0 to XMM5 are volatile.
* `realloc` may move. `extend_span` may not. 134 call sites rely on that.
* `allocate_span` and `extend_span` return memory filled with zeros. The output
  table depends on it. The 32-bit core clears that table itself. The first
  run on firmware, which fills free pages with `AFh`, revealed this.
* The string from `emit_include_name` may start at an odd address. A host whose
  system requires aligned UTF-16 has to copy it.
* The core uses no red zone, no aligned memory operands for data, no thread
  or segment state, and no system call. The last exception, an `ExitProcess` in
  the `VERIFY_MAPPING` probe of `reader.inc`, is now a breakpoint.
* RSP has either parity on entry. A host that calls aligned ABIs must align it.

## Linux

The [Linux host](../x86_64/linux) uses raw system calls only. No file of the core
was changed for it. Everything below was *measured* under WSL 2 with
[tests/linux.py](../../tests/linux.py).

* It reproduces `fasmg.exe`, and the plain and color variants of its own
  image. Exit codes, output, file modes and messages equal those
  of the 32-bit `core/fasmg.x64` on all examples, packages and the diagnostic corpus.
* Five areas with 5 GiB in total, offsets at 5 GiB in a file, and a single output of
  2.5 GiB work.
* Random sources: 329 agreed, 66 were inconclusive, and none differed. Half of
  the run used the build that moves and spoils every reallocated block.

| Median of seven rounds in milliseconds | `core/fasmg.x64` | Native |
| --- | ---: | ---: |
| Linux host | 426 | 422 |
| Windows host | 590 | 576 |
| Loop with 1,000,000 assignments | 316 | 318 |
| 100,000 names | 61 | 79 |

The gap for names is the one described for Windows. The Linux host needs about 3 MB
more than the 32-bit one for the builds of both hosts, and 13 MB more for the names.

Decisions, and what they mean for other Unix hosts:

1. **Address space.** The spans are parts of one reservation without access,
   which is not charged, and `mprotect` commits them. Build machines and
   containers limit the address space with `ulimit -v`. Therefore the size
   of a span is 4 GiB or the largest smaller power of two for which all of them take
   at most half of what is permitted. Each workspace is then limited to that
   size. The self-build passes from 256 MiB up. A fixed size of
   4 GiB fails with a limit of 32 GiB.
2. **Transfers.** One call moves less than 2 GiB and may return early or
   with `EINTR`. `read` and `write` repeat it until the request is complete. The
   32-bit host compares the count once and fails there.
3. **Blocks.** Small ones come from pools with a list for each size. Blocks
   above 64 KiB are mappings, so `mremap` enlarges them without copying.
4. **Names.** `INCLUDE` is divided at semicolons, and `\` in a path
   becomes `/`, as in the 32-bit host. Sources stay portable that way. Names of
   files and variables depend on the case of letters.
5. **Directories.** Linux opens a directory like a file and fails on reading
   it. `open` refuses it, so the message is that the file was not found, as on Windows.
6. **File modes.** New files get 666 or, after `format executable`, 777 less the
   bits in `umask`. The 32-bit host uses 644 and 755, which is the same for the
   usual `umask`.
7. **Fixed base.** The image loads at 400000h, since the bundled `elfexe.inc`
   writes no relocations. A position-independent one needs
   `R_X86_64_RELATIVE` entries for the absolute pointers in `tables.inc`, like the
   base relocations of the PE.

## UEFI shell

[core/x86_64/uefi](../x86_64/uefi) is an experimental host of about 1,100 lines
for the UEFI shell 2. [tests/uefi.py](../../tests/uefi.py) builds it, boots
QEMU with its bundled firmware and compares the files that the guest writes with
those of `fasmg.exe` (*measured*):

```powershell
py -3 tests\uefi.py
py -3 tests\uefi.py --memory 256 --accel tcg
```

* It assembles the Windows host into a file identical to `fasmg.exe`, and
  itself into an identical image. Two further examples, messages, relative
  paths, options, the clock and exhausted memory are covered as well.
* All tests pass with 256 MiB, 1 GiB, 2 GiB and 4 GiB of memory, with
  hardware virtualization and with emulation.
* After 16 runs no page is left allocated, including the runs that fail.
* The self-build takes about 1,500 to 2,000 million ticks of the time-stamp
  counter in the virtual machine, roughly 0.6 to 0.8 s at 2.5 GHz.

How it deals with the differences from other systems:

1. **Stable ranges.** There is no reserve and commit. The eleven spans are
   equal parts of one allocation. The host takes the largest size up to
   256 MiB each that leaves as much memory free again. `extend_span` always fails. Ring 0
   would permit page tables with the full range, at the price of keeping every
   firmware mapping. Nothing so far needs it.
2. **Memory after the end.** Every region is in a list, and one exit routine
   frees it from any depth of the stack.
3. **Files, arguments and environment** come from the shell protocols. `CreateFile`
   keeps the contents of an existing file, so the host deletes it first.
4. **Text.** The shell console ignores the given length and prints up to a zero
   character. Text is converted to UTF-16 with CR LF. Characters beyond
   the basic plane are shown as a question mark.
5. **Stack.** 64 KiB are enough for the self-build and deep nesting
   on Windows. The firmware provides 128 KiB.
6. **Break.** Ctrl+C in the shell is checked after each pass. A pass that does
   not end cannot be stopped.

Not covered: real hardware, firmware with Secure Boot, shells older than 2.0,
vectors beyond 16 bytes, and the color renderer.

QEMU can present a folder as a writable disk. That damaged one output file, so
the test uses a disk image.

### Preparation in the shared code

`windows/fasmg.asm` mixes argument parsing, the summary and the pass loop with
Win32 calls. The Linux and UEFI hosts repeat them. Before adding another, move
these parts into a shared file which uses `display_string`, a millisecond
clock and an exit routine supplied by the host. Move the memory probe
into that layer too.

## Performance

### Changes in this round

| Workload, median of four rounds in seconds | Win32x64 | Before | Now |
| --- | ---: | ---: | ---: |
| PSDK edit_view | 1.761 | 1.843 | 1.788 |
| vk.fasmg everything | 0.329 | 0.357 | 0.347 |
| vk.gui studio | 1.949 | 2.078 | 1.961 |
| vk.game editor | 1.979 | 2.043 | 2.003 |
| fsprite Vulkan | 2.056 | 2.100 | 2.056 |
| Sum | 8.074 | 8.421 | 8.155 |

* **Crowded slots split.** A namespace uses 15 bits of the name hash. With a
  million names every slot held a list of about 30. A list that reaches eight
  entries now becomes another node for the next five bits.
  Defining and reading a million names went from 3.95 to 0.96 s, against
  0.75 s for Win32x64. Namespaces below about 100,000 names are unaffected.
* **Prefetch in the walk after each pass.** `detect_mispredictions` follows
  one pointer after the other. The occupancy mask names the next entry, so
  both of its lines are requested early. This took 2.5% off the sum,
  and 5.7% off studio. Requesting a whole node at once was no better.
* **Short copies.** `copy_bytes` replaces `rep movsb` in three places where
  values have a few bytes. This took 3.3% off fsprite and 1% off the sum.

### Where the time goes

Sampled instruction pointers, about 26,000 over the five workloads.

| Share | Routine |
| ---: | --- |
| 9.9% | `scan_namespace` |
| 9.6% | `detect_mispredictions` |
| 6.7% | `calculate_parsed_expression` |
| 5.6% | `assembly_line` |
| 4.7% | `preprocess_symbol` |
| 4.5% | `identify_symbol` |
| 4.4% | `get_available_value` |
| 3.7% | `assign_value` |
| 3.3% | `recognize_symbol` |
| 3.0% | System |
| 44.6% | Everything else, no routine above 3% |

The profile was taken before the prefetch and the copy change. It is flat. No
single routine is left that would give a large gain.

### Open questions, in the order I would try them

[tests/limits](../../tests/limits) has a case for each of the dimensions involved.

1. **Visit only symbols with predictions after a pass.** Most entries in the
   walk have nothing to check. Leaves could be put on a list when a prediction
   flag is set. `SYM_CONSTANT` has to be cleared for all the others, for
   example by comparing the pass number instead. Upper bound: about 9% on
   symbol-heavy projects.
2. **Denser symbol records.** The foliage and its first leaf take 104
   bytes over two lines, with seven pointers. The arena grows in 64 KiB
   blocks, so 32-bit indices are possible. This would help lookup, the walk
   and memory use together. It is a large change.
3. **64-bit limbs in `multiply_term_values`.** It still multiplies dwords and
   takes the same time as the 32-bit core: 0.73 s for the square of a
   524,288-bit number. Four times fewer steps are possible. Measure
   ordinary sources first, since their numbers have one or two limbs.
4. **Constant `dup`.** `db 100000000 dup 0` evaluates the expression for each
   unit, 10 ns apiece. A single literal could be evaluated once and
   the block filled.
5. **Shared source stacks.** Open blocks could refer to a common copy of the
   stack below them. Memory for deep recursion would become linear.
6. **Other processors.** All numbers come from one machine. The prefetch
   distance, the split threshold and the `rep` cut-off need a second opinion,
   above all from an Intel core.

Method: compare builds in rotation, use the median of at least three
rounds, and treat differences below 1% as noise. Every timed run has to
produce the same output as the reference.

## Next steps

1. Send [the 32-bit defects and the patch](../../tests/defects/README.md) upstream.
2. Split the shared driver out of `windows/fasmg.asm`. The Linux and UEFI
   hosts repeat the pass loop, the summary and the options.
3. Give size limits their own message.
