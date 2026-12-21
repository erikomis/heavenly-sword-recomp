<#
.SYNOPSIS
    Build the separate Windows native port of Heavenly Sword (x86_64, Vulkan + D3D12).

.DESCRIPTION
    Configures and builds windows/CMakeLists.txt with clang-cl + Ninja,
    serialised behind cache/build.lock and guarded on free disk space and
    parallel chunk count (same safety model as tools/build.sh and
    tools/android/build.sh).

.EXAMPLE
    .\tools\windows\build.ps1 -AllowFull
    .\tools\windows\build.ps1 -ConfigureOnly
    .\tools\windows\build.ps1 -Jobs 4 -GlslangSource C:\deps\glslang
    .\tools\windows\build.ps1 -Vulkan:$false   # D3D12-only build
#>
[CmdletBinding()]
param(
    [switch]$ConfigureOnly,
    [switch]$Check,
    [switch]$AllowFull,
    [switch]$NoLiftOpt,
    [bool]$Vulkan = $true,
    [int]$Jobs = 2,
    [string]$BuildDir = "",
    [string]$ToolkitDir = "",
    [string]$RecompDir = "",
    [string]$SpuDir = "",
    [string]$GlslangSource = "",
    [string]$FfmpegIncludeDir = "",
    [string]$Target = "HeavenlySwordRecomp"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$HsRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$TitleId = "BCUS98132"

if (-not $ToolkitDir) {
    $ToolkitDir = if ($env:PS3RECOMP_DIR) { $env:PS3RECOMP_DIR } else { Join-Path (Split-Path $HsRoot -Parent) "ps3recomp-hs" }
}
if (-not $RecompDir) {
    $RecompDir = if ($env:HS_RECOMP) { $env:HS_RECOMP } else { Join-Path $HsRoot "recompiled\$TitleId" }
}
if (-not $SpuDir) {
    $SpuDir = if ($env:HS_SPU_DIR) { $env:HS_SPU_DIR } else { Join-Path $HsRoot "port\spu" }
}
if (-not $BuildDir) {
    $BuildDir = if ($env:HS_WINDOWS_BUILD) { $env:HS_WINDOWS_BUILD } else { Join-Path $HsRoot "build\windows-x64" }
}
if (-not $GlslangSource -and $env:HS_GLSLANG_SOURCE) { $GlslangSource = $env:HS_GLSLANG_SOURCE }
if (-not $FfmpegIncludeDir -and $env:HS_FFMPEG_INCLUDE_DIR) { $FfmpegIncludeDir = $env:HS_FFMPEG_INCLUDE_DIR }

function Refuse([string]$Msg) {
    Write-Error "windows build: REFUSED: $Msg"
    exit 2
}

foreach ($tool in @("cmake", "ninja", "clang-cl")) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        Refuse "missing '$tool' on PATH. Run .\tools\windows\setup_deps.ps1 for setup steps."
    }
}

if (-not (Test-Path (Join-Path $ToolkitDir "CMakeLists.txt"))) {
    Refuse "toolkit not found at '$ToolkitDir' (set PS3RECOMP_DIR or -ToolkitDir)"
}
if (-not (Test-Path (Join-Path $RecompDir "ppu_recomp.h"))) {
    Refuse "no lift at '$RecompDir' (ppu_recomp.h missing). Lift the EBOOT first."
}
if ($Vulkan -and -not $env:VULKAN_SDK -and -not $env:PS3RECOMP_VULKAN_INCLUDE_DIR) {
    Write-Warning "VULKAN_SDK is not set; CMake will search default include paths for vulkan/vulkan.h."
}

$CacheDir = Join-Path $HsRoot "cache"
New-Item -ItemType Directory -Force -Path $CacheDir | Out-Null

# Check free disk space (>= 4 GB)
$driveRoot = [System.IO.Path]::GetPathRoot($HsRoot)
$drive = Get-PSDrive -Name $driveRoot.TrimEnd(":\") -ErrorAction SilentlyContinue
if ($drive -and ($drive.Free / 1GB) -lt 4) {
    Refuse ("only {0:N1} GB free on $driveRoot (minimum 4 GB)" -f ($drive.Free / 1GB))
}

# Serialise builds behind cache/build.lock
$LockDir = Join-Path $CacheDir "build.lock"
if (Test-Path $LockDir) {
    $pidFile = Join-Path $LockDir "pid"
    if (Test-Path $pidFile) {
        $holder = (Get-Content $pidFile -ErrorAction SilentlyContinue | Select-Object -First 1)
        if ($holder -and (Get-Process -Id ([int]$holder) -ErrorAction SilentlyContinue)) {
            Refuse "build lock held by PID $holder"
        }
    }
    Remove-Item -Recurse -Force $LockDir -ErrorAction SilentlyContinue
}
New-Item -ItemType Directory -Force -Path $LockDir | Out-Null
Set-Content -Path (Join-Path $LockDir "pid") -Value $PID
Set-Content -Path (Join-Path $LockDir "owner") -Value "$env:USERNAME (windows)"

try {
    # Optional lift_opt pass (same passes as Android, -j 1 on Windows)
    $EffectiveRecomp = $RecompDir
    if (-not $NoLiftOpt -and $env:HS_LIFT_OPT -ne "0") {
        $py = Get-Command python -ErrorAction SilentlyContinue
        if ($py) {
            $optDir = Join-Path $CacheDir "lift_opt\$TitleId"
            $passes = if ($env:HS_LIFT_OPT_PASSES) { $env:HS_LIFT_OPT_PASSES } else { "drain,so,cr,noalias,nan,tail" }
            Write-Host "windows build: lift_opt $RecompDir -> $optDir"
            & $py.Source -I (Join-Path $HsRoot "tools\lift_opt.py") $RecompDir $optDir --passes $passes -j 1
            if ($LASTEXITCODE -ne 0) { throw "lift_opt.py failed (exit $LASTEXITCODE)" }
            & $py.Source -I (Join-Path $HsRoot "tools\ppu_spin_wfe.py") $optDir
            $EffectiveRecomp = $optDir
        }
    }

    $needsConfigure = $ConfigureOnly -or -not (Test-Path (Join-Path $BuildDir "build.ninja"))
    if ($needsConfigure) {
        Write-Host "windows build: configuring $BuildDir"
        Write-Host "  toolkit $ToolkitDir"
        Write-Host "  lift    $EffectiveRecomp"
        Write-Host "  spu     $SpuDir"
        Write-Host "  vulkan  $Vulkan"

        $cmakeArgs = @(
            "-S", (Join-Path $HsRoot "windows"),
            "-B", $BuildDir,
            "-G", "Ninja",
            "-DCMAKE_C_COMPILER=clang-cl",
            "-DCMAKE_CXX_COMPILER=clang-cl",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DPS3RECOMP_DIR=$ToolkitDir",
            "-DRECOMP_DIR=$EffectiveRecomp",
            "-DSPU_DIR=$SpuDir",
            "-DHS_WINDOWS_VULKAN=$(if ($Vulkan) { 'ON' } else { 'OFF' })"
        )
        if ($GlslangSource)    { $cmakeArgs += "-DHS_GLSLANG_SOURCE=$GlslangSource" }
        if ($FfmpegIncludeDir) { $cmakeArgs += "-DHS_FFMPEG_INCLUDE_DIR=$FfmpegIncludeDir" }
        if ($env:VULKAN_SDK)   { $cmakeArgs += "-DCMAKE_PREFIX_PATH=$env:VULKAN_SDK" }

        & cmake @cmakeArgs
        if ($LASTEXITCODE -ne 0) { throw "cmake configure failed (exit $LASTEXITCODE)" }
        if ($ConfigureOnly) { exit 0 }
    }

    Push-Location $BuildDir
    try {
        & ninja build.ninja | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "ninja build.ninja failed" }

        $plan = & ninja -n $Target 2>&1
        $steps = ($plan | Where-Object { $_ -match '^\[' }).Count
        $chunks = ($plan | Select-String -Pattern 'ppu_recomp_[0-9]+\.cpp\.obj' -AllMatches |
            ForEach-Object { $_.Matches.Value } | Sort-Object -Unique).Count
        Write-Host "windows build: $Target, $steps steps, $chunks lifted chunks"
        if ($Check) { exit 0 }
        if ($chunks -gt 6 -and -not $AllowFull -and -not $env:BUILD_ALLOW_FULL) {
            Refuse "$chunks lifted chunks would compile; pass -AllowFull (or set BUILD_ALLOW_FULL=1)"
        }

        $logPath = Join-Path $CacheDir "windows-build-last.log"
        & ninja "-j$Jobs" $Target 2>&1 | Tee-Object -FilePath $logPath
        if ($LASTEXITCODE -ne 0) { throw "ninja build failed (exit $LASTEXITCODE); see $logPath" }
    } finally {
        Pop-Location
    }
} finally {
    Remove-Item -Recurse -Force $LockDir -ErrorAction SilentlyContinue
}
