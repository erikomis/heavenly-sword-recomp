<#
.SYNOPSIS
    Run the Windows native build of Heavenly Sword (Vulkan by default, or D3D12).

.EXAMPLE
    .\tools\windows\run.ps1
    .\tools\windows\run.ps1 -Renderer d3d12
    .\tools\windows\run.ps1 -Fullscreen -ResScale 2 -Aniso 16
    .\tools\windows\run.ps1 -Tearing -Vsync:$false
#>
[CmdletBinding()]
param(
    [ValidateSet("vulkan", "d3d12")]
    [string]$Renderer = "vulkan",
    [switch]$Fullscreen,
    [string]$ResScale = "",
    [string]$Aspect = "",
    [int]$Aniso = 0,
    [string]$AA = "",
    [bool]$Vsync = $false,
    [switch]$Tearing,
    [switch]$HighPerf,
    [string]$BuildDir = "",
    [string]$EbootPath = "",
    [string]$DiscRoot = ""
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$HsRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
if (-not $BuildDir) {
    $BuildDir = if ($env:HS_WINDOWS_BUILD) { $env:HS_WINDOWS_BUILD } else { Join-Path $HsRoot "build\windows-x64" }
}
if (-not $EbootPath) {
    $EbootPath = if ($env:HS_EBOOT) { $env:HS_EBOOT } else { Join-Path $HsRoot "game\EBOOT.elf" }
}

$Exe = Join-Path $BuildDir "port\HeavenlySwordRecomp.exe"
if (-not (Test-Path $Exe)) {
    $Exe = Join-Path $BuildDir "HeavenlySwordRecomp.exe"
}
if (-not (Test-Path $Exe)) {
    Write-Error "run: executable not found under '$BuildDir'. Build first with .\tools\windows\build.ps1"
    exit 1
}
if (-not (Test-Path $EbootPath)) {
    Write-Error "run: EBOOT.elf not found at '$EbootPath'"
    exit 1
}

$env:HS_ROOT = $HsRoot
$env:PS3_RENDERER = $Renderer
if ($DiscRoot) { $env:PS3_VFS_ROOT = $DiscRoot }
elseif (-not $env:PS3_VFS_ROOT -and (Test-Path (Join-Path $HsRoot "rpcs3\dev_hdd0\disc\BCUS98132\PS3_GAME"))) {
    $env:PS3_VFS_ROOT = Join-Path $HsRoot "rpcs3\dev_hdd0\disc\BCUS98132"
}

if ($Fullscreen) {
    $env:PS3RECOMP_FULLSCREEN = "1"
    $env:PS3_WINDOW_MODE = "fullscreen"
}
if ($ResScale) { $env:PS3_RES_SCALE = $ResScale }
if ($Aspect)   { $env:PS3_ASPECT = $Aspect }
if ($Aniso -gt 0) { $env:PS3_ANISO = "$Aniso" }
if ($AA)       { $env:PS3_AA = $AA }
$env:PS3_VSYNC = if ($Vsync) { "1" } else { "0" }
if ($Tearing)  { $env:PS3RECOMP_VK_TEARING = "1" }
if ($HighPerf) { $env:HS_WINDOWS_HIGH_PERF = "1" }

Write-Host "[windows] launching $Exe (renderer=$Renderer)"
& $Exe $EbootPath
exit $LASTEXITCODE
