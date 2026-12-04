# Known Issues (`Blobby Volley 3`)

Status as of 2026-12-04. Fixed issues stay listed with what was done, so the
tests that cover them are easy to find.

## Multiplayer — Dedicated Server (`blobby-server` / `NetworkGameState`)

1. **~~Missing Blobby 3 in-game HUD in `NetworkGameState`~~** — fixed
   - The HUD drawing moved to `engine/src/state/MatchHud.{h,cpp}` (power button, underhand serve button, serve arrow/gauge, tempo pips, set pips, set banner), shared by `LocalGameState` and `NetworkGameState`.
   - `NetworkGameState` draws it in PLAYING / PAUSING / PLAYER_WON, with the opponent's power as a small icon; the power goes out in `PlayerInputAbs` (S / down arrow, the pad's POWER button, a tap on the button).
   - Server side: `NetworkGame` now enables the powers (`AbilityState::setEnabled`); before, the chosen power was never armed. `ServerInputSource` keeps a power tap until the match reads it once.
   - Checked in the Android GUI (emulator) against a Windows client through the Windows server.

2. **~~Multi-set (`sets > 1`) not handled in `NetworkGame`~~** — fixed
   - `NetworkGame` counts the sets, sends `ID_SERVER_SET` (own sets, opponent's sets, sets to win, the set's score), pauses 2.5 s and restarts from 0:0; `ID_WIN_NOTIFICATION` only after the last set. The client shows the set pips and the banner.

3. **~~Cosmetics (`BlobParts` / `oscillate`) not synced on dedicated server~~** — fixed
   - `ID_ENTER_SERVER` and `ID_GAME_READY` carry the look after the classic fields (`writeBlobLook` / `readBlobLook` in `NetworkMessage`), so older peers just stop reading earlier. Only parts under `gfx/blob/` are accepted.

4. **Full Blobby 3 VFX & complete match HUD missing in `NetworkGameState`** — open
   - `MatchHud` provides the core controls/pips, but `NetworkGameState` still lacks the full Blobby 3 visual effects and match presentation from `LocalGameState` (impact/smash/serve VFX, blob squash/glows, skyball comet, final slow-motion/confetti/winner card, and full HUD polish).

5. **Lobby / Server Browser UI still uses legacy Blobby 2 layout** — open
   - `NetworkSearchState.cpp` and `LobbyStates.cpp` still use older `IMGUI` widgets instead of Blobby 3 `UiKit` (`ui::`) components.

6. **~~`PlayerID::toString()` prints IPv4 octets in reverse order~~** — fixed (`NetworkTypes.cpp` prints the 4 bytes in memory order).

7. **~~`ID_RULES` split-packet stall in RakNet (`RELIABLE_ORDERED`)~~** — fixed (root cause, see 8)
   - The stall and the garbage packets came from `ProcessNetworkPacket` (`RakPeer.cpp`): every datagram whose first byte was `0x01` / `0x02` was taken for an offline ping, also from a connected peer. Datagrams of a connection start with the packet number, so the packets 1, 2, 257, 258... were answered with an `ID_PONG` and never reached the reliability layer. The other side then read that pong as a reliable packet of the connection (garbage message, a wrong length, the ordered channel waiting).
   - Fix: the offline ping branch only for the 1-byte ping or a sender with no connection. Also `ReliabilityLayer::CreateInternalPacketFromBitStream` now drops a datagram shorter than the length it claims in release builds too (before, the uninitialised buffer went up as a message).

## Multiplayer — LAN (`LanSession` / `LanMatchState`)

8. **~~Intermittent LAN connection failure when hosting from a device~~** — fixed by the RakNet fix of 7
   - Same cause: the LAN session runs on the same `RakPeer`, and the lost / garbled packets around the handshake failed the connection now and then.
   - Checked with `BV_LANPAIR` (two processes: Windows host, Windows or Android emulator guest) and the loopback test `BV_LAN`.

---

## Gameplay / Controls

9. **~~Soccer mode: touch swipe~~** — fixed
   - In a local match the swipe already reaches the whole field (checked on the emulator). Online it did not: `NetworkGameState` computed the "full field" flag in `init()` from the default rules, before the server's rules arrive. It is now refreshed every time the rules change (local match of the checksum, downloaded rules).

10. **Gamepad / Joypad controls** — open
   - Minor UX/control polish issues in gamepad/controller handling (`GamepadState.cpp`, `InputManager.cpp`) that need refinement. Done so far: the pad's POWER button works in an online match.

---

## Tests

`blobby-abilitytest` (Windows: `dist/out/blobby-windows-*/blobby-abilitytest.exe data`; Android: push it to `/data/local/tmp/bv` with the data and run it from `adb shell`):

- `BV_SERVERMATCH=host:port BV_ROLE=open|join [BV_SETS=3 BV_POINTS=2 BV_TIMEOUT=300]`: a full match on a dedicated server between two clients (lobby, rules download, settings, look, powers, advanced serve, sets, win). From the emulator the PC is `10.0.2.2`.
- `BV_LANPAIR=host`, `BV_LANPAIR=<host address>`: LAN between two processes (lobby, powers, start, match traffic).
- `BV_LAN=1`: LAN on the loopback in one process.
