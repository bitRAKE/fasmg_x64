# fasmg for Windows AMD64

Run the repository-root **fasmg.exe** on x64 Windows. It is a standalone
PE32+ console program. It needs only the Windows system libraries at runtime.
The original Win32 assembler remains at `core\fasmg.exe` for bootstrapping
and comparison.

```powershell
.\fasmg.exe source.asm output.bin
```

The [manual](core/docs/manual.txt) covers the language. For a working x86
example, run the following from the repository root in PowerShell.

```powershell
$env:INCLUDE = "$PWD\core\examples\x86\include"
.\fasmg.exe core\examples\x86\win64.asm hello.exe
```

## Build and verify

```powershell
.\build.ps1
py -3 tests\win64.py
```

The build uses the included Win32 bootstrap, checks the AMD64 machine
type and PE32+ magic, then runs the new assembler on its own source.
It replaces the root executable only after the two SHA-256 digests match.
To build entirely with AMD64 executables, use
`.\build.ps1 -Bootstrap .\fasmg.exe`. No SDK, external headers or network
connection are needed. Python 3 is only used for the regression tests.

Tests compare bytes with the Win32 reference across the bundled examples
and four host builds. They also check command-line options, include paths,
pass limits, diagnostics, large output, file offsets and console writes.

## Implementation

This fork starts at upstream [fasmg g.l8vn](https://github.com/tgrysztar/fasmg/commit/e888130a6a3d5b4c38fb965e6b94ebbc01dd703d).
The [Windows AMD64 host](core/source/windows/x64) uses the shared assembler
sources unchanged. The Linux x64 self-host macros expand register saves,
stack accesses and indirect branches into AMD64 instructions at assembly
time. The Win64 host uses the bundled `proc64.inc` and `import64.inc` for
API calls and imports. The command line and paths follow the original
Windows ANSI interface.

The engine retains 32-bit internal pointers. The image has a fixed base of
`0x400000` with ASLR disabled. The allocator uses `VirtualQuery` and
`VirtualAlloc` to locate usable ranges below 4 GiB. Available working memory
is limited by free space in that range. The native stack, OS handles, file
positions and import addresses are 64-bit. The host architecture does not
restrict the target instruction sets that fasmg macros can assemble.

See [license.txt](core/license.txt) for the upstream copyright and license.

## Upstream examples library

This is a collection of various macroinstruction sets, scripts and examples for fasmg.

- The official website of flat assembler: http://flatassembler.net/
- Overview of fasmg: http://flatassembler.net/docs.php?article=fasmg
- Manual: http://flatassembler.net/docs.php?article=fasmg_manual
