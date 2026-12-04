<#
.SYNOPSIS
    Bot vs bot matches on an Android device or emulator (blobby-matchbench),
    then the logs come back to bench/<name>/ and are analysed.

.DESCRIPTION
    1. (-Build, or when the binary is missing) builds blobby-matchbench for the
       device's ABI in engine/build-bench-<abi> (NDK 28.2, SDL2 and PhysFS from
       the sources of tools/build/fetch_deps.ps1)
    2. pushes the binary, libSDL2.so and the game data the bots need
       (api.lua, bot_api.lua, rules_api.lua, rules/, scripts/) to
       /data/local/tmp/bv
    3. runs it with the given arguments (see the top of engine/src/matchbench.cpp)
    4. pulls the logs (JSON lines + text per match) to bench/<name>/ and runs
       tools/bench/analyze.py on them

.EXAMPLE
    ./tools/bench/run_bench.ps1 -Build -Name director -BenchArgs "--story 16 --left hyp014:100 --lpowers random --serve --matches 10"
    ./tools/bench/run_bench.ps1 -Name deep -BenchArgs "--story 16 --serve --server L --lock 0.85 --deep --matches 6"
#>
[CmdletBinding(PositionalBinding = $false)]
param(
    [string]$Name = "bench",
    [string]$BenchArgs = "--matches 4",
    [string]$Device,
    [switch]$Build
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$adbArgs = if ($Device) { @("-s", $Device) } else { @() }
function Invoke-Adb { & adb @adbArgs @args; if ($LASTEXITCODE) { throw "adb $args failed" } }

$abi = (& adb @adbArgs shell getprop ro.product.cpu.abi | Out-String).Trim()
if ($LASTEXITCODE -or -not $abi) { throw "no adb device attached" }
$buildDir = Join-Path $root "engine/build-bench-$abi"
$bin = Join-Path $buildDir "src/blobby-matchbench"
if ($Build -or -not (Test-Path $bin)) {
    if (-not (Test-Path "$root/engine/third_party/SDL2-src/CMakeLists.txt")) { & "$root/tools/build/fetch_deps.ps1" }
    $sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA/Android/Sdk" }
    $ndk = "$sdk/ndk/28.2.13676358"
    $cmakeBin = "$sdk/cmake/3.22.1/bin"
    if (-not (Test-Path "$buildDir/build.ninja")) {
        & "$cmakeBin/cmake.exe" -G Ninja -S "$root/engine" -B $buildDir `
            "-DCMAKE_MAKE_PROGRAM=$cmakeBin/ninja.exe" `
            "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" `
            "-DANDROID_ABI=$abi" -DANDROID_PLATFORM=android-21 -DANDROID_STL=c++_static `
            -DCMAKE_BUILD_TYPE=Release
        if ($LASTEXITCODE) { throw "cmake configure failed" }
    }
    & "$cmakeBin/cmake.exe" --build $buildDir --target blobby-matchbench
    if ($LASTEXITCODE) { throw "build failed" }
}

$dev = "/data/local/tmp/bv"
$assets = Join-Path $root "assets"
Write-Host "==> push to $dev" -ForegroundColor Cyan
Invoke-Adb shell "mkdir -p $dev/data $dev/out/$Name && rm -f $dev/out/$Name/*"
Invoke-Adb push $bin "$dev/blobby-matchbench" | Out-Null
Invoke-Adb push (Join-Path $buildDir "SDL2/libSDL2.so") "$dev/libSDL2.so" | Out-Null
foreach ($f in "api.lua", "bot_api.lua", "rules_api.lua") { Invoke-Adb push (Join-Path $assets $f) "$dev/data/$f" | Out-Null }
foreach ($d in "rules", "scripts") { Invoke-Adb push (Join-Path $assets $d) "$dev/data/" | Out-Null }
Invoke-Adb shell "chmod 755 $dev/blobby-matchbench"

Write-Host "==> blobby-matchbench $BenchArgs" -ForegroundColor Cyan
& adb @adbArgs shell "cd $dev && LD_LIBRARY_PATH=$dev ./blobby-matchbench --data $dev/data --out $dev/out/$Name --name $Name $BenchArgs"
$code = $LASTEXITCODE

$local = Join-Path $root "bench/$Name"
New-Item -ItemType Directory -Force $local | Out-Null
Remove-Item "$local/*" -ErrorAction SilentlyContinue
Invoke-Adb pull "$dev/out/$Name/." $local | Out-Null
Write-Host "==> logs in $local" -ForegroundColor Green
python -I (Join-Path $PSScriptRoot "analyze.py") $local
if ($code -eq 1) { Write-Host "anomalies found: see the logs" -ForegroundColor Yellow }
