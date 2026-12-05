[CmdletBinding()]
param(
    [string]$InputPath = 'build\MYAPP.XAE',
    [string]$OutputPath = 'kernel\exec\myapp.inc'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    throw 'Save this script in the XA-DOS project root before running it.'
}

function Resolve-ProjectPath([string]$Path) {
    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path)
    }
    return [System.IO.Path]::GetFullPath((Join-Path $ProjectRoot $Path))
}

$InputFile = Resolve-ProjectPath $InputPath
$OutputFile = Resolve-ProjectPath $OutputPath
$OutputDirectory = Split-Path -Parent $OutputFile

if (-not (Test-Path -LiteralPath $InputFile -PathType Leaf)) {
    throw "XAE input file was not found: $InputFile"
}
if (-not (Test-Path -LiteralPath $OutputDirectory -PathType Container)) {
    throw "Output directory was not found: $OutputDirectory"
}

$Bytes = [System.IO.File]::ReadAllBytes($InputFile)
if ($Bytes.Length -lt 32) {
    throw "XAE file is too small to contain the 32-byte header: $($Bytes.Length) bytes"
}
if ($Bytes.Length -gt 4096) {
    throw "XAE file exceeds XA-DOS v1's 4096-byte limit: $($Bytes.Length) bytes"
}
if ($Bytes[0] -ne 0x58 -or $Bytes[1] -ne 0x41 -or $Bytes[2] -ne 0x45 -or $Bytes[3] -ne 0x31) {
    throw 'Invalid XAE magic. Expected XAE1 (58 41 45 31).'
}

$Lines = New-Object 'System.Collections.Generic.List[string]'
for ($i = 0; $i -lt $Bytes.Length; $i += 12) {
    $End = [Math]::Min($i + 12, $Bytes.Length)
    $Values = New-Object 'System.Collections.Generic.List[string]'
    for ($j = $i; $j -lt $End; $j++) {
        $Values.Add(('0x{0:X2}u' -f [int]$Bytes[$j]))
    }
    $Lines.Add(($Values -join ', ') + ',')
}

$IncludeText = ($Lines -join "`r`n") + "`r`n"
if (Test-Path -LiteralPath $OutputFile -PathType Leaf) {
    $BackupFile = $OutputFile + '.bak'
    [System.IO.File]::Copy($OutputFile, $BackupFile, $true)
    Write-Host "Previous MYAPP include backed up to: $BackupFile" -ForegroundColor Yellow
}
[System.IO.File]::WriteAllText($OutputFile, $IncludeText, [System.Text.Encoding]::ASCII)

$WrittenText = [System.IO.File]::ReadAllText($OutputFile, [System.Text.Encoding]::ASCII)
$TokenCount = [regex]::Matches($WrittenText, '0x[0-9A-Fa-f]{2}u').Count
if ($TokenCount -ne $Bytes.Length) {
    throw "Include verification failed: expected $($Bytes.Length) byte tokens, found $TokenCount."
}

Write-Host ''
Write-Host 'MYAPP.XAE include generated successfully.' -ForegroundColor Green
Write-Host "Input : $InputFile"
Write-Host "Output: $OutputFile"
Write-Host "Bytes : $($Bytes.Length)"
Write-Host "Tokens: $TokenCount"
Write-Host ''
Write-Host 'The original kernel\exec\xae_demo.inc is untouched.' -ForegroundColor Green
Write-Host 'Next: add myapp_image and its xa_fs_write_bytes registration to kernel\exec\xae.c.' -ForegroundColor Cyan
