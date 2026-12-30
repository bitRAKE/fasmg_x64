# fasmg for Windows 11 x64

All three console assemblers run as native Windows AMD64 processes. The host
architecture does not restrict the instruction sets that macros can assemble.
All source, includes, bootstraps and binaries for these builds are in this checkout.

| Executable | Windows entry point | Engine |
| --- | --- | --- |
| **fasmg.exe** | [core/x86_64/windows](core/x86_64/windows/fasmg.asm) | 64-bit internal pointers, UTF-8 paths, ASLR, subsystem 10.0 |
| **fasmg-vt.exe** | [core/x86_64/windows](core/x86_64/windows/fasmg_vt.asm) | The same engine with color diagnostics on a terminal |
| **fasmg-win32x64.exe** | [core/x86_32/windows/x64](core/x86_32/windows/x64/fasmg.asm) | Original core with 32-bit pointers, ANSI paths, fixed base, subsystem 6.0 |

Use `fasmg.exe` for large assemblies and Unicode paths. Win32x64 is the
performance baseline for inputs both engines support. The original
32-bit `core/fasmg.exe` remains available as a bootstrap and fallback.

```powershell
.\fasmg.exe source.asm output.bin
.\fasmg-win32x64.exe source.asm comparison.bin
```

For a working x86 example, run the following from the repository root.

```powershell
$env:INCLUDE = "$PWD\core\examples\x86\include"
.\fasmg.exe core\examples\x86\win64.asm hello.exe
```

For Linux x86-64 the same 64-bit engine has a [host](core/x86_64/linux), see
[below](#linux).

See the [language manual](core/docs/manual.txt) for syntax and the
[license](core/license.txt) for the upstream copyright and license terms.

## Color diagnostics

`fasmg-vt.exe` shows errors with highlighted source, carets, folded macro
stacks and hints when standard error is a terminal. Redirected output stays
plain and identical to `fasmg.exe`. `-c0` disables and `-c1` forces color.
A non-empty `NO_COLOR` also disables it.

```powershell
.\fasmg-vt.exe tests\diagnostics\undefined-symbol.asm
py -3 tests\diagnostics.py --show
```

The second command shows every message in the [test corpus](tests/diagnostics).
See [the design](core/docs/diagnostics.md) for the interfaces, the rules for
other hosts and renderers, and measurements.

## Linux

The Linux host uses only system calls, so the executable needs no libraries. It
was tested under WSL 2. Each assembler builds it on either system, without
`INCLUDE` or other preparation. This example starts with the bundled 32-bit core:

```sh
chmod +x core/fasmg.x64
core/fasmg.x64 core/x86_64/linux/fasmg.asm fasmg
core/fasmg.x64 core/x86_64/linux/fasmg_vt.asm fasmg-vt
```

On Windows use `.\fasmg.exe core\x86_64\linux\fasmg.asm build\fasmg`. The file has
to be marked executable after copying it. The options are those of the
Windows host except for `-a` and `-l`, so `-m` maps large sources and `-c` controls
the colors of `fasmg-vt`. Paths may use `\`, and `INCLUDE` is divided at
semicolons, like in the 32-bit Linux host. Do not change a source while `-m`
has it mapped.

[tests/linux.py](tests/linux.py) compares it with `core/fasmg.x64`, including the
messages, and checks that it reproduces `fasmg.exe`. From Windows it
copies the working tree to a temporary folder in WSL and runs there:

```powershell
py -3 tests\linux.py
py -3 tests\linux.py --fuzz 40 --memory
```

## Build and verify

```powershell
.\build.ps1 -Bootstrap .\fasmg.exe
py -3 tests\win64.py
py -3 tests\diagnostics.py
py -3 tests\fuzz.py --memory
py -3 tests\defects.py --history --patched
```

The default target builds the three portable executables. Use `-Target Native`,
`-Target NativeVT` or `-Target Win32x64` to build just one. Running `.\build.ps1` without
`-Bootstrap` starts from the bundled Win32 executable. Either AMD64
executable also works as the bootstrap. The script checks the PE header
for each host and requires a byte-identical self-build before replacing
the requested executables. No SDK, external headers or network are needed.

### Fixed Zen 4 target

On Windows x64 with BMI2, AVX-512F/BW and OS-enabled opmask and ZMM state,
use `.\build.ps1 -Target Zen4`. It **executes** the new hosts to check
self-assembly. It leaves `build\fasmg_zen4.exe` and `build\fasmg_vt_zen4.exe`
beside the intermediate builds. `All` excludes these. There is no runtime
feature check or fallback in either image. See the
[measurements and source review](core/docs/audit_zen4.md).

### Regression checks

Python 3 tests run both AMD64 hosts against the Win32 reference on the
bundled examples, five host builds, arithmetic, deep macros, hash
collisions, file offsets and diagnostics. Additional native tests cover
Unicode paths, allocation limits and relocations.

The relocation test builds a separate executable with
`-i "VERIFY_HIGH_ADDRESSES = 1"`. It checks that Windows rebased the image
above 4 GiB, that heap allocations are above 4 GiB and that the live
operator table resolves to the relocated addition handler. The probe
must reproduce the ordinary executable byte for byte.

[tests/fuzz.py](tests/fuzz.py) compares randomly generated sources with
Win32x64. With `--memory` it tests a `VERIFY_MEMORY = 1` build, which moves
and spoils every reallocated block and stops on writes beyond a request.

[tests/defects](tests/defects/README.md) documents each known defect of the 32-bit
and the AMD64 core with a source that shows it, and has a patch for upstream.
[tests/limits.py](tests/limits.py) follows time and memory along one dimension,
such as names, areas or the length of numbers, until a core stops.
[tests/uefi.py](tests/uefi.py) runs the experimental [UEFI host](core/x86_64/uefi)
in QEMU.

## Memory options for the 64-bit core

The ten native workspaces and output table reserve about 44 GiB of
virtual address space in total. They commit 84 KiB initially and grow
in place. The symbol tree starts on the process heap by default.

Use `-m` to try a read-only mapping for each source file of 64 KiB or
more. The assembler releases the view after tokenization. Small files
and failed mapping requests use buffered reads. Keep buffered reads for
unreliable storage because an I/O failure while accessing a live view
can raise an unhandled Windows in-page exception. Binary `file` directives
retain their range cache.

For a controlled comparison, `-a64` allocates an initial 64 MiB symbol arena
using ordinary pages. `-l64` requests the same arena using Windows large pages.
Both options are exclusive, accept 1–4095 MiB and allow the symbol tree
to grow into heap blocks. These options affect only the symbol tree.

```powershell
.\fasmg.exe -m source.asm mapped.bin
.\fasmg.exe -a64 source.asm ordinary.bin
.\fasmg.exe -l64 source.asm large.bin
```

Large pages lock physical memory. Choose a multiple of the system large
page size. The process temporarily enables the existing **Lock pages in
memory** right for one allocation. It makes no account policy changes.
An unavailable allocation or right causes exit 3 with a diagnostic.
See [Windows large-page support](https://learn.microsoft.com/en-us/windows/win32/memory/large-page-support).
Set `FASMG_TEST_LARGE_PAGES=1` in the test environment to exercise `-l2`
on a machine supporting 2 MiB large pages.

The separate [buffer test](tests/large_buffers.py) compares 512 MiB of
initialized virtual areas. Its optional second run retains 4,224 MiB of
data and checks a small marker file after all areas have been populated.
It also opens a sparse 2 GiB mapped source containing an early EOF.
For the larger test use 64-bit Python and leave at least 10 GiB of RAM
and commit headroom available. The `--large-source` flag writes a temporary
source with 256 MiB of literal lines, then compares Win32x64, native and native
`-m` over six rounds.

```powershell
py -3 tests\large_buffers.py
py -3 tests\large_buffers.py --over-4g --large-source
```

## External projects

[tests/external.py](tests/external.py) compares a selection of real builds
from `psdk.fasmg`, `vk.fasmg`, `vk.gui`, `vk.game` and the gBASIC fsprite project.
It runs the assembler only. It writes objects and their sidecars to temporary
directories under `build` and compares names, lengths, SHA-256 digests,
standard output and diagnostics across both AMD64 hosts and Win32.
The benchmark compares Win32x64 with the native core. Override the
comparison host with `--reference core\fasmg.exe` to compare native AMD64 against Win32.

The default paths assume sibling project and fasm2 directories under
`C:\git` and `C:\_0\gBASIC\001\project\fsprite`. Override them with
`--git` and `--fsprite`. Use existing builds of the Vulkan projects. These
provide generated inputs such as `tests/vk/everything.inc`, shader binaries,
form files and `vk.game/build/sample/editor.asm`. A missing dependency
fails the case. Use `--match` to select part of the suite.

```powershell
py -3 tests\external.py --jobs 4 --report build\parity.json
py -3 tests\external.py --match states.ir
py -3 tests\external.py --benchmark --report build\timings.json
```

For a four-way comparison including the two optional arena modes,
use a machine with the large-page right and sufficient free memory.

```powershell
py -3 tests\external.py --benchmark --repeat 4 --arena-mib 64 --report build\pages.json
```

Use `--baseline` and `--candidate` to add other executable paths.
The benchmark selects one case per project and rotates the host order
across three serial rounds by default. Each round must reproduce the reference.
Use `--repeat` to change the round count. Parallel runs are for correctness
only. See the [audit](core/docs/audit64.md) for measurements and limitations.

## Optional hang suite

With a separate checkout of the odd_tests cases, run the following from
the repository root. Pass the path to your copy of the suite.

```powershell
py -3 tests\hang_suite.py 'C:\git\!bitRAKE\odd_tests\hang-suite'
```

The runner compares Win32x64 and native exit codes, diagnostics, display
text and output hashes. Use `--reference core\fasmg.exe` for Win32. It allows 45 seconds for each petabyte control and
5 seconds per process for the other cases. A matching timeout means both
processes exceeded the budget. The assembler keeps the original pass and
recursion limits. Unbounded loops within one pass still need an external
timeout.

## Architecture

The [second audit](core/docs/limits-and-hosts.md) covers limits compared with the
32-bit core, the Linux and UEFI hosts, and current performance work.
The [AMD64 port audit](core/docs/audit64.md) covers the source layout,
internal data formats, host interface and remaining work. The two Windows hosts use the same x86 headers and Win64 API macros.

- Win32x64 uses the Linux x64 self-host macros with the original engine.
  Its image loads at `0x400000`. VirtualQuery and VirtualAlloc locate
  arenas whose end pointers fit in a dword. The native stack, Windows
  handles, import addresses and file positions are 64-bit.

- The [AMD64 engine](core/x86_64) uses 64-bit addresses in workspaces,
  symbol trees, expression records, CALM instructions, token caches and
  dispatch tables. The Windows build assembles these sources directly.
  The [original core](core/x86_32) remains available for systems with
  tight memory limits.
- The native core assumes one thread owns the assembly state. It favors
  throughput on modern x64 CPUs with ample RAM. Symbol tables use aligned
  pointers and occupancy masks. The assembler copies source entries with
  SSE2 and uses 64-bit mantissa products. Startup checks CPU features and
  OS register support before selecting AVX2 or AVX-512F/BW for long
  quoted literals and wide-integer rounding. Baseline AMD64 remains
  supported. The native floating-point format retains 128 mantissa bits.
- The [Windows host](core/x86_64/windows) targets the PE32+ console
  subsystem 10.0. It requests high-entropy ASLR and NX, with a preferred
  image base of `0x140000000` and DIR64 base relocations. Internal routines
  use a private register convention. Calls into Windows use the Win64 ABI.
  It imports KERNEL32 and ADVAPI32, both included with Windows.
- Windows supplies UTF-16 command lines and environment variables. The
  engine uses UTF-8 for these strings and filenames. Write non-ASCII paths
  in source in UTF-8. The host uses CreateFile2, SetFilePointerEx,
  GetSystemTimePreciseAsFileTime and GetTickCount64. The embedded manifest
  declares long-path awareness.
- HeapAlloc and HeapReAlloc use the process heap without a low-address
  requirement. Individual buffers, source lengths and offsets within
  values still use 32-bit counts. A single buffer must fit below 4 GiB
  including its metadata. Growth headroom is capped at the buffer limit.
  File positions are 64-bit.

The Win32x64 source was imported unchanged from `2d99541`. Both hosts
build on upstream
[fasmg g.l8vn](https://github.com/tgrysztar/fasmg/commit/e888130a6a3d5b4c38fb965e6b94ebbc01dd703d).
