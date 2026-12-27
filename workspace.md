# Multiplayer prototype workspace notes

## Branch and current revision

- Branch: `multiplayer-prototype`
- Latest pushed commit: `5a98c53` — `Allow plain WebSocket for multiplayer prototype`
- Earlier implementation commit: `1a2d862` — automatic matchmaking and the multiplayer Red Ghost actor/client/server integration.
- `import-artifacts/` is intentionally not committed. Build outputs remain local in that folder.

## Implemented work

- Added automatic Defender/Raider matchmaking over one WebSocket endpoint. There are no rooms or room codes.
- Added a distinct player-controlled Red Ghost actor. Player input replaces pursuit pathfinding for this actor, while the local AI Raider remains independent and may attack at the same time.
- Kept the Defender game authoritative for map state, position, collision, transitions, safe areas, and battle lifecycle. On normal map changes, the Raider client follows the Defender map/position and re-joins there. Inn/Submarimon safe states despawn field actors and do not teleport the Raider client.
- Implemented the client lifecycle: suspend during normal battles/transitions and Inn/Velvet Room/Submarimon safe states; keep transport open in safe states and resume the actor on a normal field map.
- Player Raider contact only triggers the existing AI-controlled Red Ghost battle. Defender party remains the currently active Digimon; encounter enemies use the AI Raider roster. The contact battle closes the current socket; clients re-enter matchmaking on fresh sockets after returning to field.
- AI Raider and player-controlled Raider use independent actor state, alerts, movement, and cleanup. AI contact pauses the player actor across the battle without stopping the player transport.
- Added Windows and Android client transports. Both now support `wss://` and plain `ws://`; the prototype VPS uses `ws://38.47.176.12:7443/ws/raid`.
- Added launcher role selection (`off`, `defender`, `raider`) and saved the server endpoint under `multiplayer.server` in `settings.json`.
- Added deployment instructions and multiplayer behavior rules to `multiplayer.md`.

## Build results

- Windows game and launcher built with `.ci-cd/windows/build_windows.sh --launcher` as the current multiplayer-prototype build.
- Android APKs built for `arm64-v8a` and `armeabi-v7a` as version `0.0.64`.
- APK builds use the debug signing key because `DW3_ANDROID_KEYSTORE` is unset; they do not update an installation signed with a release key.
- Server is a self-contained Windows x64 publish. It runs in plain HTTP mode with `ASPNETCORE_URLS=http://0.0.0.0:7443`; no certificate is needed for this prototype setup.
- APK build uses a debug key because `DW3_ANDROID_KEYSTORE` is unset; it will not install over an APK signed with a release key.
- Build `0.0.64` completed for Windows and both Android ABIs. It keeps Raider-side movement prediction and Defender projection, sets the Defender proxy's walk/idle animation from changing pose samples, and drops the previous map's notice pointer before running objects in the new field heap. The Windows 20:38 crash was symbolized to `player_raider_notice_update()` calling `heap_objects.try_run()` with that stale notice pointer after repeated map transitions. The player Raider is tinted red and shows a blue `TARGET FOUND` banner; the Defender keeps the red `RED GHOST APPROACH` banner. AI Raider spawn and render paths remain unchanged. Runtime paired verification is still needed.

## Local artifacts

- Windows game: `import-artifacts/multiplayer-prototype/windows/dw2003-multiplayer-prototype.exe`
- Windows launcher: `import-artifacts/multiplayer-prototype/windows/dw2003-launcher-multiplayer-prototype.exe`
- Android ARM64: `import-artifacts/multiplayer-prototype/android/dw2003-0.0.64-android-arm64-v8a.apk`
- Android ARM32: `import-artifacts/multiplayer-prototype/android/dw2003-0.0.64-android-armeabi-v7a.apk`
- Windows VPS server: `import-artifacts/multiplayer-prototype/server/win-x64/dw3-multiplayer-server.exe`

## Pull and server update

The client changes use the existing protocol v1 and the server already relays `raid.state` phase `safe` and accepts fresh WebSocket matchmaking connections. Do not pull or republish the server for these changes.

On the VPS PowerShell, the sparse clone uses `$repo = 'C:\DW3Multiplayer\source'`:

```powershell
git -C $repo pull --ff-only origin multiplayer-prototype
```

Publish using the steps in `multiplayer.md`. After deployment, allow inbound TCP 7443 in Windows Firewall and the provider firewall, start the server with `ASPNETCORE_URLS=http://0.0.0.0:7443`, and check `http://127.0.0.1:7443/healthz`.

For the current VPS address, configure both clients with:

```text
ws://38.47.176.12:7443/ws/raid
```

## 2026-12-27 paired-log findings

- The 18:34 Windows Raider and Android Defender logs both recorded a match on map `0x237`; Android created the Red Ghost actor.
- Windows then repeatedly failed local player Raider proxy allocation because its four-slot scan found no free field sprite VRAM place. Since input transmission followed successful proxy creation, the local allocation failure also left the Defender actor stationary.
- The client sends Raider input before multiplayer actor allocation, scans all 20 field sprite slots for multiplayer actors, and relays Defender avatar pose/actor ID using `raid.target`. AI Raider retains its original four-slot scan and render path. Player Raider spawn rejects occupied actor positions and uses a collision-aware fallback. Build `0.0.62` contains these changes.
- The 19:06 Windows log showed the Red Ghost drawing while the normal player remained the camera target; the Defender avatar proxy was absent. Raider mode now reuses the local player actor as the Red Ghost, so the field camera follows the controlled actor. Ordinary random encounters are disabled only during a valid matched Raider session with a Defender; they stay enabled while matchmaking waits or after disconnect. `raid.target` parsing also accepts the game's fallback player actor ID `2`.
- The existing server relays `raid.*` unchanged, so the added pose type does not require a server deployment change.
- The Android Defender matched on map `0x29E`, an Inn field map whose save-screen mapping is `0xC0C`, sent the safe-area state, and later travelled through `0x238` to `0x237` after that match had ended. This was the pre-teleport client behavior. Build `0.0.61` follows normal field map changes; Inn/Submarimon remain excluded.
- Build `0.0.64` includes Raider local-avatar/camera behavior, local movement prediction, two-tick Defender proxy projection, animated Defender proxy walk/idle state, paired-only random encounter suppression, Defender avatar pose forwarding/rendering, and normal-map teleport/rejoin with a free nearby tile for the player Raider. It clears old map notice pointers before running the new map heap, fixing the access violation reproduced during repeated transitions. The Raider client renders its own player Red Ghost red and shows `TARGET FOUND` in a blue banner; the Defender keeps `RED GHOST APPROACH`. Safe Inn/Submarimon states still do not teleport the Raider client. The AI Raider spawn and render paths are unchanged. Windows and both Android ABIs are built into `import-artifacts/multiplayer-prototype/`; runtime behavior still needs the next paired test.
- The Windows diagnostic ZIP contains an execute access violation at `0xF0` with `d3d12core.dll` in the stack. This indicates a D3D12 rendering-path crash, but the text report does not identify the exact failing caller. The supplied Android and Windows settings both had AI Raider disabled.
- The 19:47 Windows and Android logs confirmed a successful match and that the Defender reached the existing AI-controlled Red Ghost battle. The Windows ZIP is cumulative: it includes older sessions with repeated player Raider sprite-VRAM allocation failures, while its newest Raider-role session used the local avatar and created the Defender avatar proxy. Android confirmed SAFE transitions through maps `0x29E`/`0x238`, rejoin on `0x237`, and contact battle. The Raider client previously snapped the predicted local ghost to each arriving authoritative pose and rendered the Defender at its latest received pose; build `0.0.63` avoids those repeated movement snaps and projects the Defender proxy two field ticks forward.
- The 20:38 Raider crash report mapped `exe+0xCFE4` to `heap_run_object`, called from `player_raider_notice_update()` at the old notice pointer. The Raider had just followed transitions from maps `0x23A` to `0x23B`; `player_raider.map` was updated before the old notice was discarded, so the new-heap frame tried to run an object from the old map. Build `0.0.64` clears the notice before map bookkeeping and only then creates the Raider-side `TARGET FOUND` banner. The Defender proxy now switches to FIELDSTG walk animation whenever recent target poses move and to idle when they stop.
- Android EXPORT LOGS now uses the system Save to picker and copies the ZIP off the UI thread. Both APK ABIs were rebuilt as 0.0.58.
- Peer and transport disconnect events now tear down the old socket and retry matchmaking using a fresh WebSocket after a short delay; transport-open failures back off before retrying.
- Artifact outputs stay under `import-artifacts/multiplayer-prototype/`; this directory is local and untracked.
