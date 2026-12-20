<#
.SYNOPSIS
    Check prerequisites for building the separate Windows Vulkan port.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Continue"

function Check-Tool([string]$Name, [string]$InstallHint) {
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) {
        Write-Host "[OK]      $Name -> $($cmd.Source)" -ForegroundColor Green
    } else {
        Write-Host "[MISSING] $Name -- $InstallHint" -ForegroundColor Yellow
    }
}

Write-Host "=== Heavenly Sword Windows (Vulkan) dependency check ==="
Check-Tool "clang-cl" "Install LLVM (winget install LLVM.LLVM) and run from a Visual Studio x64 Native Tools prompt"
Check-Tool "cmake"    "Install CMake 3.20+ (winget install Kitware.CMake)"
Check-Tool "ninja"    "Install Ninja (winget install Ninja-build.Ninja)"
Check-Tool "python"   "Install Python 3.10+ (winget install Python.Python.3.12)"

if ($env:VULKAN_SDK -and (Test-Path (Join-Path $env:VULKAN_SDK "Include\vulkan\vulkan.h"))) {
    Write-Host "[OK]      VULKAN_SDK -> $env:VULKAN_SDK" -ForegroundColor Green
    $glslangCfg = Get-ChildItem -Path $env:VULKAN_SDK -Recurse -Filter "glslang-config.cmake" -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($glslangCfg) {
        Write-Host "[OK]      glslang CMake config -> $($glslangCfg.FullName)" -ForegroundColor Green
    } else {
        Write-Host "[INFO]    glslang CMake config not found in VULKAN_SDK; pass -GlslangSource <dir> to build glslang+SPIRV-Tools in-tree" -ForegroundColor Cyan
    }
} else {
    Write-Host "[MISSING] VULKAN_SDK -- Install LunarG Vulkan SDK (https://vulkan.lunarg.com/sdk/home#windows)" -ForegroundColor Yellow
}

$vkDll = Join-Path $env:SystemRoot "System32\vulkan-1.dll"
if (Test-Path $vkDll) {
    Write-Host "[OK]      vulkan-1.dll -> $vkDll" -ForegroundColor Green
} else {
    Write-Host "[MISSING] vulkan-1.dll -- Update GPU drivers (NVIDIA/AMD/Intel) or install Vulkan Runtime" -ForegroundColor Yellow
}
