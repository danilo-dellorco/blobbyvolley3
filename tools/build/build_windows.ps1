<#
.SYNOPSIS
    Builds blobby.exe (the game) and blobby-server.exe for Windows x64 from
    engine/ with MSVC, and lays them out ready to run in
    dist/out/blobby-windows-<version>/ (the DLLs next to them, the assets in data/).

.DESCRIPTION
    Needs Visual Studio 2022 or later with "Desktop development with C++"
    (found with vswhere, Insiders included): its MSVC, CMake and vcpkg.
    SDL2, PhysFS and zlib come from vcpkg (engine/vcpkg.json, installed in the
    build folder on the first configure); Boost from engine/third_party
    (tools/build/fetch_deps.ps1), Lua and tinyxml2 are vendored.
    The version is read from VERSION, as on Android and Linux.

    --debug (or -Debug): the test cheats on (story +1, unlock story), in
    engine/build-windows-debug and dist/blobby-windows-<version>-debug.
    -Package: also dist/out/blobby-windows-<version>.zip.
    -Run: starts the game once built.

.EXAMPLE
    ./tools/build/build_windows.ps1 -Run
    ./tools/build/build_windows.ps1 -Package
#>
[CmdletBinding(PositionalBinding = $false)]
param(
    [switch]$Package,
    [switch]$Run,
    [Parameter(ValueFromRemainingArguments = $true)] [string[]]$Rest
)
$ErrorActionPreference = "Stop"
# -Debug is the PowerShell common parameter, --debug arrives in $Rest
$cheats = $PSBoundParameters.ContainsKey("Debug") -or ($Rest -contains "--debug")
$DebugPreference = "SilentlyContinue"
foreach ($a in $Rest) { if ($a -ne "--debug") { throw "unknown argument $a" } }
$root = (Resolve-Path "$PSScriptRoot/../..").Path

# --- Visual Studio: MSVC, its CMake and its vcpkg ------------------------------
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "Visual Studio not found (no vswhere.exe)" }
$vs = & $vswhere -latest -prerelease -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json | ConvertFrom-Json
if (-not $vs) { throw "no Visual Studio with the C++ tools (Desktop development with C++)" }
$vsPath = $vs[0].installationPath
$vsMajor = [int]($vs[0].installationVersion.Split(".")[0])
$generator = switch ($vsMajor) {
    17 { "Visual Studio 17 2022" }
    18 { "Visual Studio 18 2026" }
    default { throw "unknown Visual Studio version $($vs[0].installationVersion)" }
}
$cmake = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmake)) { $cmake = (Get-Command cmake -ErrorAction Stop).Source }
$vcpkgRoot = if ($env:VCPKG_ROOT -and (Test-Path "$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake")) {
    $env:VCPKG_ROOT
} else { Join-Path $vsPath "VC\vcpkg" }
$toolchain = Join-Path $vcpkgRoot "scripts\buildsystems\vcpkg.cmake"
if (-not (Test-Path $toolchain)) { throw "vcpkg not found: install the vcpkg component of Visual Studio or set VCPKG_ROOT" }

if (-not (Test-Path "$root/engine/third_party/boost/boost/version.hpp")) {
    & "$PSScriptRoot/fetch_deps.ps1"
}

# the version shown in the game: shared across Android, Windows and Linux
$version = (Get-Content "$root/VERSION" -Raw).Trim()
if (-not $version) { throw "VERSION file is empty" }

$suffix = if ($cheats) { "-debug" } else { "" }
$build = Join-Path $root "engine/build-windows$suffix"
$onoff = if ($cheats) { "ON" } else { "OFF" }

Write-Host "==> configure ($build, $generator, version $version, cheats $onoff)" -ForegroundColor Cyan
& $cmake -S "$root/engine" -B $build -G $generator -A x64 `
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain" -DVCPKG_TARGET_TRIPLET=x64-windows `
    -DVCPKG_INSTALL_OPTIONS=--no-print-usage `
    "-DBLOBBY_CHEATS=$onoff" "-DBLOBBY3_VERSION_NAME=$version" -Wno-dev
if ($LASTEXITCODE -ne 0) { throw "configure failed" }

Write-Host "==> build" -ForegroundColor Cyan
& $cmake --build $build --config Release --target blobby blobby-server --parallel -- /nologo /v:m
if ($LASTEXITCODE -ne 0) { throw "build failed" }

# --- the folder to run (and to zip): executables, DLLs, data/ ----------------
$name = "blobby-windows-$version$suffix"
$out = Join-Path $root "dist/out/$name"
Write-Host "==> $out" -ForegroundColor Cyan
$running = Get-Process blobby, blobby-server -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($out, [System.StringComparison]::OrdinalIgnoreCase) }
if ($running) { throw "close the game (or the server) running from $out first: its files are in use" }
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force "$out/data" | Out-Null
# vcpkg copies SDL2.dll, physfs.dll and the zlib DLL next to the executables;
# only the game and the server go out (not the test tools built in the same folder)
Copy-Item "$build/src/Release/blobby.exe", "$build/src/Release/blobby-server.exe", "$build/src/Release/*.dll" $out
# the MSVC runtime app-local (msvcp140, vcruntime140, vcruntime140_1), so the
# zip runs without the Visual C++ Redistributable; the UCRT is part of Windows 10+
$crt = Get-ChildItem "$vsPath\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory |
    Where-Object { $_.Parent.Parent.Name -match '^\d+(\.\d+)+$' } |
    Sort-Object { [version]$_.Parent.Parent.Name } | Select-Object -Last 1
if (-not $crt) { throw "MSVC runtime not found in $vsPath\VC\Redist\MSVC" }
Copy-Item "$($crt.FullName)\msvcp140.dll", "$($crt.FullName)\vcruntime140.dll", "$($crt.FullName)\vcruntime140_1.dll" $out
Copy-Item -Recurse "$root/assets/*" "$out/data"
Copy-Item "$root/engine/COPYING" "$out/COPYING.txt"

if ($Package) {
    $zip = Join-Path $root "dist/out/$name.zip"
    if (Test-Path $zip) { Remove-Item -Force $zip }
    Compress-Archive -Path $out -DestinationPath $zip
    Write-Host "==> $zip" -ForegroundColor Green
}

if ($Run) {
    Start-Process -FilePath "$out/blobby.exe" -WorkingDirectory $out
}
Write-Host "==> done" -ForegroundColor Green
