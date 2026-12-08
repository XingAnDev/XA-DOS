[CmdletBinding()]
param(
    [string]$ClangPath,
    [string]$LldPath,
    [string]$XorrisoPath,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$BuildDir = Join-Path $Root 'build'
$ObjDir = Join-Path $BuildDir 'obj'
$IsoRoot = Join-Path $BuildDir 'iso-root'
$LimineCache = Join-Path $Root 'tools\limine-cache'
$IsoPath = Join-Path $BuildDir 'XA-DOS.iso'

function Find-Executable {
    param([string[]]$Names, [string[]]$ExtraPaths = @())
    foreach ($name in $Names) {
        $found = Get-Command $name -ErrorAction SilentlyContinue
        if ($found) { return $found.Source }
    }
    foreach ($path in $ExtraPaths) {
        if ($path -and (Test-Path -LiteralPath $path -PathType Leaf)) { return $path }
    }
    return $null
}

function Invoke-Checked {
    param([string]$FilePath, [string[]]$Arguments)
    Write-Host ('> ' + (Split-Path -Leaf $FilePath) + ' ' + ($Arguments -join ' ')) -ForegroundColor DarkGray
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed (exit $LASTEXITCODE): $FilePath"
    }
}

if ($Clean) {
    if (Test-Path -LiteralPath $BuildDir) {
        Remove-Item -LiteralPath $BuildDir -Recurse -Force
    }
}

$llvmBin = 'C:\Program Files\LLVM\bin'
if (-not $ClangPath) {
    $ClangPath = Find-Executable -Names @('clang.exe', 'clang') -ExtraPaths @(
        (Join-Path $llvmBin 'clang.exe')
    )
}
if (-not $LldPath) {
    $LldPath = Find-Executable -Names @('ld.lld.exe', 'ld.lld') -ExtraPaths @(
        (Join-Path $llvmBin 'ld.lld.exe')
    )
}
if (-not $XorrisoPath) {
    $XorrisoPath = Find-Executable -Names @('xorriso.exe', 'xorriso') -ExtraPaths @(
        'C:\msys64\usr\bin\xorriso.exe',
        'C:\msys64\mingw64\bin\xorriso.exe',
        'C:\msys64\ucrt64\bin\xorriso.exe'
    )
}
$PythonPath = Find-Executable -Names @('python.exe', 'python')

$missing = @()
if (-not $ClangPath) { $missing += 'clang.exe (LLVM for Windows)' }
if (-not $LldPath) { $missing += 'ld.lld.exe (LLVM for Windows)' }
if (-not $XorrisoPath) { $missing += 'xorriso.exe (ISO creation tool)' }
if (-not $PythonPath) { $missing += 'python.exe (XAS assembler and XAE image generator)' }
if ($missing.Count -gt 0) {
    Write-Host 'Missing build tools:' -ForegroundColor Red
    $missing | ForEach-Object { Write-Host "  - $_" -ForegroundColor Yellow }
    Write-Host ''
    Write-Host 'The project build itself is PowerShell-native. No WSL/Ubuntu is required.'
    Write-Host 'For xorriso, an available Windows build is provided by MSYS2; install the xorriso package,'
    Write-Host 'then rerun this script. The package provides xorriso.exe for Windows.'
    exit 2
}

New-Item -ItemType Directory -Force -Path $ObjDir | Out-Null
New-Item -ItemType Directory -Force -Path $IsoRoot | Out-Null

# Assemble the XAS v2 game and convert the validated image into a build-only C include.
$PacmanXae = Join-Path $BuildDir 'PACMAN.XAE'
$PacmanInc = Join-Path $BuildDir 'pacman.inc'
Invoke-Checked -FilePath $PythonPath -Arguments @((Join-Path $Root 'tools\xaecc.py'), (Join-Path $Root 'programs\PACMAN.XAS'), $PacmanXae)
Invoke-Checked -FilePath $PythonPath -Arguments @((Join-Path $Root 'tools\xae2inc.py'), $PacmanXae, $PacmanInc, '--force')

$commonFlags = @(
    '--target=x86_64-unknown-none-elf',
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
    '-ffreestanding', '-fno-builtin', '-fno-stack-protector',
    '-fno-pic', '-fno-pie', '-fno-asynchronous-unwind-tables',
    '-fno-unwind-tables', '-mno-red-zone', '-mcmodel=kernel',
    '-mno-sse', '-mno-sse2', '-mno-mmx', '-msoft-float',
    '-I', (Join-Path $Root 'include'), '-I', $BuildDir
)

$sources = @(
    'kernel\main.c',
    'kernel\arch\x86_64\io.c',
    'kernel\arch\x86_64\pci_config.c',
    'kernel\drivers\serial.c',
    'kernel\drivers\keyboard.c',
    'kernel\drivers\speaker.c',
    'kernel\drivers\rtl8139.c',
    'kernel\drivers\e1000.c',
    'kernel\terminal.c',
    'kernel\hardware\hwinfo.c',
    'kernel\hardware\firmware.c',
    'kernel\hardware\pci_scan.c',
    'kernel\net\packet.c',
    'kernel\net\state.c',
    'kernel\net\stack.c',
    'kernel\net\dhcp.c',
    'kernel\net\dns.c',
    'kernel\net\http.c',
    'kernel\net\http_client.c',
    'kernel\crypto\sha256.c',
    'kernel\storage\block.c',
    'kernel\storage\partition.c',
    'kernel\storage\partition_edit.c',
    'kernel\storage\ata_identify.c',
    'kernel\storage\ata_pio.c',
    'kernel\storage\ahci.c',
    'kernel\storage\ahci_spec.c',
    'kernel\memory\memmap.c',
    'kernel\memory\pmm.c',
    'kernel\memory\heap.c',
    'kernel\memory\vmm.c',
    'kernel\fs\ramfs.c',
    'kernel\fs\pfs.c',
    'kernel\exec\xae.c',
    'kernel\exec\xae_vm.c',
    'kernel\shell\shell.c',
    'kernel\shell\tui.c',
    'kernel\shell\command_catalog.c',
    'kernel\shell\pci_command.c',
    'kernel\shell\storage_command.c',
    'kernel\shell\network_command.c'
)

$objects = @()
foreach ($source in $sources) {
    $sourcePath = Join-Path $Root $source
    $objectName = ($source -replace '[\\/]', '_') -replace '\.c$', '.o'
    $objectPath = Join-Path $ObjDir $objectName
    $args = @() + $commonFlags + @('-c', $sourcePath, '-o', $objectPath)
    Invoke-Checked -FilePath $ClangPath -Arguments $args
    $objects += $objectPath
}

$KernelPath = Join-Path $BuildDir 'kernel.elf'
$linkArgs = @('-m', 'elf_x86_64', '-T', (Join-Path $Root 'linker.ld'), '--build-id=none', '-o', $KernelPath) + $objects
Invoke-Checked -FilePath $LldPath -Arguments $linkArgs

# Fetch the official Limine binary release only if the cache is not populated.
$limineBiosSys = Get-ChildItem -LiteralPath $LimineCache -Filter 'limine-bios.sys' -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $limineBiosSys) {
    Write-Host 'Downloading the official Limine binary release...' -ForegroundColor Cyan
    New-Item -ItemType Directory -Force -Path $LimineCache | Out-Null
    $headers = @{ 'User-Agent' = 'XA-DOS-build-script' }
    $release = Invoke-RestMethod -Uri 'https://api.github.com/repos/limine-bootloader/limine/releases/latest' -Headers $headers
    # Current Limine binary releases use the stable asset name
    # 'limine-binary.tar.gz' (without the release version in the filename).
    # Accept that canonical name first, while retaining compatibility with
    # older/versioned names if upstream changes the packaging again.
    $asset = $release.assets | Where-Object { $_.name -eq 'limine-binary.tar.gz' } | Select-Object -First 1
    if (-not $asset) {
        $asset = $release.assets | Where-Object { $_.name -match '^limine-binary(?:-[^/]+)?\.tar\.gz$' } | Select-Object -First 1
    }
    if (-not $asset) {
        $available = ($release.assets | ForEach-Object { $_.name }) -join ', '
        throw "Could not locate the official Limine binary tar.gz asset in release $($release.tag_name). Available assets: $available"
    }

    Write-Host "Limine release: $($release.tag_name)" -ForegroundColor Cyan
    Write-Host "Limine asset:   $($asset.name)" -ForegroundColor Cyan
    $archive = Join-Path $LimineCache $asset.name
    Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $archive -Headers $headers

    # Verify the download against GitHub's published SHA-256 when available.
    if ($asset.digest -and $asset.digest -match '^sha256:([0-9a-fA-F]{64})$') {
        $expectedHash = $Matches[1].ToLowerInvariant()
        $actualHash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actualHash -ne $expectedHash) {
            Remove-Item -LiteralPath $archive -Force
            throw "Limine archive SHA-256 mismatch. Expected $expectedHash, got $actualHash."
        }
        Write-Host 'Limine archive SHA-256: verified' -ForegroundColor Green
    }
    else {
        Write-Warning 'GitHub did not provide an asset digest in the release API response; downloaded over HTTPS from the official Limine release.'
    }

    & tar.exe -xzf $archive -C $LimineCache
    if ($LASTEXITCODE -ne 0) { throw 'Failed to extract Limine release archive.' }
    $limineBiosSys = Get-ChildItem -LiteralPath $LimineCache -Filter 'limine-bios.sys' -File -Recurse | Select-Object -First 1
}

if (-not $limineBiosSys) { throw 'Limine binary package is missing limine-bios.sys.' }
$requiredFiles = @('limine-bios.sys', 'limine-bios-cd.bin', 'limine-uefi-cd.bin', 'BOOTX64.EFI')
$limineFiles = @{}
foreach ($file in $requiredFiles) {
    $foundFile = Get-ChildItem -LiteralPath $LimineCache -Filter $file -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $foundFile) {
        throw "Limine package is missing $file."
    }
    $limineFiles[$file] = $foundFile.FullName
}

# Recreate the staging directory without touching source files or the Limine cache.
if (Test-Path -LiteralPath $IsoRoot) { Remove-Item -LiteralPath $IsoRoot -Recurse -Force }
$BootDir = Join-Path $IsoRoot 'boot'
$BootLimineDir = Join-Path $BootDir 'limine'
$EfiDir = Join-Path $IsoRoot 'EFI\BOOT'
New-Item -ItemType Directory -Force -Path $BootLimineDir, $EfiDir | Out-Null
Copy-Item -LiteralPath $KernelPath -Destination (Join-Path $BootDir 'kernel.elf')
Copy-Item -LiteralPath (Join-Path $Root 'limine.conf') -Destination (Join-Path $BootLimineDir 'limine.conf')
foreach ($file in $requiredFiles) {
    Copy-Item -LiteralPath ($limineFiles[$file]) -Destination (Join-Path $BootLimineDir $file)
}
Copy-Item -LiteralPath ($limineFiles['BOOTX64.EFI']) -Destination (Join-Path $EfiDir 'BOOTX64.EFI')

# xorriso from MSYS2 uses POSIX paths. Replacing backslashes with slashes
# is not enough: a Windows path such as D:/work/... is treated as a relative
# POSIX path and gets appended to the current directory. Convert both paths
# with the cygpath.exe shipped beside MSYS2's xorriso.exe.
$XorrisoBinDir = Split-Path -Parent $XorrisoPath
$CygpathPath = Join-Path $XorrisoBinDir 'cygpath.exe'
if (-not (Test-Path -LiteralPath $CygpathPath -PathType Leaf)) {
    $CygpathPath = Find-Executable -Names @('cygpath.exe', 'cygpath') -ExtraPaths @(
        'C:\msys64\usr\bin\cygpath.exe'
    )
}
if (-not $CygpathPath) {
    throw 'cygpath.exe was not found. It is required to convert Windows paths for the MSYS2 xorriso executable.'
}

function ConvertTo-XorrisoPath {
    param([Parameter(Mandatory = $true)][string]$WindowsPath)

    # MSYS2 cygpath emits UTF-8 on this setup. Windows PowerShell 5.1 may
    # otherwise decode its native stdout using the active OEM code page,
    # corrupting non-ASCII paths (for example, D:\下载 becomes mojibake).
    # Temporarily set the native-process output decoder to UTF-8 and restore
    # the caller's console encoding immediately afterward.
    $previousConsoleEncoding = [Console]::OutputEncoding
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    try {
        [Console]::OutputEncoding = $utf8NoBom

        $converted = & $CygpathPath -u $WindowsPath
        $convertExitCode = $LASTEXITCODE
        if ($convertExitCode -ne 0 -or -not $converted) {
            throw "cygpath failed to convert path for xorriso: $WindowsPath"
        }
        $convertedText = ([string]$converted).Trim()
        if ([string]::IsNullOrWhiteSpace($convertedText)) {
            throw "cygpath returned an empty POSIX path for: $WindowsPath"
        }

        # Round-trip the result back to a Windows path. This catches encoding
        # corruption before xorriso is launched and gives a useful error.
        $roundTrip = & $CygpathPath -w $convertedText
        $roundTripExitCode = $LASTEXITCODE
        if ($roundTripExitCode -ne 0 -or -not $roundTrip) {
            throw "cygpath could not round-trip the converted path: $WindowsPath"
        }
        $expectedPath = [System.IO.Path]::GetFullPath($WindowsPath).TrimEnd('\')
        $actualPath = [System.IO.Path]::GetFullPath(([string]$roundTrip).Trim()).TrimEnd('\')
        if (-not [string]::Equals($expectedPath, $actualPath, [StringComparison]::OrdinalIgnoreCase)) {
            throw "Path encoding check failed. Expected '$expectedPath' but cygpath returned '$actualPath'. Try moving the project to an ASCII-only path such as D:\XA-DOS."
        }
    }
    finally {
        [Console]::OutputEncoding = $previousConsoleEncoding
    }

    return $convertedText
}

$IsoRootForTool = ConvertTo-XorrisoPath -WindowsPath $IsoRoot
$IsoPathForTool = ConvertTo-XorrisoPath -WindowsPath $IsoPath
if (Test-Path -LiteralPath $IsoPath) { Remove-Item -LiteralPath $IsoPath -Force }
$isoArgs = @(
    '-as', 'mkisofs', '-R', '-r', '-J',
    '-b', 'boot/limine/limine-bios-cd.bin',
    '-no-emul-boot', '-boot-load-size', '4', '-boot-info-table',
    '--efi-boot', 'boot/limine/limine-uefi-cd.bin',
    $IsoRootForTool, '-o', $IsoPathForTool
)
Invoke-Checked -FilePath $XorrisoPath -Arguments $isoArgs

# This recipe intentionally creates an optical ISO without an appended GPT
# EFI partition. Limine's `bios-install` is a post-processing step for MBR/GPT
# disk images and the official BIOS/UEFI hybrid-ISO recipe; running it here
# would fail because this optical-only image has no suitable partition table.
# The ISO is intended for the current VMware UEFI CD/DVD test.
Write-Host ''
Write-Host 'XA-DOS UEFI optical ISO created:' -ForegroundColor Green
Write-Host "  $IsoPath" -ForegroundColor Cyan
Write-Host 'BIOS hybrid/USB boot is not enabled by this optical-only build.' -ForegroundColor Yellow
Write-Host 'Attach this ISO to a VMware Workstation Pro VM (Other 64-bit, UEFI, Secure Boot off).'
