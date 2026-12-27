# Multiplayer prototype workspace notes

## Branch and current revision

- Branch: `multiplayer-prototype`
- Latest pushed commit: `5a98c53` — `Allow plain WebSocket for multiplayer prototype`
- Earlier implementation commit: `1a2d862` — automatic matchmaking and the multiplayer Red Ghost actor/client/server integration.
- `import-artifacts/` is intentionally not committed. Build outputs remain local in that folder.

## Implemented work

- Added automatic Defender/Raider matchmaking over one WebSocket endpoint. There are no rooms or room codes.
- Added a distinct player-controlled Red Ghost actor. Player input replaces pursuit pathfinding for this actor, while the local AI Raider remains independent and may attack at the same time.
- Kept the Defender game authoritative for map state, position, collision, transitions, safe areas, and battle lifecycle. The server relays frames and does not simulate battles.
- Implemented the agreed lifecycle: hide during normal battles/transitions; rejoin near the target afterward; despawn on Inn/Submarimon entry; disconnect before the existing Red Ghost battle; AI-first contact only removes the player Raider; no reconnect grace period.
- Added Windows and Android client transports. Both now support `wss://` and plain `ws://`; the prototype VPS uses `ws://38.47.176.12:7443/ws/raid`.
- Added launcher role selection (`off`, `defender`, `raider`) and saved the server endpoint under `multiplayer.server` in `settings.json`.
- Added deployment instructions and multiplayer behavior rules to `multiplayer.md`.

## Build results

- Windows game built with `ninja -C build/port-win dw2003`.
- Android release APKs built for `arm64-v8a` and `armeabi-v7a` as version `0.0.51`.
- APK signing certificate fingerprints match the older `0.0.49` APKs, so the new APKs install as updates without uninstalling.
- Server is a self-contained Windows x64 publish. It runs in plain HTTP mode with `ASPNETCORE_URLS=http://0.0.0.0:7443`; no certificate is needed for this prototype setup.
- These are build checks only. A live Windows-to-Android raid has not yet been verified against the VPS.

## Local artifacts

- Windows game: `import-artifacts/multiplayer-prototype/windows/dw2003-multiplayer-prototype.exe`
- Windows launcher: `import-artifacts/multiplayer-prototype/windows/dw2003-launcher-multiplayer-prototype.exe`
- Android ARM64: `import-artifacts/multiplayer-prototype/android/dw2003-0.0.51-multiplayer-prototype-arm64-v8a.apk`
- Android ARM32: `import-artifacts/multiplayer-prototype/android/dw2003-0.0.51-multiplayer-prototype-armeabi-v7a.apk`
- Windows VPS server: `import-artifacts/multiplayer-prototype/server/win-x64/dw3-multiplayer-server.exe`

## Pull and server update

On the VPS PowerShell, the sparse clone uses `$repo = 'C:\DW3Multiplayer\source'`:

```powershell
git -C $repo pull --ff-only origin multiplayer-prototype
```

Publish using the steps in `multiplayer.md`. After deployment, allow inbound TCP 7443 in Windows Firewall and the provider firewall, start the server with `ASPNETCORE_URLS=http://0.0.0.0:7443`, and check `http://127.0.0.1:7443/healthz`.

For the current VPS address, configure both clients with:

```text
ws://38.47.176.12:7443/ws/raid
```
