#Requires -Version 7
<#
.SYNOPSIS
    Make src/mobile/regression/test.sav, the save the mobile_actions test runs on.

.DESCRIPTION
    Starts a new game headless on a small fixed map, starts an idle AI to get
    a company (idle_ai), lets the setup game script (setup_gs) build a bus line
    for that company, and keeps the save
    the game writes when it exits. Only needed again if the save stops loading
    or the test needs a different situation; then update result.txt too.

.EXAMPLE
    .\make_test_save.ps1                     # uses ..\..\..\build
#>
param(
    [string] $BuildDir = (Join-Path $PSScriptRoot '..\..\..\build'),
    [int] $Ticks = 2000
)
$ErrorActionPreference = 'Stop'
$BuildDir = (Resolve-Path $BuildDir).Path

# The game finds its base sets next to the executable, so run a copy from the build folder.
# Prefer an optimised build; a Debug one makes the setup slow.
$exe = 'RelWithDebInfo', 'Release', 'Debug', '.' |
    ForEach-Object { Join-Path $BuildDir $_ 'openttd.exe' } |
    Where-Object { Test-Path $_ } |
    Select-Object -First 1 |
    Get-Item
if (-not $exe) { throw "No openttd.exe in $BuildDir (or its RelWithDebInfo, Release or Debug folder). Build the game first." }
$copy = Join-Path $BuildDir 'mobile_actions_setup.exe'
Copy-Item $exe.FullName $copy -Force

$work = Join-Path $BuildDir 'mobile_actions_setup'
Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$work\game", "$work\ai", "$work\scripts" | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'setup_gs') "$work\game\MobileActionsSetup" -Recurse
Copy-Item (Join-Path $PSScriptRoot 'idle_ai') "$work\ai\MobileIdleAI" -Recurse
# A headless game makes no company for the player, so start an AI that does
# nothing to get company 0, which owns the buses. Loading the save later starts
# a new company 1 for the player; the test switches to company 0 with
# 'mobile_action company 0'. (The scripts are not found then, so a dummy AI
# takes over company 0; the test runs only one tick, so it does nothing.)
'start_ai MobileIdleAI' | Set-Content "$work\scripts\game_start.scr"
@'
[misc]
language = english.lng
[gui]
autosave = off
autosave_on_exit = true
[game_creation]
map_x = 6
map_y = 6
town_name = english
landscape = temperate
starting_year = 1960
[difficulty]
number_towns = 1
number_industries = 0
[game_scripts]
MobileActionsSetup =
'@ | Set-Content "$work\setup.cfg"

Push-Location $BuildDir
try {
    & $copy -x -c "$work\setup.cfg" -g -G 1 -snull -mnull "-vnull:ticks=$Ticks" | Out-Null
} finally {
    Pop-Location
    Remove-Item $copy -ErrorAction SilentlyContinue
}

$save = "$work\save\autosave\exit.sav"
if (-not (Test-Path $save)) { throw "The game did not write $save" }
Copy-Item $save (Join-Path $PSScriptRoot 'test.sav') -Force
Write-Host "Wrote $(Join-Path $PSScriptRoot 'test.sav')"
