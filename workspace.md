# Multiplayer prototype workspace notes

## Branch and current revision

- Branch: `multiplayer-prototype`
- Base commit before the current multiplayer work: `033e76a` — Reduce multiplayer pose delay and rollback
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

- Windows game and launcher built successfully with `.ci-cd/windows/build_windows.sh --launcher` as version `0.0.73`.
- Android `armeabi-v7a` APK built successfully as version `0.0.73` (versionCode 73); package `com.al4xdev.dw2003` and signing certificate match `0.0.72`, so Android can update that debug-signed installation in place.
- Build `0.0.65` included TCP_NODELAY and one write per masked WebSocket frame on Android, reused the secure random source, and consumed the remote Raider direction lease after actor update.
- Build `0.0.70` added swept, one-pixel collision checks for the authoritative player-controlled Raider and deferred reconciliation until idle. That reconciliation was superseded by ACK-aligned correction.
- Build `0.0.71` lets the Defender's authoritative Raider actor apply input immediately after spawn, sends Defender avatar poses after that frame's movement, and logs both sides' pose data every two seconds.
- Build `0.0.72` added per-input predicted positions and ACK-aligned correction, but its 240-pixel/s rate felt too slow. Video feedback also showed Defender proxy teleports during lag.
- Build `0.0.73` raises Raider correction to 600 pixels/s with a 24-pixel per-update cap. It holds the Defender proxy through target sample gaps over 300 ms and eases toward resumed samples at 720 pixels/s with the same cap; logs now distinguish raw, projected, rendered, and stale positions.
- The 01:20:08 video and `.73` Windows Raider log show the Defender proxy moving more smoothly; the user reports that side is now substantially better and only needs polish. The Raider still sometimes animates with little forward progress. Windows input RTT was usually 50–70 ms, with spikes to 173 ms; ACK lag ranged from 3 to 13 and sampled correction errors reached 81 pixels. The latest proxy samples were fresh in the final section, and Windows presented about 60 frames/s. Those readings point to local reconciliation fighting held movement as the main Raider-side issue, with network spikes able to worsen it. No matching Android Defender log for this session is available.
- A Windows D3D12 execute access violation was recorded about three seconds after the video ended. Its stack does not establish a link to multiplayer movement.
- Build `0.0.74` records the direction for each sent input and defers Raider position and facing corrections while local or acknowledged input is non-neutral. It resumes ACK-aligned correction after the Defender acknowledges neutral input. The Defender proxy interpolation and stale-sample recovery from `0.0.73` are unchanged.
- Windows game and launcher plus Android ARM32 APK `0.0.74` built successfully. The APK uses package `com.al4xdev.dw2003`, versionCode `74`, and the same signing certificate as `0.0.73`, so it updates that install in place.
- Latest manual result: the 52-second `01:35:30` video from `.74` still shows Raider animation with little net progress; the Defender proxy on Windows remains substantially smoother. Windows `game.log` reports deferred reconciliation errors up to `115,-29` pixels while moving, RTT 50–69 ms, ACK lag usually 3–6 (peak 14), fresh Defender proxy samples, and about 60 FPS. This weakens the theory that `.73`'s 600-pixel/s correction alone caused the symptom. The Windows log cannot show the Defender-authoritative Raider coordinates/collision; the matching Android Defender log is still needed. No new movement fix has been written after this report.
- A Windows execute access violation at `0x0` on map `0x237` was recorded about three seconds after the video ends. Its empty/useful-stack gap does not connect it to the movement issue.

## Local artifacts

- Windows game: `import-artifacts/multiplayer-prototype/windows/dw2003-multiplayer-prototype.exe`
- Windows launcher: `import-artifacts/multiplayer-prototype/windows/dw2003-launcher-multiplayer-prototype.exe`
- The launcher starts `dw2003.exe` beside itself by default; both expected names contain version `0.0.74`. Windows `0.0.73` files are preserved under `windows/archive-0.0.73/`; `0.0.72` remains under `windows/archive-0.0.72/`.
- Android ARM32 update APK: `import-artifacts/multiplayer-prototype/android/dw2003-0.0.74-android-armeabi-v7a.apk`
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

- Latest 21:46 Windows Raider and Android Defender logs both identify build `0.0.65` and show the pair progressed through maps `0x237` → `0x234` → `0x23A`. Android's Defender ghost coordinates change on `0x23A`, confirming local movement, then its log records peer disconnect and matchmaking reconnect. Windows logs record the first Defender pose only, so later pose cadence/age cannot be measured. The logs fit the reported Raider rollback and stale Defender proxy, but do not prove their exact timing mechanism.
- Current source predicts Raider movement while input is active, then reconciles after 7/8 idle ticks. It has no visible input acknowledgement or pose-age check; a coordinate delta over 48 directly assigns the authoritative position, allowing a delayed pose to plausibly cause rollback. Defender rendering uses the newest pose plus a fixed two-tick projection, without a timestamped interpolation buffer, which can plausibly look stale during uneven packet delivery. Fast-forward settings differ (`2x` Windows, `8x` Android), a timing risk that needs real-time multiplayer clocks; the logs do not confirm fast-forward was active during the movement. No log evidence proves transport queues filled.
- Windows crash report in the ZIP is an execute access violation (`-1073741819`), stage 2, file `0x367`, map `0x23A`, with `d3d12core.dll+0x60487` in its stack. It indicates a crash involving the D3D12 path but does not identify the exact failing caller or prove a causal link to ordinary movement delay.
- Historical status at the time of the 2026-12-27 analysis: input acknowledgements, a bounded Defender pose history, and movement diagnostics were proposed but not yet implemented. Later builds added sequence acknowledgements, bounded target-pose sampling, and periodic movement diagnostics. Replaying unacknowledged input, network cadence independent of fast-forward, and queue-drop counters remain open follow-ups.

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
