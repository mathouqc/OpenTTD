#Requires -Version 7
# PowerShell 7 (pwsh) only: Windows PowerShell 5.1 writes UTF-8 files with a
# byte order mark, which OpenTTD's config reader does not skip.
<#
.SYNOPSIS
    Preview the mobile-ui fork of OpenTTD at phone and desktop sizes.

.DESCRIPTION
    Screenshot mode (default) starts a fresh game on a fixed map for each preset
    and mobile-UI state, saves a screenshot of the whole game window, then closes
    the game. Use it to compare before and after a change.

    Play mode opens one phone- or desktop-sized window to play in. Each preset
    keeps its own config, so settings you change there are remembered, and your
    normal OpenTTD config is never touched.

    Configs are kept in the build folder (git-ignored); screenshots go to
    fork/screenshots/<date-time>/ (also git-ignored). Because the preview
    uses its own config, the game treats the build folder as its personal
    folder: saves made in play mode go to build\save, not Documents\OpenTTD.
    Graphics, sound and music sets in Documents\OpenTTD are still found.

.EXAMPLE
    .\openttd-preview.ps1                         # screenshots: phone + desktop, mobile UI off + on
    .\openttd-preview.ps1 -Preset phone -MobileUI on
    .\openttd-preview.ps1 -Mode play -Preset phone
    .\openttd-preview.ps1 -Resolution 2400x1080 -Scale 225   # match a specific phone
    .\openttd-preview.ps1 -Preset phone -MobileUI on -Save src\mobile\regression\test.sav `
        -Commands 'mobile_action company 0', 'mobile_action select 1'   # console commands before the screenshot
#>
[CmdletBinding()]
param(
    [ValidateSet('screenshot', 'play')] [string] $Mode = 'screenshot',
    [ValidateSet('phone', 'desktop', 'all')] [string] $Preset = 'all',
    [ValidateSet('off', 'on', 'both')] [string] $MobileUI = 'both',
    [string] $Resolution,           # overrides the preset, e.g. 2400x1080
    [int] $Scale,                   # interface scale in percent, overrides the preset
    [int] $Seed = 12345,            # map seed, fixed so screenshots are comparable
    [string] $Save,                 # optional savegame to load instead of a new map
    [string] $BuildDir = (Join-Path $PSScriptRoot '..\..\build'),
    [string] $Config = 'RelWithDebInfo',
    [int] $TimeoutSec = 90,
    [string[]] $Commands = @()      # console commands to run before each screenshot
)
$ErrorActionPreference = 'Stop'

# A phone held sideways, simulated at a size that fits a PC monitor:
# 1600x720 at 150% looks like a 20:9 phone (2400x1080) at 225%.
$presets = [ordered]@{
    phone   = @{ Resolution = '1600x720';  Scale = 150 }
    desktop = @{ Resolution = '1920x1080'; Scale = 100 }
}

$BuildDir = (Resolve-Path $BuildDir).Path
$exe = Join-Path $BuildDir "$Config\openttd.exe"
if (-not (Test-Path $exe)) { throw "OpenTTD not built: $exe not found." }
if (-not (Get-ChildItem (Join-Path $BuildDir 'baseset') -Filter '*.tar' -ErrorAction Ignore | Where-Object Name -like 'opengfx*')) {
    Write-Warning "No OpenGFX in $BuildDir\baseset; the game may stop at the 'missing graphics' screen."
}

$names = if ($Preset -eq 'all') { @($presets.Keys) } else { @($Preset) }
$uiStates = switch ($MobileUI) { 'both' { @($false, $true) } 'on' { @($true) } 'off' { @($false) } }
if ($Mode -eq 'play') { $names = @($names[0]); $uiStates = @($uiStates[-1]) }

function Write-PreviewConfig([string] $path, [int] $scale, [bool] $mobile, [bool] $overwrite) {
    if ((Test-Path $path) -and -not $overwrite) { return }
    @(
        '[misc]'
        "gui_scale = $scale"
        ''
        '[gui]'
        "mobile_ui = $($mobile.ToString().ToLower())"
    ) | Set-Content -Path $path -Encoding utf8
}

function Get-Size([string] $name) {
    $res = if ($Resolution) { $Resolution } else { $presets[$name].Resolution }
    $scl = if ($Scale) { $Scale } else { $presets[$name].Scale }
    return $res, $scl
}

$gameArgs = if ($Save) { @('-g', (Resolve-Path $Save).Path) } else { @('-g', '-G', "$Seed") }

if ($Mode -eq 'play') {
    $name = $names[0]
    $res, $scl = Get-Size $name
    $cfg = Join-Path $BuildDir "preview_play_$name.cfg"
    Write-PreviewConfig $cfg $scl $uiStates[0] $false
    Write-Host "Starting OpenTTD ($name, $res, config $cfg)"
    Start-Process -FilePath $exe -WorkingDirectory $BuildDir -ArgumentList (@('-c', "`"$cfg`"", '-r', $res) + $gameArgs)
    return
}

# Screenshot mode: game_start.scr runs once the game has started.
$scriptDir = Join-Path $BuildDir 'scripts'
$startScript = Join-Path $scriptDir 'game_start.scr'
if (Test-Path $startScript) { throw "$startScript already exists; not overwriting it." }
$createdScriptDir = -not (Test-Path $scriptDir)
New-Item -ItemType Directory -Force $scriptDir | Out-Null

# With -c, OpenTTD uses the config's folder as its personal folder, so
# screenshots (and saves made in play mode) land in the build folder.
$shotDir = Join-Path $BuildDir 'screenshot'
$outDir = Join-Path $PSScriptRoot ("..\screenshots\" + (Get-Date -Format 'yyyy-MM-dd_HHmmss'))
New-Item -ItemType Directory -Force $outDir | Out-Null
$outDir = (Resolve-Path $outDir).Path
$failed = 0

try {
    foreach ($name in $names) {
        foreach ($mobile in $uiStates) {
            $res, $scl = Get-Size $name
            $tag = "${name}_${res}_ui-$(if ($mobile) { 'mobile' } else { 'classic' })"
            $cfg = Join-Path $BuildDir "preview_shot_$name.cfg"
            Write-PreviewConfig $cfg $scl $mobile $true
            @($Commands) + "screenshot viewport no_con $tag" | Set-Content -Path $startScript -Encoding ascii

            $target = Join-Path $shotDir "$tag.png"
            Remove-Item $target -ErrorAction Ignore
            $p = Start-Process -FilePath $exe -WorkingDirectory $BuildDir -PassThru `
                -ArgumentList (@('-c', "`"$cfg`"", '-r', $res, '-snull', '-mnull') + $gameArgs)
            try {
                $deadline = (Get-Date).AddSeconds($TimeoutSec)
                $lastSize = -1
                while ((Get-Date) -lt $deadline -and -not $p.HasExited) {
                    Start-Sleep -Milliseconds 500
                    $f = Get-Item $target -ErrorAction Ignore
                    if ($f -and $f.Length -gt 0 -and $f.Length -eq $lastSize) { break }
                    $lastSize = if ($f) { $f.Length } else { -1 }
                }
            } finally {
                if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; $p.WaitForExit() }
            }

            if (Test-Path $target) {
                Move-Item $target (Join-Path $outDir "$tag.png") -Force
                Write-Host "captured  $tag"
            } else {
                $failed++
                Write-Warning "no screenshot for $tag (timeout $TimeoutSec s or the game exited early)"
            }
        }
    }
} finally {
    Remove-Item $startScript -ErrorAction Ignore
    if ($createdScriptDir) { Remove-Item $scriptDir -ErrorAction Ignore }
}

Write-Host "Screenshots: $outDir"
if ($failed) { exit 1 }
