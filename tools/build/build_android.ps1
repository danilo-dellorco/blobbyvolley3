<#
.SYNOPSIS
    Builds the Android app it.sixpain.blobby3 with Gradle (android/): Kotlin
    activity, SDL2 and PhysFS from source, libblobby.so for arm64-v8a,
    armeabi-v7a and x86_64, the assets from assets/.

.DESCRIPTION
    Release: dist/out/blobby3-<version>.apk, cheats off, signed with the
    keystore named in dist/config/signing.properties (storeFile, storePassword,
    keyAlias, keyPassword; without that file keystore/blobby-release.jks;
    BLOBBY_KEY_PASS overrides the passwords).
    --debug (or -Debug): the TEST app it.sixpain.blobby3.test ("Blobby TEST",
    red TEST band on the icon, the test cheats on) that installs next to the
    game: dist/out/blobby3-test.apk.
    -Install: adb install on every attached device.
    The version is read from VERSION.

.EXAMPLE
    ./tools/build/build_android.ps1 -Install
    ./tools/build/build_android.ps1 --debug -Install
#>
[CmdletBinding(PositionalBinding = $false)]
param(
    [switch]$Install,
    [Parameter(ValueFromRemainingArguments = $true)] [string[]]$Rest
)
$ErrorActionPreference = "Stop"
# -Debug is the PowerShell common parameter, --debug arrives in $Rest
$test = $PSBoundParameters.ContainsKey("Debug") -or ($Rest -contains "--debug")
$DebugPreference = "SilentlyContinue"
foreach ($a in $Rest) { if ($a -ne "--debug") { throw "unknown argument $a" } }
$root = Resolve-Path "$PSScriptRoot/../.."
$android = Join-Path $root "android"
$dist = Join-Path $root "dist/out"

if (-not (Test-Path "$root/engine/third_party/SDL2-src/CMakeLists.txt") -or
    -not (Test-Path "$root/engine/third_party/physfs-src/CMakeLists.txt") -or
    -not (Test-Path "$root/engine/third_party/boost/boost/version.hpp")) {
    & "$PSScriptRoot/fetch_deps.ps1"
}

$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA/Android/Sdk" }
# Windows here, Linux on CI (.github/workflows)
$gradlew = if ($IsWindows -or $env:OS -eq "Windows_NT") { "./gradlew.bat" } else { "./gradlew" }
$props = Join-Path $android "local.properties"
if (-not (Test-Path $props)) {
    "sdk.dir=" + ($sdk -replace '\\', '/' -replace ':', '\:') | Set-Content -Encoding ascii $props
}

$version = (Get-Content "$root/VERSION" -Raw).Trim()
if (-not $version) { throw "VERSION file is empty" }
$task = if ($test) { "assembleDebug" } else { "assembleRelease" }
Write-Host "==> gradle $task (version $version)" -ForegroundColor Cyan
Push-Location $android
try {
    # no stale APK from an earlier build can pass for this one
    Remove-Item -Force -ErrorAction SilentlyContinue "$android/app/build/outputs/apk/release/app-release.apk"
    & $gradlew $task --console=plain
    if ($LASTEXITCODE) { throw "gradle $task failed" }
}
finally { Pop-Location }

New-Item -ItemType Directory -Force $dist | Out-Null
if ($test) {
    $apk = "$android/app/build/outputs/apk/debug/app-debug.apk"
    $out = Join-Path $dist "blobby3-test.apk"
}
else {
    $apk = "$android/app/build/outputs/apk/release/app-release.apk"
    if (-not (Test-Path $apk)) { throw "no signed release APK: check storeFile and storePassword in dist/config/signing.properties (or set BLOBBY_KEY_PASS)" }
    $out = Join-Path $dist "blobby3-$version.apk"
}
Copy-Item $apk $out -Force
Write-Host "Built $out" -ForegroundColor Green

if ($Install) {
    $devices = & adb devices -l | Select-Object -Skip 1 | Where-Object { $_.Trim() -ne "" } |
        ForEach-Object { if ($_ -match '^(\S+)\s+device\b') { $matches[1] } }
    if (-not $devices) { throw "no adb device attached" }
    foreach ($serial in $devices) {
        Write-Host "==> adb install -s $serial" -ForegroundColor Cyan
        & adb -s $serial install -r $out
        if ($LASTEXITCODE) { throw "adb install failed on $serial" }
    }
}
