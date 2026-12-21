<#
.SYNOPSIS
    Profile-guided optimization of the Windows build, in three steps.

.DESCRIPTION
    generate  build the instrumented game in build\windows-x64-pgogen
    merge     after playing with it: merge cache\pgo\raw\*.profraw into
              cache\pgo\hs.profdata
    use       build the normal game (build\windows-x64) with that profile

    The instrumented game counts every branch, so it is slower and reaches a
    scene later. A profile records what the run did: play the scenes that
    should be fast, and stay in them at least 15 s (the counters are written
    that often). Merging takes every run in cache\pgo\raw; remove the folder
    to start over, and do so after a new lift, whose code the old profile no
    longer matches.

    "use" stays until the next configure:
    `tools\windows\build.ps1 -ConfigureOnly` goes back to the plain build.

    The profile describes game code: cache\ is never committed.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet("generate", "merge", "use")]
    [string]$Step,
    [int]$Jobs = 2
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$HsRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$Prof = Join-Path $HsRoot "cache\pgo"
$Data = Join-Path $Prof "hs.profdata"
$Build = Join-Path $PSScriptRoot "build.ps1"

function Invoke-Build([hashtable]$Opt) {
    & $Build @Opt -ConfigureOnly
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $Build @Opt -AllowFull -Jobs $Jobs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

switch ($Step) {
    "generate" {
        $dir = Join-Path $HsRoot "build\windows-x64-pgogen"
        Invoke-Build @{ BuildDir = $dir; Pgo = "generate" }
        Write-Host "pgo: play with $dir\port\HeavenlySwordRecomp.exe, then: pgo.ps1 merge"
    }
    "merge" {
        $raw = @(Get-ChildItem (Join-Path $Prof "raw\*.profraw") -ErrorAction SilentlyContinue)
        if (-not $raw) { Write-Error "pgo: no .profraw in $Prof\raw (pgo.ps1 generate, then play)"; exit 1 }
        & llvm-profdata merge -o $Data $raw.FullName
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        Write-Host "pgo: $Data from $($raw.Count) run(s)"
    }
    "use" {
        if (-not (Test-Path $Data)) { Write-Error "pgo: no $Data (pgo.ps1 merge)"; exit 1 }
        Invoke-Build @{ Pgo = "use"; PgoProfile = $Data }
    }
}
