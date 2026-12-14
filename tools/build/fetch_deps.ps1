<#
.SYNOPSIS
    Downloads the dependencies needed to build engine/ into engine/third_party
    (git-ignored).

    - Boost 1.83 (header-only use)
    - the full SDL 2.28.3 and PhysFS 3.2.0 sources (SDL2-src, physfs-src):
      the Gradle app in android/ builds both per ABI, and takes SDL's Java
      side (SDLActivity) from the same tree
#>
$ErrorActionPreference = "Stop"
$root = Resolve-Path "$PSScriptRoot/../.."
$tp = Join-Path $root "engine/third_party"
$tmp = Join-Path ([IO.Path]::GetTempPath()) "blobby-deps"
New-Item -ItemType Directory -Force $tp, $tmp | Out-Null

# curl.exe on Windows (plain curl is an alias there), curl elsewhere (CI: Linux)
$curl = if (Get-Command curl.exe -ErrorAction SilentlyContinue) { "curl.exe" } else { "curl" }

function Fetch($url, $file) {
    $dst = Join-Path $tmp $file
    if (-not (Test-Path $dst)) {
        Write-Host "download $url"
        & $curl -sSfL -o $dst $url
        if ($LASTEXITCODE) { throw "download failed: $url" }
    }
    return $dst
}

if (-not (Test-Path "$tp/boost/boost/version.hpp")) {
    $f = Fetch "https://archives.boost.io/release/1.83.0/source/boost_1_83_0.tar.gz" "boost.tar.gz"
    tar -xzf $f -C $tmp boost_1_83_0/boost
    New-Item -ItemType Directory -Force "$tp/boost" | Out-Null
    Move-Item "$tmp/boost_1_83_0/boost" "$tp/boost/boost"
}

if (-not (Test-Path "$tp/SDL2-src/CMakeLists.txt")) {
    $f = Fetch "https://github.com/libsdl-org/SDL/archive/refs/tags/release-2.28.3.tar.gz" "sdl.tar.gz"
    tar -xzf $f -C $tmp
    Move-Item "$tmp/SDL-release-2.28.3" "$tp/SDL2-src"
}

# NDK r27+ makes ALooper_pollAll unavailable; SDL 2.30 switched to
# ALooper_pollOnce (same result with a zero timeout)
$sensor = "$tp/SDL2-src/src/sensor/android/SDL_androidsensor.c"
$text = Get-Content $sensor -Raw
if ($text.Contains("ALooper_pollAll(")) {
    Set-Content -NoNewline -Path $sensor -Value $text.Replace("ALooper_pollAll(", "ALooper_pollOnce(")
}

if (-not (Test-Path "$tp/physfs-src/CMakeLists.txt")) {
    $f = Fetch "https://github.com/icculus/physfs/archive/refs/tags/release-3.2.0.tar.gz" "physfs.tar.gz"
    tar -xzf $f -C $tmp
    Move-Item "$tmp/physfs-release-3.2.0" "$tp/physfs-src"
}

Write-Host "third_party ready in $tp" -ForegroundColor Green
