<#
.SYNOPSIS
    Publishes the GitHub release of the version in VERSION and the update
    manifest update/latest.json that the game reads (raw.githubusercontent.com).

.DESCRIPTION
    Needs the GitHub CLI (gh), logged in, and the packages built for VERSION:
    dist/out/blobby3-<version>.apk (build_android.ps1) and
    dist/out/blobby-windows-<version>.zip (build_windows.ps1 -Package).
    The code of the release must already be pushed to main.

    1. gh release create v<version> with the two packages and the notes.
    2. update/latest.json: version, the direct download links, the notes.
    3. commit and push of update/latest.json only.
    The manifest goes out after the release, so it never points to packages
    that are not there yet.

    -NotesFile: the release notes (Markdown). Without it, the notes of an
    existing release v<version> (with -ManifestOnly) or the version's section
    of assets/changelog_en.txt.
    -ManifestOnly: the release exists already, only the manifest.

    A beta (a VERSION with a "-", e.g. 3.9.1-beta, or -Beta): a GitHub
    pre-release, not "latest", and its manifest is update/beta.json, read only
    by the games with Settings -> "beta updates" on; update/latest.json (every
    other game) does not change.

.EXAMPLE
    ./tools/build/publish_release.ps1 -NotesFile notes.md
    ./tools/build/publish_release.ps1 -ManifestOnly
#>
[CmdletBinding()]
param(
    [string]$NotesFile,
    [switch]$ManifestOnly,
    [switch]$Beta
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$repo = "danilo-dellorco/blobbyvolley3"

$version = (Get-Content "$root/VERSION" -Raw).Trim()
if (-not $version) { throw "VERSION file is empty" }
$tag = "v$version"
$apk = "blobby3-$version.apk"
$zip = "blobby-windows-$version.zip"
if ($version.Contains("-")) { $Beta = $true }
$manifestName = if ($Beta) { "beta.json" } else { "latest.json" }

if (git -C $root status --porcelain -- update) { throw "update/ has uncommitted changes" }

# --- the notes ------------------------------------------------------------------
if ($NotesFile) {
    $notes = (Get-Content $NotesFile -Raw).Trim()
} elseif ($ManifestOnly) {
    $notes = (gh release view $tag --repo $repo --json body --jq .body | Out-String).Trim()
} else {
    # the version's section of the changelog: from "v<version>" to the next "v..."
    $lines = Get-Content "$root/assets/changelog_en.txt"
    $start = [array]::IndexOf($lines, $tag)
    if ($start -lt 0) { throw "no $tag section in assets/changelog_en.txt (pass -NotesFile)" }
    $section = @()
    for ($i = $start + 1; $i -lt $lines.Count -and $lines[$i] -notmatch '^v\d'; $i++) { $section += $lines[$i] }
    $notes = ($section -join "`n").Trim()
}
if (-not $notes) { throw "the release notes are empty" }

# --- 1. the release ----------------------------------------------------------------
if (-not $ManifestOnly) {
    foreach ($f in $apk, $zip) {
        if (-not (Test-Path "$root/dist/out/$f")) { throw "missing dist/out/${f}: build it first" }
    }
    $tmp = New-TemporaryFile
    try {
        Set-Content -Path $tmp -Value $notes -Encoding utf8
        $kind = if ($Beta) { @("--prerelease", "--latest=false") } else { @("--latest") }
        gh release create $tag --repo $repo --target main --title "Blobby Volley 3 $tag" `
            --notes-file $tmp @kind "$root/dist/out/$apk" "$root/dist/out/$zip"
        if ($LASTEXITCODE -ne 0) { throw "gh release create failed" }
    } finally {
        Remove-Item $tmp -ErrorAction SilentlyContinue
    }
}

# the packages must be there: the manifest points to them
$assets = gh release view $tag --repo $repo --json assets --jq '.assets[].name'
foreach ($f in $apk, $zip) {
    if ($assets -notcontains $f) { throw "release $tag has no $f" }
}

# --- 2. the manifest ----------------------------------------------------------------
$base = "https://github.com/$repo/releases/download/$tag"
$manifest = [ordered]@{
    version = $version
    android = "$base/$apk"
    windows = "$base/$zip"
    notes   = $notes
}
New-Item -ItemType Directory -Force "$root/update" | Out-Null
$json = $manifest | ConvertTo-Json
[IO.File]::WriteAllText("$root/update/$manifestName", $json + "`n", (New-Object System.Text.UTF8Encoding($false)))

# --- 3. commit and push (the manifest only) ----------------------------------------------
git -C $root add "update/$manifestName"
git -C $root commit -m "release: update manifest for $tag" -- "update/$manifestName"
if ($LASTEXITCODE -ne 0) { throw "commit failed" }
git -C $root push origin main
if ($LASTEXITCODE -ne 0) { throw "push failed" }
Write-Host "==> $tag published, update/$manifestName pushed" -ForegroundColor Green
