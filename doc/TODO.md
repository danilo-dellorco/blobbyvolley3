# TODO & Roadmap

---

## Priority 1: Bugs to Fix

- [ ] **Dedicated server — Blobby 3 in-game HUD (`NetworkGameState`)**:
  - Move the on-screen power button, advanced serve gauge/direction (`serveBeta`), and tempo/set indicators into `GameState` (or a shared helper with `LocalGameState`) so they work identically in local, LAN, and dedicated server matches.
- [ ] **Soccer mode**: touch swipe does not allow entering the opponent's side (`NO_NET`).
- [ ] **Gamepad / Joypad controls**: polish minor controller input and UX issues (`GamepadState.cpp`, `InputManager.cpp`).
- [ ] **`PlayerID::toString()`**: fix IPv4 byte order in logs (`engine/src/raknet/NetworkTypes.cpp`).

---

## Priority 2: Full Dedicated Server Alignment with Blobby 3

- [x] **Server branding & version**: updated `blobby-server` and `CMakeLists.txt` to **Blobby Volley 3** (`BLOBBY3_VERSION_NAME`), silenced `ID_PONG` (`15`) log spam.
- [x] **Shared `MatchSettings`**: extracted `MatchSettings` into `common_SRC` (`MatchSettings.h/.cpp`), shared by `LanSession`, `MatchMaker`, `DedicatedServer`, and `NetworkGame`.
- [x] **Blobby 3 Lobby (`MatchMaker` + `LobbyStates`)**: host can configure **Powers**, **Sets**, **Advanced serve**, and **Rising tempo** when opening a room, and players see them in the lobby summary.
- [x] **Pre-match power selection (`ID_SERVER_PICK`)**: power picker screen aligned with `LocalGameState` UI.
- [ ] **Multi-set support in `NetworkGame`**: handle best-of-3 / best-of-5 in `NetworkGame::step()` and sync set transitions/scores with `NetworkGameState`.
- [ ] **`BlobParts` synchronization**: include face/accessories/oscillate in `ID_ENTER_SERVER` and `ID_GAME_READY`.
- [ ] **`NetworkSearchState` & `LobbyStates` UI restyling**: improve the standalone server GUI by aligning and unifying it with the updated LAN host match UI (`LanMatchState` / `UiKit` `ui::` components).
- [ ] **Headless regression test (`BV_SERVER`)**: extend `testServer` in `engine/src/abilitytest.cpp` to a 2-client flow (Blobby 3 room creation, `ID_SERVER_PICK`, input/state exchange).

---

## Priority 3: Release Checklist

- [ ] Sign official Android release APK locally with the maintainer's keystore (path in the git-ignored `dist/config/signing.properties`) and upload `dist/out/blobby3-<version>.apk` to GitHub Releases.
- [ ] Build Windows release package (`./tools/build/build_windows.ps1 -Package`) with game/server closed and verify `dist/out/blobby-windows-<version>.zip`.
- [ ] Build and verify Linux release (`./tools/build/build_linux.sh`).
- [ ] Cross-platform smoke test (Windows <-> Android) in LAN and dedicated server modes.

---

## Completed

- [x] **Unified log & replay system** ("Save Match" / "Saved Matches" as a single source of truth).
- [x] **Endless / Survival Mode** unlocked post-story with wave progression.
- [x] **Gamepad / Controller support** with button remapping.
- [x] **Statistics & Saved Matches**: fixed powers used, touches, longest rally, and real player names.
- [x] **Standalone server connection fixes**: handle data packets arriving before `ID_NEW_INCOMING_CONNECTION` in `RakPeer.cpp`, local rules checksum check in `NetworkState.cpp`, `DEFAULT_MTU_SIZE 1400` in `MTUSize.h`.
