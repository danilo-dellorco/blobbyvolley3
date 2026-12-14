#!/usr/bin/env bash
# Builds blobby (the game) and blobby-server for Linux (x86_64) from engine/,
# and with --package a folder and a .tar.gz with the assets in data/.
#
# Needs (Debian / Ubuntu, also under WSL):
#   sudo apt install build-essential cmake ninja-build libsdl2-dev libphysfs-dev zlib1g-dev
# Boost is header-only and comes from engine/third_party/boost.
#
# Usage:
#   tools/build/build_linux.sh              release build, test cheats off
#   tools/build/build_linux.sh --debug      test cheats on (story +1, unlock story)
#   tools/build/build_linux.sh --package    also dist/out/blobby-linux-<version>.tar.gz
#   tools/build/build_linux.sh --test       also builds blobby-abilitytest and runs it with
#                                           no window and no sound (CI: .github/workflows/ci.yml)
#   the binaries without --package: engine/build-linux/src/blobby (and blobby-server)
#
# Built and tested on Linux by the CI (.github/workflows/ci.yml).

set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
cheats=OFF
package=0
test=0
for arg in "$@"; do
	case "$arg" in
		--debug) cheats=ON ;;
		--package) package=1 ;;
		--test) test=1 ;;
		*) echo "unknown argument: $arg" >&2; exit 2 ;;
	esac
done

build="$root/engine/build-linux"
[ "$cheats" = ON ] && build="$build-debug"

# the version shown in the game: shared across Android, Windows and Linux
version="$(tr -d '[:space:]' < "$root/VERSION")"
[ -n "$version" ] || { echo "VERSION file is empty" >&2; exit 1; }

generator=()
command -v ninja >/dev/null 2>&1 && generator=(-G Ninja)

echo "==> configure ($build, version $version, cheats $cheats)"
cmake -S "$root/engine" -B "$build" "${generator[@]}" \
	-DCMAKE_BUILD_TYPE=Release \
	-DBLOBBY_CHEATS="$cheats" \
	-DBLOBBY3_VERSION_NAME="$version" \
	-DCMAKE_INSTALL_PREFIX=/usr/local

echo "==> build"
cmake --build "$build" --target blobby blobby-server --parallel

if [ "$test" = 1 ]; then
	echo "==> test (blobby-abilitytest)"
	cmake --build "$build" --target blobby-abilitytest --parallel
	# it reads the game data from data/ in the working folder, as the game does
	run="$build/test-run"
	mkdir -p "$run"
	ln -sfn "$root/assets" "$run/data"
	(cd "$run" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$build/src/blobby-abilitytest")
fi

if [ "$package" = 1 ]; then
	out="$root/dist/out/blobby-linux-$version"
	echo "==> package $out"
	rm -rf "$out"
	mkdir -p "$out/data"
	# the assets, as the game reads them from data/ next to the binary
	cp -r "$root/assets/." "$out/data/"
	# the binaries (the build tree puts them in src/)
	cp "$build/src/blobby" "$build/src/blobby-server" "$out/"
	cp "$root/LICENSE" "$out/" 2>/dev/null || true
	tar -C "$root/dist/out" -czf "$root/dist/out/blobby-linux-$version.tar.gz" "blobby-linux-$version"
	echo "==> $root/dist/out/blobby-linux-$version.tar.gz"
fi

echo "==> done"
