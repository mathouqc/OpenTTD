<#
.SYNOPSIS
    Build the mobile-ui fork of OpenTTD as an Android APK.

.DESCRIPTION
    1. Cross-compiles OpenTTD to libmain.so for one ABI with the Android NDK,
       getting its libraries (SDL2, zlib, ...) from vcpkg. The string and
       settings generators come from the Windows build in ..\..\build, so build
       that first.
    2. Gathers what the app needs: libmain.so and libSDL2.so as native
       libraries; the language files, base set descriptions and OpenGFX as
       assets, which the app unpacks on first start.
    3. Builds the APK with Gradle.

    Build folders are ..\..\build-android-<abi> (git-ignored). The APK ends up
    in app\build\outputs\apk\debug\.

.EXAMPLE
    .\build-android.ps1                    # x86_64, for the emulator
    .\build-android.ps1 -Abi arm64-v8a     # for a phone
    .\build-android.ps1 -Abi arm64-v8a -Install   # and install over USB
    .\build-android.ps1 -LaunchArgs        # accept test arguments from adb (see README)
#>
[CmdletBinding()]
param(
    [ValidateSet('x86_64', 'arm64-v8a')] [string] $Abi = 'x86_64',
    [ValidateSet('RelWithDebInfo', 'Release', 'Debug')] [string] $Config = 'RelWithDebInfo',
    [switch] $SkipNative,
    [switch] $SkipApk,
    [switch] $Install,
    [switch] $LaunchArgs    # let `adb shell am start ... -e args "..."` pass game arguments
)
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$hostBuild = Join-Path $root 'build'
$buildDir = Join-Path $root "build-android-$Abi"
$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
$ndk = Get-ChildItem (Join-Path $sdk 'ndk') -Directory | Sort-Object { [version]$_.Name } | Select-Object -Last 1
if (-not $ndk) { throw "No NDK found in $sdk\ndk; install one with the Android Studio SDK manager." }
$vcpkgRoot = @($env:VCPKG_ROOT, [Environment]::GetEnvironmentVariable('VCPKG_ROOT', 'User')) | Where-Object { $_ } | Select-Object -First 1
if (-not $vcpkgRoot) { throw 'VCPKG_ROOT is not set.' }
$triplet = @{ 'x86_64' = 'x64-android'; 'arm64-v8a' = 'arm64-android' }[$Abi]
$minSdk = 30   # must match VCPKG_CMAKE_SYSTEM_VERSION in vcpkg\triplets

foreach ($tool in 'strgen', 'settingsgen') {
    if (-not (Test-Path (Join-Path $hostBuild "$tool.cmake"))) {
        throw "$hostBuild has no $tool.cmake: build the Windows version first."
    }
}

function Invoke-Checked([string] $what, [scriptblock] $cmd) {
    Write-Host "== $what" -ForegroundColor Cyan
    & $cmd
    if ($LASTEXITCODE) { throw "$what failed (exit $LASTEXITCODE)" }
}

# 1. Native library
if (-not $SkipNative) {
    $env:ANDROID_NDK_HOME = $ndk.FullName   # read by vcpkg's Android toolchain
    Invoke-Checked "configure $Abi" {
        cmake -S $root -B $buildDir -G Ninja `
            "-DCMAKE_BUILD_TYPE=$Config" `
            "-DCMAKE_TOOLCHAIN_FILE=$vcpkgRoot\scripts\buildsystems\vcpkg.cmake" `
            "-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE=$($ndk.FullName)\build\cmake\android.toolchain.cmake" `
            "-DVCPKG_TARGET_TRIPLET=$triplet" `
            "-DVCPKG_MANIFEST_DIR=$PSScriptRoot\vcpkg" `
            "-DVCPKG_OVERLAY_TRIPLETS=$PSScriptRoot\vcpkg\triplets" `
            "-DANDROID_ABI=$Abi" `
            "-DANDROID_STL=c++_shared" `
            "-DANDROID_PLATFORM=android-$minSdk" `
            "-DHOST_BINARY_DIR=$hostBuild"
    }
    Invoke-Checked "build $Abi" { cmake --build $buildDir --target openttd }
}

# 2. Gather native libraries and game data for Gradle
$gen = Join-Path $PSScriptRoot 'app\build\generated-openttd'
$libs = Join-Path $gen "jniLibs\$Abi"
$assets = Join-Path $gen 'assets\openttd'
Remove-Item $gen -Recurse -Force -ErrorAction Ignore
New-Item -ItemType Directory -Force $libs, $assets | Out-Null

Copy-Item (Join-Path $buildDir 'libmain.so') $libs
$sdl = Get-ChildItem (Join-Path $buildDir "vcpkg_installed\$triplet") -Recurse -Filter 'libSDL2*.so' |
    Where-Object { $_.FullName -notmatch '\\debug\\' } | Select-Object -First 1
if (-not $sdl) { throw 'libSDL2.so not found in vcpkg_installed.' }
Copy-Item $sdl.FullName (Join-Path $libs 'libSDL2.so')
# vcpkg builds SDL2 against the shared C++ runtime, so the game uses it too and the APK ships it.
$ndkTriple = @{ 'x86_64' = 'x86_64-linux-android'; 'arm64-v8a' = 'aarch64-linux-android' }[$Abi]
Copy-Item "$($ndk.FullName)\toolchains\llvm\prebuilt\windows-x86_64\sysroot\usr\lib\$ndkTriple\libc++_shared.so" $libs

New-Item -ItemType Directory -Force "$assets\lang", "$assets\baseset" | Out-Null
Copy-Item "$buildDir\lang\*.lng" "$assets\lang"
Copy-Item "$buildDir\baseset\*" "$assets\baseset" -Recurse
# Free base sets (the original TTD files can't be shipped): the newest OpenGFX
# (graphics, required) and OpenSFX (sound) from the Windows build folder or from
# what the game downloaded into Documents\OpenTTD. Music is left out: Android
# has no MIDI player for OpenMSX.
$setDirs = @("$hostBuild\baseset", (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'OpenTTD\content_download\baseset'))
foreach ($set in 'OpenGFX', 'OpenSFX') {
    $tar = Get-ChildItem $setDirs -Filter "*$set-*.tar" -ErrorAction Ignore |
        Sort-Object { [version]($_.BaseName -replace '^.*-(\d+(\.\d+)+)$', '$1') } | Select-Object -Last 1
    if ($tar) { Copy-Item $tar.FullName "$assets\baseset\$($tar.Name -replace '^[0-9a-f]{8}-', '')"; Write-Host "base set: $($tar.Name)" }
    elseif ($set -eq 'OpenGFX') { throw "No OpenGFX found in $($setDirs -join ' or ')." }
}

# 3. APK (debug-signed, which is enough to install on your own device)
if ($SkipApk) { return }
$javaHome = Join-Path $env:USERPROFILE 'scoop\apps\openjdk17\current'
if (Test-Path $javaHome) { $env:JAVA_HOME = $javaHome }
$env:ANDROID_HOME = $sdk
Push-Location $PSScriptRoot
try {
    Invoke-Checked 'gradle' { & .\gradlew.bat --console=plain assembleDebug "-PopenttdAbi=$Abi" "-PopenttdNdk=$($ndk.Name)" "-PopenttdLaunchArgs=$($LaunchArgs.IsPresent.ToString().ToLower())" }
} finally { Pop-Location }
$apk = Get-ChildItem (Join-Path $PSScriptRoot 'app\build\outputs\apk\debug') -Filter '*.apk' | Select-Object -First 1
Write-Host "APK: $($apk.FullName)"

if ($Install) {
    Invoke-Checked 'install' { & (Join-Path $sdk 'platform-tools\adb.exe') install -r $apk.FullName }
}
