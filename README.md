<p align="center">
  <img src="art/icon_512.png" alt="Blobby Volley 3" width="128" />
</p>

<h1 align="center">Blobby Volley 3</h1>

<p align="center">
  Cross-platform <strong>1v1 arcade beach volleyball</strong> with jelly blobs for <strong>Android</strong>, <strong>Windows</strong>, and <strong>Linux</strong>.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/version-3.6.0-blue" alt="Version 3.6.0" />
  <img src="https://img.shields.io/badge/platforms-Android%20%7C%20Windows%20%7C%20Linux-brightgreen" alt="Platforms" />
  <img src="https://img.shields.io/badge/license-GPL--2.0--or--later-orange" alt="License" />
</p>

<p align="center">
  <a href="https://github.com/danilo-dellorco/blobbyvolley3/releases/latest"><strong>Download the latest release</strong></a>
</p>

**Blobby Volley 3** is a modernized, cross-platform enhanced edition of [Blobby Volley 2](https://github.com/danielknobe/blobbyvolley2). It is a physics-based 1v1 arcade volleyball game where two jelly blobs play across a net using simple **left, right, and jump** controls (up to 3 touches per side, rally scoring). Play solo against bots, 2-player local, over LAN, or on a dedicated server.

<p align="center">
  <img src="doc/screenshots/menu.png" alt="Main Menu" width="48%" />
  &nbsp;
  <img src="doc/screenshots/gameplay.png" alt="In-Game Action" width="48%" />
</p>


## What's New vs Blobby Volley 2

- **Modernized Visuals & Up to 120 FPS**: rendering is decoupled from the physics tick so the game runs smoothly at **30 / 60 / 90 / 120 fps** (120 fps default); all backgrounds, sprites, effects, UI, and the proportional Fredoka font have been redrawn in a clean modern style (`flat`), with switchable `pixel` and `comic` themes.
- **Classic Physics, Enhanced Gameplay**: preserves the original Blobby Volley 2 physics feel while adding optional 10 special abilities, advanced serve, rising tempo, multi-set matches, Story Mode, Endless Mode, Training/Tutorial, and Soccer mode.
- **Cross-Platform & Input**: native support for Android, Windows, and Linux with Touch (`swipe` / `arrow keys`), Keyboard, and Gamepad/Controller remapping.

---

## Download & Install

Get the files from [GitHub Releases](https://github.com/danilo-dellorco/blobbyvolley3/releases/latest):

| Platform | File | Install |
| --- | --- | --- |
| **Android** 5.0+ | `blobby3-<version>.apk` | Open the APK on the device and allow installs from that source. |
| **Windows** 10/11 x64 | `blobby-windows-<version>.zip` | Unzip anywhere and run `blobby.exe`. No installer and no Visual C++ Redistributable needed. |
| **Linux** x64 | build from source | See [Quick Build](#linux). Linux builds are **experimental**: not yet tested on a real machine. |

The changelog is in [assets/changelog_en.txt](assets/changelog_en.txt) (also shown in game).

---

## Controls

| Action | Left blob | Right blob |
| --- | --- | --- |
| Move | `A` / `D` | `←` / `→` |
| Jump (hold to charge the serve) | `W` | `↑` |
| Power | `S` | `↓` |

- **Menus**: arrow keys, `Enter` / `Space` to confirm, `Esc` to go back or pause.
- **Full screen**: `F11` or `Alt+Enter`.
- **Touch** (Android): `swipe` gestures or on-screen `arrow keys`, plus the power and underhand serve buttons. Choose in **Settings -> Input**.
- **Gamepad**: plug and play; every button can be remapped in **Settings -> Input**, with configurable haptics.

---

## Online Play

### LAN
Both devices on the same network: one picks **host**, the other finds it in the list and joins. Android, Windows and Linux play together.

### Dedicated Server
`blobby-server` (included in the Windows zip and in the Linux build) hosts a lobby where players open and join games with all the Blobby 3 options (powers, advanced serve, sets, blob looks).

```powershell
blobby-server.exe -n            # Windows: from the unzipped folder
./blobby-server -n              # Linux
```

- Settings live in `data/server.xml`: `port` (default **1234**), `name`, `description`, `maximum_clients`, the allowed `speeds` and `rules`. `-c <file>` loads another config file from `data/server/`.
- The server uses **UDP**: open the port in the firewall, and forward it on the router to play over the internet.
- Clients: **VS PLAYER -> ONLINE GAME**, then pick the server from the list (scans the local network) or use **direct connect** with `address` or `address:port`.

---

## Graphic Styles

Switchable anytime in **Settings -> Graphics** (`flat`, `pixel`, and `comic`):

| Flat (Default) | Pixel Art | Comic |
| :---: | :---: | :---: |
| <img src="doc/screenshots/gameplay.png" alt="Flat style" width="260" /> | <img src="doc/screenshots/style_pixel.png" alt="Pixel style" width="260" /> | <img src="doc/screenshots/style_comic.png" alt="Comic style" width="260" /> |

---

## Key Features

- **Cross-Platform**: native builds for **Android** (`it.sixpain.blobby3`: `arm64-v8a`, `armeabi-v7a`, `x86_64`), **Windows** (x64), and **Linux**, plus a standalone **`blobby-server`** dedicated server.
- **Graphic Styles & 120 FPS Display**: switchable `flat` (default), `pixel`, and `comic` themes, `stretched` or `4:3` letterboxed aspect ratios, and **up to 120 fps** rendering (`30 / 60 / 90 / 120 fps`) decoupled from physics speed.
- **Special Abilities & Mechanics**:
  - **10 optional powers** (*Power Shot, Ninja, Jetpack, Mini Blob, Heavy Ball, Slow Motion, Shield, Super Wall, Giant Blob, Extra Touches*) with optional **Power Draft**, configurable cooldowns (25-300%), **Rising Tempo**, and **Advanced Serve**.
  - **Coin toss** before matches and **multi-set** support (1, 3, or 5 sets).
- **Game Modes**:
  - **Story Mode**: single-player campaign across multiple tournaments with dialogues and boss matches.
  - **Endless / Survival Mode**: wave-based survival progression unlocked after the campaign.
  - **Training & Tutorial**: 9-lesson guided Tutorial, Free Training, Serve Training, Receive Training, and Game Guide.
  - **Soccer Mode**: no net, wall goals, stadium background, and dedicated `kicker` bot.
- **Cross-Platform Multiplayer**:
  - **LAN**: lockstep/authoritative host-guest play with interface selection, power picking, quick chat, and emotes.
  - **Dedicated Server (`blobby-server`)**: room lobby with Blobby 3 match options.
- **Customisation & Controls**:
  - **Blob Editor**: custom colours, eyes, nose, mouth, accessories, and hats.
  - **Balls**: volleyball, classic white, beach ball, football, basketball, tennis.
  - **Input**: Touch (`swipe` or `arrow keys`), Keyboard (WASD / Arrows), and **Gamepad/Controller** with remapping + configurable haptics.
- **Audio & Soundtrack**: custom menu and in-match soundtracks (with independent volume controls), plus dedicated sound effects for hits, serves, and special abilities.
- **Visual Effects (VFX) & Haptics**: hit-dependent visual effects (impacts, trails, glows, power effects) and configurable haptic vibration feedback on hits, powers, and points.
- **Match History, Replays & Stats**: rally-by-rally match logs, interactive replays with power playback, statistics, achievements, and export/import backup.
- **Languages**: English, Italian, German, French, Spanish, Czech.

---

## Quick Build

### Android
Requirements: JDK 17, Android SDK (platform 35, NDK 28.2, CMake 3.22.1). First run fetches SDL 2.28.3, PhysFS 3.2.0, and Boost (`tools/build/fetch_deps.ps1`).

```powershell
./tools/build/build_android.ps1 -Install          # Release APK -> dist/out/blobby3-<version>.apk
./tools/build/build_android.ps1 --debug -Install  # Test APK    -> dist/out/blobby3-test.apk
```

The release APK is signed with the keystore named in `dist/config/signing.properties` (`storeFile`, `storePassword`, `keyAlias`, `keyPassword`; `dist/` is git-ignored). Without it, Gradle leaves the release APK unsigned.

### Windows (x64)
Requirements: Visual Studio with the *Desktop development with C++* workload (CMake and vcpkg included). Tested with Visual Studio 2026 (v18).

```powershell
./tools/build/build_windows.ps1 -Run       # Builds blobby.exe & blobby-server.exe into dist/out/
./tools/build/build_windows.ps1 -Package   # Also creates dist/out/blobby-windows-<version>.zip
```

### Linux
Experimental: the CMake setup is there but has not been tested on a Linux machine yet. Requirements: CMake, a C++17 compiler, and the SDL2, PhysFS and zlib development packages.

```bash
./tools/build/build_linux.sh               # Builds blobby & blobby-server
```

### Publishing a release
With the APK and the Windows zip of the version in `VERSION` built, and the code pushed to `main`:

```powershell
./tools/build/publish_release.ps1 -NotesFile notes.md   # GitHub release + update/latest.json
```

The game checks `update/latest.json` on raw.githubusercontent.com (no API rate limit). On Android and Windows, Update downloads the new package and installs it: the APK goes to the system installer, the Windows build replaces its own files and restarts.

---

## Repository Layout

```text
android/           Android Gradle project (it.sixpain.blobby3), SDL2 + PhysFS + C++ engine
art/               Graphic sources (icons, fonts, blob masks)
assets/            Game data: gfx/, backgrounds/, themes/, rules/, scripts/ (bots), lang_*.xml
engine/            C++ engine & dedicated server (src/server/), RakNet, Lua, TinyXML2
  PATCHES.md       Summary of changes over upstream Blobby Volley 2
tools/
  build/           Build scripts (build_android.ps1, build_windows.ps1, build_linux.sh, publish_release.ps1)
  assets/          Procedural graphic & sound generators (generate.py, pixel.py, comic.py, sounds.py)
  bench/           Headless match simulator & log analyzer (blobby-matchbench, analyze.py)
doc/               Documentation: classic physics manual (PHYSICS.md), known issues (ISSUES.md), roadmap (TODO.md)
```

---

## Match Logs & Headless Tools

Local matches write rally logs and replays (`engine/src/MatchLog.h`), viewable and shareable from **Settings -> Saved Matches**.  
For automated bot/physics testing without graphics:

```powershell
./tools/bench/run_bench.ps1 -Build -Name director -BenchArgs "--story 15 --left hyp014:100 --serve --matches 5"
python -I tools/bench/analyze.py bench/director
```

---

## Contributing

Check [doc/TODO.md](doc/TODO.md) for the roadmap and planned features, and [doc/ISSUES.md](doc/ISSUES.md) for known bugs and open technical tasks. Known gaps in this release: online matches on a dedicated server still lack part of the local match VFX (impact effects, final slow motion, winner card), the server browser and lobby still use the Blobby Volley 2 layout, and gamepad handling needs some polish.

---

## Credits

Blobby Volley 3 is built on [Blobby Volley 2](https://github.com/danielknobe/blobbyvolley2) by Jonathan Sieber, Daniel Knobe, Sven Rech, Erik Schultheis and the Blobby Volley team, with graphics by Silvio Mummert and Richard Bertrand (see [engine/AUTHORS](engine/AUTHORS)). The changes over upstream are summarised in [engine/PATCHES.md](engine/PATCHES.md).

Third-party libraries: [SDL2](https://www.libsdl.org/), [PhysFS](https://icculus.org/physfs/), RakNet (2.x, bundled), [Lua](https://www.lua.org/), [TinyXML2](https://github.com/leethomason/tinyxml2), [Boost](https://www.boost.org/), zlib.

---

## License

- Engine and game data: **GPL-2.0-or-later** (see [engine/COPYING](engine/COPYING)).
- Fredoka font: **SIL OFL 1.1** (`art/fonts/OFL.txt`).
