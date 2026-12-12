# fasmg for Windows 11 x64

The repository-root **fasmg.exe** is a standalone AMD64 console assembler.
It imports only KERNEL32.DLL. The host architecture does not restrict the
target instruction sets that fasmg macros can assemble.

```powershell
.\fasmg.exe source.asm output.bin
```

For a working x86 example, run the following from the repository root.

```powershell
$env:INCLUDE = "$PWD\core\examples\x86\include"
.\fasmg.exe core\examples\x86\win64.asm hello.exe
```

See the [language manual](core/docs/manual.txt) for syntax and the
[license](core/license.txt) for the upstream copyright and license terms.

## Build and verify

```powershell
.\build.ps1 -Bootstrap .\fasmg.exe
py -3 tests\win64.py
```

This builds entirely with AMD64 executables. Running `.\build.ps1` without
arguments starts from the included upstream Win32 bootstrap at
`core\fasmg.exe`. No SDK, external headers or network connection are needed.
The build checks the PE headers and runs the new assembler on its own
source. It only replaces the root executable when both stages have the
same SHA-256 digest.

The tests use Python 3 and the Win32 reference. They compare output for
the bundled core and package examples, four host builds and 6,150 arithmetic
cases. Additional checks cover rounding, symbol hash collisions, deep
source stacks and capacity limits. They exercise Unicode paths,
command-line switches, diagnostics, pass limits, output growth and reads
across the 4 GiB file boundary
(on volumes with sparse file support).

The relocation test builds a separate executable with
`-i "VERIFY_HIGH_ADDRESSES = 1"`. It checks that Windows rebased the image
above 4 GiB, that heap allocations are above 4 GiB and that the live
operator table resolves to the relocated addition handler. The probe
must reproduce the ordinary executable byte for byte.

## External projects

[tests/external.py](tests/external.py) compares a selection of real builds
from `psdk.fasmg`, `vk.fasmg`, `vk.gui`, `vk.game` and the gBASIC fsprite project.
It runs the assembler only. It writes objects and their sidecars to temporary
directories under `build` and compares names, lengths, SHA-256 digests,
standard output and diagnostics with `core/fasmg.exe`.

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

Use `--baseline` and `--candidate` for additional native executables.
To repeat the [optimization measurements](core/docs/audit64.md#current-measurements)
on `main`, extract the earlier tracked executables and rotate all four
hosts through each position. This works with the local Git history.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
py -3 -c "from pathlib import Path; import subprocess; Path('build/pre-optimization.exe').write_bytes(subprocess.check_output(['git','show','363c494:fasmg.exe']))"
py -3 -c "from pathlib import Path; import subprocess; Path('build/four-exchanges.exe').write_bytes(subprocess.check_output(['git','show','e84a156:fasmg.exe']))"
py -3 tests\external.py --benchmark --repeat 4 --baseline build\pre-optimization.exe --candidate build\four-exchanges.exe --report build\optimized-timings.json
```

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

The runner compares the reference and x64 exit codes, diagnostics, display
text and output hashes. It allows 45 seconds for each petabyte control and
5 seconds per process for the other cases. A matching timeout means both
processes exceeded the budget. The assembler keeps the original pass and
recursion limits. Unbounded loops within one pass still need an external
timeout.

## Architecture

The [AMD64 port audit](core/docs/audit64.md) covers the source layout,
internal data formats, host interface and remaining work. The Windows
entry point is [fasmg.asm](core/source64/windows/fasmg.asm).

- The [AMD64 engine](core/source64) uses 64-bit addresses in workspaces,
  symbol trees, expression records, CALM instructions, token caches and
  dispatch tables. The Windows build assembles these sources directly.
  The [original core](core/source) remains available for systems with
  tight memory limits.
- The native core assumes one thread owns the assembly state. It favors
  throughput on modern x64 CPUs with ample RAM. Symbol tables use aligned
  pointers and occupancy masks. The assembler copies source entries with
  SSE2, uses 64-bit mantissa products and grows working buffers geometrically.
  The changes require no optional CPU extensions beyond baseline AMD64.
- The [Windows host](core/source64/windows) targets the PE32+ console
  subsystem 10.0. It requests high-entropy ASLR and NX, with a preferred
  image base of `0x140000000` and DIR64 base relocations. Internal routines
  use a private register convention. Calls into Windows use the Win64 ABI.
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

This fork builds on the Windows host at `2d99541` and upstream
[fasmg g.l8vn](https://github.com/tgrysztar/fasmg/commit/e888130a6a3d5b4c38fb965e6b94ebbc01dd703d).
