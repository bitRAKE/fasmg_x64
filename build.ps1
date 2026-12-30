[CmdletBinding()]
param(
    [string]$Bootstrap,
    [ValidateSet('All', 'Native', 'NativeVT', 'Win32x64', 'Zen4')]
    [string]$Target = 'All'
)

$ErrorActionPreference = 'Stop'
if (!$Bootstrap) { $Bootstrap = Join-Path $PSScriptRoot 'core\fasmg.exe' }
$Bootstrap = (Resolve-Path -LiteralPath $Bootstrap).Path
$oldInclude = $env:INCLUDE

function Build-FasmgHost([string]$Name, [string]$Source) {
    $first = Join-Path $PSScriptRoot "build\$Name-stage1.exe"
    $second = Join-Path $PSScriptRoot "build\$Name-stage2.exe"
    & $Bootstrap $Source $first
    if ($LASTEXITCODE -ne 0) { throw "Bootstrap failed ($LASTEXITCODE)" }
    $image = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $first).Path)
    $pe = [BitConverter]::ToInt32($image, 0x3C)
    if ([BitConverter]::ToUInt16($image, 0) -ne 0x5A4D -or
        [BitConverter]::ToUInt32($image, $pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($image, $pe + 4) -ne 0x8664 -or
        [BitConverter]::ToUInt16($image, $pe + 24) -ne 0x20B) {
        throw 'Expected an AMD64 PE32+ executable'
    }

    $optional = $pe + 24
    $flags = [BitConverter]::ToUInt16($image, $optional + 70)
    $relocations = $optional + 112 + 5 * 8
    if ($Name -eq 'Win32x64') {
        # The shared 32-bit core has absolute dword addresses.
        if ([BitConverter]::ToUInt64($image, $optional + 24) -ne 0x400000 -or
            ($flags -band 0x160) -ne 0x100 -or
            [BitConverter]::ToUInt32($image, $relocations) -ne 0) {
            throw 'Expected the fixed-base Win32x64 host with NX'
        }
    } else {
        if ([BitConverter]::ToUInt32($image, $optional + 48) -ne 10 -or
            [BitConverter]::ToUInt16($image, $optional + 68) -ne 3 -or
            ($flags -band 0x160) -ne 0x160 -or
            [BitConverter]::ToUInt32($image, $relocations) -eq 0 -or
            [BitConverter]::ToUInt32($image, $relocations + 4) -eq 0) {
            throw 'Expected subsystem 10.0 console, NX, high-entropy ASLR and base relocations'
        }
    }

    & $first $Source $second
    if ($LASTEXITCODE -ne 0) { throw "Native rebuild failed ($LASTEXITCODE)" }
    $hash = (Get-FileHash -LiteralPath $second -Algorithm SHA256).Hash
    if ($hash -ne (Get-FileHash -LiteralPath $first -Algorithm SHA256).Hash) {
        throw 'Bootstrap and native builds differ'
    }
    Write-Host "Verified $Name AMD64 self-build. SHA256 $hash"
}

Push-Location -LiteralPath $PSScriptRoot
try {
    $env:INCLUDE = $null
    $null = New-Item -ItemType Directory -Force -Path build
    # The outer array keeps a single match from being unwrapped.
    $hosts = @(@(
        @('Native', 'core\x86_64\windows\fasmg.asm', 'fasmg.exe'),
        @('NativeVT', 'core\x86_64\windows\fasmg_vt.asm', 'fasmg-vt.exe'),
        @('Win32x64', 'core\x86_32\windows\x64\fasmg.asm', 'fasmg-win32x64.exe')
    ) | Where-Object { $Target -in 'All', $_[0] })
    # This target runs the new binary during the self-build. Keep it opt-in.
    if ($Target -eq 'Zen4') {
        $hosts = @(
            @('Native_zen4', 'core\x86_64\windows\fasmg_zen4.asm', 'build\fasmg_zen4.exe'),
            @('NativeVT_zen4', 'core\x86_64\windows\fasmg_vt_zen4.asm', 'build\fasmg_vt_zen4.exe')
        )
    }
    # Finish every requested build before replacing any executable.
    foreach ($item in $hosts) { Build-FasmgHost $item[0] $item[1] }
    foreach ($item in $hosts) {
        Copy-Item -LiteralPath "build\$($item[0])-stage2.exe" -Destination $item[2] -Force
    }
} finally {
    $env:INCLUDE = $oldInclude
    Pop-Location
}
