param(
    [string]$RootDir = "",
    [string]$EmitCmd = "",
    [switch]$ForcePortable,
    [switch]$PopulateOfflineCache
)

$ErrorActionPreference = "Stop"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

if ([string]::IsNullOrWhiteSpace($RootDir)) {
    $RootDir = Split-Path -Parent $PSScriptRoot
}
$RootDir = $RootDir.TrimEnd('\', '/')
if ($RootDir.Length -eq 2 -and $RootDir[1] -eq ':') {
    $RootDir = "$RootDir\"
}

function Test-PureAsciiPath {
    param([string]$PathStr)
    if ([string]::IsNullOrWhiteSpace($PathStr)) { return $false }
    return ($PathStr -match '^[\x20-\x7E]+$')
}

# Resolve physical path behind subst drive (if any).
# IMPORTANT: GCC/binutils calls GetFinalPathNameByHandleW on gcc.exe to locate crtend.o and libkernel32.a,
# which fails if mingw64 itself resides inside a non-ASCII physical folder. Therefore the portable
# toolchain must always be extracted to a guaranteed pure-ASCII physical directory.
$PhysicalRoot = $RootDir
try {
    $substLines = (& "$env:SystemRoot\System32\subst.exe" 2>$null)
    foreach ($line in $substLines) {
        if ($line -match '^([A-Za-z]:)\\:\s*=>\s*(.+)$') {
            if ($RootDir.StartsWith($Matches[1], [System.StringComparison]::OrdinalIgnoreCase)) {
                $PhysicalRoot = $Matches[2].Trim()
            }
        }
    }
} catch {
}

if (Test-PureAsciiPath $env:NANOLITE_TOOLCHAIN_DIR) {
    $ToolchainDir = $env:NANOLITE_TOOLCHAIN_DIR
} elseif ((Test-PureAsciiPath $PhysicalRoot) -and (Test-Path -LiteralPath (Join-Path $PhysicalRoot ".toolchain"))) {
    $ToolchainDir = Join-Path $PhysicalRoot ".toolchain"
} elseif (Test-PureAsciiPath $env:LOCALAPPDATA) {
    $ToolchainDir = Join-Path $env:LOCALAPPDATA "NanoLiteVNA\toolchain"
} elseif (Test-PureAsciiPath $env:PUBLIC) {
    $ToolchainDir = Join-Path $env:PUBLIC "NanoLiteVNA\toolchain"
} else {
    $ToolchainDir = "C:\NanoLiteVNA_Toolchain"
}

$MingwPrimaryName  = "winlibs-x86_64-posix-seh-gcc-14.3.0-mingw-w64ucrt-12.0.0-r1.zip"
$MingwPrimaryUrl   = "https://github.com/brechtsanders/winlibs_mingw/releases/download/14.3.0posix-12.0.0-ucrt-r1/winlibs-x86_64-posix-seh-gcc-14.3.0-mingw-w64ucrt-12.0.0-r1.zip"
$MingwFallbackUrl  = "https://github.com/brechtsanders/winlibs_mingw/releases/download/15.2.0posix-14.0.0-ucrt-r7/winlibs-x86_64-posix-seh-gcc-15.2.0-mingw-w64ucrt-14.0.0-r7.zip"

$CmakeArchiveName  = "cmake-3.31.6-windows-x86_64.zip"
$CmakeUrl          = "https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-windows-x86_64.zip"

$WxArchiveName     = "wxWidgets-3.2.6.tar.bz2"
$WxUrl             = "https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.6/wxWidgets-3.2.6.tar.bz2"

$CacheDir     = Join-Path $RootDir "toolchain_cache"
$DownloadDir  = Join-Path $ToolchainDir "_downloads"

function Invoke-FileDownload {
    param(
        [string[]]$Urls,
        [string]$DestPath,
        [long]$MinBytes,
        [string]$Label
    )

    $parent = Split-Path -Parent $DestPath
    if (-not (Test-Path -LiteralPath $parent)) {
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
    }

    $partPath = "$DestPath.part"
    if (Test-Path -LiteralPath $partPath) {
        Remove-Item -LiteralPath $partPath -Force -ErrorAction SilentlyContinue
    }

    $curlExe = Join-Path $env:SystemRoot "System32\curl.exe"
    $lastErr = ""

    foreach ($url in $Urls) {
        Write-Host "[BOOTSTRAP] Downloading $Label ..."
        Write-Host "            URL: $url"

        $ok = $false
        if (Test-Path -LiteralPath $curlExe) {
            & $curlExe -fL --retry 3 --connect-timeout 30 -o $partPath $url
            if ($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $partPath)) {
                $len = (Get-Item -LiteralPath $partPath).Length
                if ($len -ge $MinBytes) {
                    $ok = $true
                } else {
                    $lastErr = "Downloaded file too small ($len bytes)"
                }
            } else {
                $lastErr = "curl.exe exited with code $LASTEXITCODE"
            }
        }

        if (-not $ok) {
            try {
                if (Test-Path -LiteralPath $partPath) {
                    Remove-Item -LiteralPath $partPath -Force -ErrorAction SilentlyContinue
                }
                $oldProg = $ProgressPreference
                $ProgressPreference = "SilentlyContinue"
                Invoke-WebRequest -Uri $url -OutFile $partPath -MaximumRedirection 5 -UseBasicParsing
                $ProgressPreference = $oldProg
                if (Test-Path -LiteralPath $partPath) {
                    $len = (Get-Item -LiteralPath $partPath).Length
                    if ($len -ge $MinBytes) {
                        $ok = $true
                    } else {
                        $lastErr = "Downloaded file too small ($len bytes)"
                    }
                }
            } catch {
                $lastErr = $_.Exception.Message
            }
        }

        if ($ok) {
            if (Test-Path -LiteralPath $DestPath) {
                Remove-Item -LiteralPath $DestPath -Force
            }
            Move-Item -LiteralPath $partPath -Destination $DestPath -Force
            $mb = [math]::Round(((Get-Item -LiteralPath $DestPath).Length / 1MB), 1)
            Write-Host "[BOOTSTRAP] Downloaded $Label ($mb MB)."
            return
        }
    }

    throw "Failed to download $Label. Last error: $lastErr"
}

function Expand-ZipFast {
    param(
        [string]$ZipPath,
        [string]$DestDir,
        [string]$Label
    )

    if (-not (Test-Path -LiteralPath $DestDir)) {
        New-Item -ItemType Directory -Path $DestDir -Force | Out-Null
    }

    Write-Host "[BOOTSTRAP] Extracting $Label to $DestDir ..."
    $tarExe = Join-Path $env:SystemRoot "System32\tar.exe"
    if (Test-Path -LiteralPath $tarExe) {
        & $tarExe -xf $ZipPath -C $DestDir
        if ($LASTEXITCODE -eq 0) {
            return
        }
        Write-Host "[BOOTSTRAP] tar.exe extraction returned $LASTEXITCODE; falling back to Expand-Archive ..."
    }

    $oldProg = $ProgressPreference
    $ProgressPreference = "SilentlyContinue"
    Expand-Archive -LiteralPath $ZipPath -DestinationPath $DestDir -Force
    $ProgressPreference = $oldProg
}

function Test-MingwDirectory {
    param([string]$BinDir)
    if (-not (Test-Path -LiteralPath $BinDir)) { return $false }
    $gcc = Join-Path $BinDir "gcc.exe"
    $gxx = Join-Path $BinDir "g++.exe"
    $rc  = Join-Path $BinDir "windres.exe"
    $nj  = Join-Path $BinDir "ninja.exe"
    $mk  = Join-Path $BinDir "mingw32-make.exe"

    if (-not ((Test-Path -LiteralPath $gcc) -and (Test-Path -LiteralPath $gxx) -and (Test-Path -LiteralPath $rc))) {
        return $false
    }
    if (-not ((Test-Path -LiteralPath $nj) -or (Test-Path -LiteralPath $mk))) {
        return $false
    }
    try {
        $machine = (& $gxx -dumpmachine 2>$null | Out-String).Trim()
        if ($LASTEXITCODE -ne 0) { return $false }
        return ($machine -match "x86_64.*mingw")
    } catch {
        return $false
    }
}

function Test-SystemMingw {
    $gccCmd = Get-Command gcc.exe -ErrorAction SilentlyContinue
    $gxxCmd = Get-Command g++.exe -ErrorAction SilentlyContinue
    $rcCmd  = Get-Command windres.exe -ErrorAction SilentlyContinue
    $njCmd  = Get-Command ninja.exe -ErrorAction SilentlyContinue
    $mkCmd  = Get-Command mingw32-make.exe -ErrorAction SilentlyContinue

    if (-not ($gccCmd -and $gxxCmd -and $rcCmd -and ($njCmd -or $mkCmd))) {
        return $false
    }
    try {
        $machine = (& $gxxCmd.Source -dumpmachine 2>$null | Out-String).Trim()
        if ($LASTEXITCODE -ne 0) { return $false }
        return ($machine -match "x86_64.*mingw")
    } catch {
        return $false
    }
}

function Test-CmakeExecutable {
    param([string]$CmakeExe)
    if ([string]::IsNullOrWhiteSpace($CmakeExe) -or -not (Test-Path -LiteralPath $CmakeExe)) {
        return $false
    }
    try {
        $verOut = (& $CmakeExe --version 2>$null | Out-String)
        if ($LASTEXITCODE -ne 0) { return $false }
        if ($verOut -match "cmake version\s+(\d+)\.(\d+)") {
            $maj = [int]$Matches[1]
            $min = [int]$Matches[2]
            return (($maj -gt 3) -or ($maj -eq 3 -and $min -ge 20))
        }
        return $false
    } catch {
        return $false
    }
}

if ($PopulateOfflineCache) {
    if (-not (Test-Path -LiteralPath $CacheDir)) {
        New-Item -ItemType Directory -Path $CacheDir -Force | Out-Null
    }

    $cachedMingw = Get-ChildItem -Path $CacheDir -Filter "winlibs-x86_64-*.zip" -ErrorAction SilentlyContinue |
        Where-Object { $_.Length -ge 100MB } | Select-Object -First 1
    if (-not $cachedMingw) {
        Invoke-FileDownload -Urls @($MingwPrimaryUrl, $MingwFallbackUrl) `
            -DestPath (Join-Path $CacheDir $MingwPrimaryName) `
            -MinBytes 100MB `
            -Label "Portable WinLibs MinGW-w64 UCRT x86_64 (includes GCC, Ninja, CMake)"
    } else {
        Write-Host "[BOOTSTRAP] Cached MinGW-w64 archive already exists: $($cachedMingw.Name)"
    }

    $wxDest = Join-Path $CacheDir $WxArchiveName
    if (-not ((Test-Path -LiteralPath $wxDest) -and ((Get-Item -LiteralPath $wxDest).Length -ge 15MB))) {
        Invoke-FileDownload -Urls @($WxUrl) `
            -DestPath $wxDest `
            -MinBytes 15MB `
            -Label "wxWidgets 3.2.6 source archive"
    } else {
        Write-Host "[BOOTSTRAP] Cached wxWidgets archive already exists: $WxArchiveName"
    }

    Write-Host "[OK] Offline build cache ready in: $CacheDir"
    exit 0
}

$LocalMingwBin = Join-Path $ToolchainDir "mingw64\bin"
$LocalCmakeBin = Join-Path $ToolchainDir "cmake\bin"
$LocalCmakeExe = Join-Path $LocalCmakeBin "cmake.exe"
$BundledMingwCmakeExe = Join-Path $LocalMingwBin "cmake.exe"

$needMingw = $true
if (Test-MingwDirectory -BinDir $LocalMingwBin) {
    $needMingw = $false
} elseif ((-not $ForcePortable) -and (Test-SystemMingw)) {
    $needMingw = $false
}

if ($needMingw) {
    Write-Host "[BOOTSTRAP] Provisioning portable MinGW-w64 UCRT x86_64 into ASCII toolchain path: $ToolchainDir"
    $mingwZip = $null
    $deleteAfter = $false

    if (Test-Path -LiteralPath $CacheDir) {
        $cached = Get-ChildItem -Path $CacheDir -Filter "winlibs-x86_64-*.zip" -ErrorAction SilentlyContinue |
            Where-Object { $_.Length -ge 100MB } | Select-Object -First 1
        if ($cached) {
            $mingwZip = $cached.FullName
            Write-Host "[BOOTSTRAP] Using offline cached archive: $($cached.Name)"
        }
    }

    if (-not $mingwZip) {
        $mingwZip = Join-Path $DownloadDir $MingwPrimaryName
        Invoke-FileDownload -Urls @($MingwPrimaryUrl, $MingwFallbackUrl) `
            -DestPath $mingwZip `
            -MinBytes 100MB `
            -Label "Portable WinLibs MinGW-w64 UCRT x86_64"
        $deleteAfter = $true
    }

    $mingwTarget = Join-Path $ToolchainDir "mingw64"
    if (Test-Path -LiteralPath $mingwTarget) {
        Remove-Item -LiteralPath $mingwTarget -Recurse -Force
    }
    Expand-ZipFast -ZipPath $mingwZip -DestDir $ToolchainDir -Label "WinLibs MinGW-w64 UCRT x86_64"

    if (-not (Test-MingwDirectory -BinDir $LocalMingwBin)) {
        throw "Extracted MinGW-w64 toolchain in $LocalMingwBin failed verification."
    }

    if ($deleteAfter -and (Test-Path -LiteralPath $mingwZip)) {
        Remove-Item -LiteralPath $mingwZip -Force -ErrorAction SilentlyContinue
    }
    Write-Host "[BOOTSTRAP] Portable MinGW-w64 is ready: $LocalMingwBin"
}

$needCmake = $true
if (Test-CmakeExecutable -CmakeExe $BundledMingwCmakeExe) {
    $needCmake = $false
} elseif (Test-CmakeExecutable -CmakeExe $LocalCmakeExe) {
    $needCmake = $false
} elseif (-not $ForcePortable) {
    $sysCmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($sysCmake -and (Test-CmakeExecutable -CmakeExe $sysCmake.Source)) {
        $needCmake = $false
    }
}

if ($needCmake) {
    Write-Host "[BOOTSTRAP] Provisioning portable CMake 3.31.6 x86_64 into $LocalCmakeBin ..."
    $cmakeZip = $null
    $deleteAfter = $false

    if (Test-Path -LiteralPath $CacheDir) {
        $cached = Get-ChildItem -Path $CacheDir -Filter "cmake-*-windows-x86_64.zip" -ErrorAction SilentlyContinue |
            Where-Object { $_.Length -ge 20MB } | Select-Object -First 1
        if ($cached) {
            $cmakeZip = $cached.FullName
            Write-Host "[BOOTSTRAP] Using offline cached archive: $($cached.Name)"
        }
    }

    if (-not $cmakeZip) {
        $cmakeZip = Join-Path $DownloadDir $CmakeArchiveName
        Invoke-FileDownload -Urls @($CmakeUrl) `
            -DestPath $cmakeZip `
            -MinBytes 20MB `
            -Label "Portable CMake 3.31.6 Windows x86_64"
        $deleteAfter = $true
    }

    $extractTmp = Join-Path $ToolchainDir "_cmake_extract"
    if (Test-Path -LiteralPath $extractTmp) {
        Remove-Item -LiteralPath $extractTmp -Recurse -Force
    }
    Expand-ZipFast -ZipPath $cmakeZip -DestDir $extractTmp -Label "Portable CMake 3.31.6"

    $foundExe = Get-ChildItem -Path $extractTmp -Filter "cmake.exe" -Recurse | Select-Object -First 1
    if (-not $foundExe) {
        throw "cmake.exe was not found inside extracted CMake archive."
    }
    $innerRoot = Split-Path -Parent (Split-Path -Parent $foundExe.FullName)

    $cmakeTarget = Join-Path $ToolchainDir "cmake"
    if (Test-Path -LiteralPath $cmakeTarget) {
        Remove-Item -LiteralPath $cmakeTarget -Recurse -Force
    }
    Move-Item -LiteralPath $innerRoot -Destination $cmakeTarget -Force
    Remove-Item -LiteralPath $extractTmp -Recurse -Force -ErrorAction SilentlyContinue

    if (-not (Test-CmakeExecutable -CmakeExe $LocalCmakeExe)) {
        throw "Extracted CMake in $LocalCmakeExe failed verification."
    }

    if ($deleteAfter -and (Test-Path -LiteralPath $cmakeZip)) {
        Remove-Item -LiteralPath $cmakeZip -Force -ErrorAction SilentlyContinue
    }
    Write-Host "[BOOTSTRAP] Portable CMake is ready: $LocalCmakeBin"
}

if (Test-Path -LiteralPath $DownloadDir) {
    $remaining = Get-ChildItem -Path $DownloadDir -ErrorAction SilentlyContinue
    if (-not $remaining) {
        Remove-Item -LiteralPath $DownloadDir -Force -ErrorAction SilentlyContinue
    }
}

# Ensure wxWidgets 3.2.6 source archive is cached via Windows native TLS (Schannel),
# avoiding GnuTLS CA bundle limitations in portable CMake builds.
$ResolvedWxArchive = ""
$OfflineWx = Join-Path $CacheDir $WxArchiveName
$LocalWxCache = Join-Path (Join-Path $ToolchainDir "cache") $WxArchiveName
if ((Test-Path -LiteralPath $OfflineWx) -and ((Get-Item -LiteralPath $OfflineWx).Length -ge 15MB)) {
    $ResolvedWxArchive = $OfflineWx
    Write-Host "[BOOTSTRAP] Using offline cached wxWidgets archive: $OfflineWx"
} else {
    if (-not ((Test-Path -LiteralPath $LocalWxCache) -and ((Get-Item -LiteralPath $LocalWxCache).Length -ge 15MB))) {
        Invoke-FileDownload -Urls @($WxUrl) `
            -DestPath $LocalWxCache `
            -MinBytes 15MB `
            -Label "wxWidgets 3.2.6 source archive"
    }
    $ResolvedWxArchive = $LocalWxCache
}

if (-not [string]::IsNullOrWhiteSpace($EmitCmd)) {
    $lines = @("@echo off")
    if (Test-Path -LiteralPath $LocalCmakeBin) {
        $lines += "set `"PATH=$LocalCmakeBin;%PATH%`""
    }
    if (Test-Path -LiteralPath $LocalMingwBin) {
        $lines += "set `"PATH=$LocalMingwBin;%PATH%`""
    }
    if ((-not [string]::IsNullOrWhiteSpace($ResolvedWxArchive)) -and (Test-PureAsciiPath $ResolvedWxArchive)) {
        $lines += "set `"NANOLITE_WX_ARCHIVE=$ResolvedWxArchive`""
    }
    [System.IO.File]::WriteAllLines($EmitCmd, $lines, [System.Text.Encoding]::ASCII)
}

exit 0
