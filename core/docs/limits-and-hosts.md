# AMD64 core: limits, hosts and performance

This audit follows [the first one](audit64.md), which covers the port itself.
It asks three questions. What can the AMD64 core do that the 32-bit core
cannot, and where does it still stop? What would a Linux or a UEFI host need?
Where does the time go?

Everything marked *measured* was run on a Ryzen 9 7945HX with Windows 11.
*Not run* marks conclusions from reading the source or a specification.

## Summary

* Six defects were found and fixed. Three made the native build crash or
  reject valid sources which the 32-bit build accepts.
* Sizes of single objects are still 32-bit. Only totals exceed 4 GiB.
* The unmodified core ran on Linux under a scratch host and reproduced
  `fasmg.exe` byte for byte. A UEFI host is feasible but has not been run. It
  needs its own answer for stable address ranges.
* Over five real projects the native build went from 4.3% behind
  Win32x64 to 1.0% behind. A namespace with a million names is four times
  as fast as before.

## Defects found

The reference for comparison was always the 32-bit core. Its source in
`core/x86_32` is unchanged, so the last column tells what remains there.

| Source | Native result before | Cause | 32-bit core |
| --- | --- | --- | --- |
| `dqq $$` or `db 8 dup 1` then `db $$` | Access violation, or a false "value out of allowed range" | `$$` evaluates to a pointer into the block of the current area. The block moves when output grows. | Same stale read. Its allocator happened to leave the bytes in place. |
| `dw 24 dup (not 0)` | "Not enough memory" | The one-byte result advanced the value cursor by 259 bytes. | Same cursor error, but a cursor past the end makes its workspace grow instead of failing. The native check now does that too. |
| `db 400 dup ($% and 255)` | "Not enough memory" | `$%`, `$%%`, `%t` and `__line__` advanced the cursor eight bytes too far. | Same cursor error, hidden in the same way |
| `dd 0 mod (1 shl 32)`, or any zero divided by more than 32 bits | Access violation, or no end | The search for the highest non-zero byte had no lower bound. | Does not terminate |
| `(e*(1 shl 40))/(1 shl 40)` with an element `e` | No end | As above for the zero constant term. The exactness test also looked at the type of the remainder instead of its value. | Does not terminate |
| `rb 80000000h`, then a label or `$` | Negative address | The offset was stored as four signed bytes. | Same |

A seventh problem affected only messages. A value that did not fit its
unit left the bytes unwritten. If another line loaded them, the old
contents of the heap decided how many passes were made and which error was
displayed. One source gave two different reports over 40 runs. Such units
are now cleared.

The division bug can be fixed in `core/x86_32/expressions.inc` in the same
way. Below `find_dividend_length` it needs a test of `ebx` that leaves for
`dividend_to_remainder` with `zero_value` as the dividend.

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
differed. New tests in `tests/win64.py` cover each defect.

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
* A file name must be valid UTF-8, as in both 32-bit hosts. A byte order mark at
  the start of a source is an illegal instruction in all of them.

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
* The core uses no red zone, no aligned memory operands for data, no thread
  or segment state, and no system call. The last exception, an `ExitProcess` in
  the `VERIFY_MAPPING` probe of `reader.inc`, is now a breakpoint.
* RSP has either parity on entry. A host that calls aligned ABIs must align it.

## Linux

I wrote a scratch host of 530 lines with raw system calls and ran it under WSL 2
(*measured*, not part of the repository). No file of the core was changed.

* It assembled `core/x86_64/windows/fasmg.asm` into a file identical to
  `fasmg.exe`, then rebuilt its own ELF image identically.
* The self-build took 0.54 s, about the same as on Windows.
* Four areas with 8.5 GiB in total and a 3 GiB output file both worked.

What a real host has to decide:

1. **Address space.** `mmap` with `PROT_NONE` and `MAP_NORESERVE`, then
   `mprotect` to commit, avoids a charge. It fails with exit 3 under
   `ulimit -v` at 32 GiB, and works at 64 GiB. Build machines and
   containers use such limits. The size of a span should become a constant of
   the host, with a smaller second attempt. The core does not assume 4 GiB;
   `extend_span` is free to fail earlier.
2. **Large transfers.** One `read` or `write` moves less than 2 GiB and may
   return early or with `EINTR`. The call has to loop. The Windows host expects
   one complete transfer. The x64 host of the 32-bit core
   compares the count once, so it would fail on a file above 2 GiB.
3. **Growth of large blocks.** `mremap` moves pages instead of bytes. Use it
   for blocks above about 64 KiB.
4. **Names.** File names are case-sensitive and `INCLUDE` is split at
   semicolons in `directives.inc`. The 32-bit Linux host keeps the
   semicolon and changes `\` to `/` in paths. I suggest the same, for
   compatibility with existing sources.
5. **Output of `display`.** `LINE_FEED` is a single byte 10. Error text then
   differs from Windows in line ends only.
6. **Terminal.** The renderer of [diagnostics.md](diagnostics.md) needs
   `isatty`, `TIOCGWINSZ`, and no UTF-16 conversion.
7. **Fixed base.** The bundled `elfexe.inc` creates a fixed image. A
   position-independent one needs `R_X86_64_RELATIVE` entries for the absolute
   pointers in `tables.inc`, like the base relocations of the PE.

## UEFI shell

*Not run.* No firmware emulator was available. These are conclusions from the
host contract and the UEFI specification.

Favourable:

* Calls use the Microsoft x64 convention, so the `winapi` alignment
  macro can serve with an indirect call through the system table.
* The image format is PE32+ with relocations, which the host already emits.
  The subsystem changes to 10 and the imports disappear.
* The specification guarantees 128 KiB of stack. The core passed with 64 KiB.
* Shell arguments, variable names and paths are UTF-16 and paths use `\`,
  like the Windows host. `emit_include_name` can stay the same.
* SSE2 is enabled by definition. `select_vector_width` falls back to 16 bytes
  when firmware does not set OSXSAVE, so it can be called unchanged.

Needs design:

1. **Stable ranges are the main problem.** There is no reserve and commit.
   Memory from `AllocatePages` is real and physical. I see two options.
   * *Fixed spans.* Allocate, for example, 64 MiB for each of the eleven
     spans and fail in `extend_span` beyond that. It is simple, needs about
     700 MiB, and covers ordinary projects. Start with this one.
   * *Own page tables.* The program runs in ring 0. It can map a free part of
     the address space and back it page by page in `extend_span`. That gives
     the full range, but it has to keep every firmware mapping and
     restore CR3 before calling boot services or returning.
2. **Nothing is reclaimed at exit.** The fatal paths of the Windows host leave
   the heap to the system. Pool memory under UEFI is lost until the next
   boot. Obtain memory in large chunks, keep a list, and free the list on
   every way out, including `out_of_memory`.
3. **No `realloc`.** `AllocatePool` has no such function and does not report
   a size. Keep a header with the capacity, as the Linux prototype does.
4. **Text output** takes UTF-16 strings with CR LF. `display` data and
   messages are UTF-8 bytes, so convert them. Use the shell's
   standard output handle, so that redirection works.
5. **Files** come through `EFI_SHELL_PROTOCOL`. Positions are 64-bit. Shell 1.0
   lacks this protocol and can be ignored.
6. **Watchdog and break.** Firmware resets a boot application after
   five minutes unless the timer is disabled. Poll the shell's break event
   once per pass, or a long assembly cannot be stopped.
7. **Time.** `GetTime` has a resolution of one second. That is enough for `%t`.
   Show the elapsed time from the time-stamp counter or leave it out.

### Preparation in the shared code

`windows/fasmg.asm` mixes argument parsing, the summary and the pass loop with
Win32 calls. A third host would copy about 350 lines. Before adding one, move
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
5. **Other processors.** All numbers come from one machine. The prefetch
   distance, the split threshold and the `rep` cut-off need a second opinion,
   above all from an Intel core.

Method: compare builds in rotation, use the median of at least three
rounds, and treat differences below 1% as noise. Every timed run has to
produce the same output as the reference.

## Next steps

1. Split the shared driver out of `windows/fasmg.asm`.
2. Turn the Linux prototype into `core/x86_64/linux`, with a span size the
   host can lower.
3. Give size limits their own message.
4. Build the UEFI host with fixed spans once a firmware emulator is at hand.
