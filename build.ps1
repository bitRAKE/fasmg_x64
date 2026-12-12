[CmdletBinding()]
param(
    [string]$Bootstrap
)

$ErrorActionPreference = 'Stop'
if (!$Bootstrap) { $Bootstrap = Join-Path $PSScriptRoot 'core\fasmg.exe' }
$Bootstrap = (Resolve-Path -LiteralPath $Bootstrap).Path
$oldInclude = $env:INCLUDE
Push-Location -LiteralPath $PSScriptRoot
try {
    # Resolve headers from this checkout even in a developer command prompt.
    $env:INCLUDE = $null
    $source = 'core\source\windows\x64\fasmg.asm'
    $null = New-Item -ItemType Directory -Force -Path build
    $first = 'build\stage1.exe'
    $second = 'build\stage2.exe'

    & $Bootstrap $source $first
    if ($LASTEXITCODE -ne 0) { throw "Bootstrap failed ($LASTEXITCODE)" }
    $image = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $first).Path)
    $pe = [BitConverter]::ToInt32($image, 0x3C)
    if ([BitConverter]::ToUInt16($image, 0) -ne 0x5A4D -or
        [BitConverter]::ToUInt32($image, $pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($image, $pe + 4) -ne 0x8664 -or
        [BitConverter]::ToUInt16($image, $pe + 24) -ne 0x20B) {
        throw 'Expected an AMD64 PE32+ executable'
    }

    & ".\$first" $source $second
    if ($LASTEXITCODE -ne 0) { throw "Native rebuild failed ($LASTEXITCODE)" }
    $hash = (Get-FileHash -LiteralPath $second -Algorithm SHA256).Hash
    if ($hash -ne (Get-FileHash -LiteralPath $first -Algorithm SHA256).Hash) {
        throw 'Bootstrap and native builds differ'
    }
    Copy-Item -LiteralPath $second -Destination .\fasmg.exe -Force
    Write-Host "Verified AMD64 self-build. fasmg.exe SHA256 $hash"
} finally {
    $env:INCLUDE = $oldInclude
    Pop-Location
}
