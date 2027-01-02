# Multiplayer prototype workspace notes

## Branch and current revision

- Active branch: `battle-multiplayer`, branched from `multiplayer-prototype` at `3778934` — Checkpoint Raider authority sync .101.
- Earlier multiplayer prototype base before the movement iterations: `033e76a` — Reduce multiplayer pose delay and rollback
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
- Build `0.0.75` replaces the Raider client's local physical movement plus idle-only reconciliation with the same authoritative-pose history, bounded extrapolation, stale hold, and smoothing path used by the Defender proxy. The original player speed is restored when multiplayer control ends. No relay/server change was required.
- Windows game and launcher and Android ARM32 APK `0.0.75` built successfully. The APK package is `com.al4xdev.dw2003`, versionCode `75`, and its signer SHA-256 matches `0.0.74`, so it updates that installation in place. The `.75` manual video showed no pullback, but still showed occasional walking in place. Windows logs from that same run have RTT around 66 ms, pose age 0–50 ms, low ACK lag, and close authority/render/local coordinates. Repeated authority coordinates with `step=3` suggest the actor can be collision-blocked while its state still says running; the Android Defender log was not supplied to confirm input and collision details.
- Build `0.0.76` keeps the `.75` authoritative position path and changes local Raider animation to require recent authoritative position movement. Facing stays responsive to input. When authority position remains unchanged for 180 ms, the Raider goes idle instead of running in place; steering around obstacles is still required. Windows game and launcher plus Android ARM32 APK built successfully. The APK package remains `com.al4xdev.dw2003`, versionCode is `76`, and the signer SHA-256 matches `.75`, so it updates in place. Manual validation is pending.
- Latest manual result before `.75`: the 52-second `01:35:30` video from `.74` still shows Raider animation with little net progress; the Defender proxy on Windows remains substantially smoother. Windows `game.log` reports deferred reconciliation errors up to `115,-29` pixels while moving, RTT 50–69 ms, ACK lag usually 3–6 (peak 14), fresh Defender proxy samples, and about 60 FPS. This weakens the theory that `.73`'s 600-pixel/s correction alone caused the symptom. The Windows log cannot show the Defender-authoritative Raider coordinates/collision; the matching Android Defender log is needed to separate collision blocks from client rendering delay.
- A Windows execute access violation at `0x0` on map `0x237` was recorded about three seconds after the video ends. Its empty/useful-stack gap does not connect it to the movement issue.

## Local artifacts

- Current Windows client executable: `import-artifacts/windows/dw2003.exe` (0.0.125), with launcher/updater alongside it.
- Windows packages 0.0.126 and 0.0.127 are staged separately under `import-artifacts/windows/`; 0.0.127's launcher/game are extracted in `client-0.0.127/dw2003-0.0.127-windows-x86_64/`. The direct Windows files and active process were left untouched.
- Android update APKs 0.0.127: `import-artifacts/android/dw2003-0.0.127-android-armeabi-v7a.apk` and `import-artifacts/android/dw2003-0.0.127-android-arm64-v8a.apk`; both retain the 0.0.126 signer and package ID.
- Windows package 0.0.128 is staged under `import-artifacts/windows/`, extracted in `client-0.0.128/dw2003-0.0.128-windows-x86_64/`; Android update APKs 0.0.128 are staged for ARMv7 and ARM64. The direct Windows client remains 0.0.125 and was not replaced.
- Windows package 0.0.129 is staged in `import-artifacts/windows/dw2003-0.0.129-windows-x86_64.zip` and extracted under `client-0.0.129/dw2003-0.0.129-windows-x86_64/`. Use its launcher for both Windows test clients. Android remains at 0.0.128; no 0.0.129 APK was staged.
- Windows cleanup build 0.0.130 is staged in `import-artifacts/windows/dw2003-0.0.130-windows-x86_64.zip` and extracted under `client-0.0.130/dw2003-0.0.130-windows-x86_64/`. Android source has matching cleanup changes but its APK remains 0.0.128 until the Windows test is complete.
- Windows VPS server: `import-artifacts/multiplayer-prototype/server/win-x64/dw3-multiplayer-server.exe`
- On 2026-12-29, older Windows/Android client packages, APKs, and archive copies were removed to free disk space. Current direct Windows files are 0.0.125; versioned 0.0.126 Windows and Android packages are staged alongside them. About 2.8 GiB was cleared in total.
- The 23:24 PvP log review found Android's `battle_animations` skip mod enabled; it cut Defender Inferno's multi-hit animation. Client 0.0.125 disables animation cuts during PvP and shows the active player `PLEASE WAIT` after its action reaches the commit/ACK barrier. The logs do not prove the animation cut caused the missing commit ACK.

## 2026-12-30 PvP instant-KO forced-switch recovery; client 0.0.128

The 0.0.127 forced-switch handoff depended on both clients independently having the same knockout event in their FIGHTSTG queues. Instant-death techniques can leave one local prediction without that event; the forced-switch choice then sat pending and both clients stayed at `PLEASE WAIT`. Client 0.0.128 treats the chosen replacement as authoritative for the KO: the receiving client matches the stated fallen party slot, queues the missing remote KO event if needed, and consumes the replacement choice through the existing entrance flow. A stale normal command is discarded when the mandatory switch arrives. Logs now distinguish a turn-ID rejection from a received switch whose local KO prediction differed.

The Defender's runtime commit already synchronizes each member's HP/MP, status bitfield, modifiers, and the stored paralysis/sleep/confusion power values. Ailment event timers and the event queue itself are not serialized, so exact ailment timing is still locally scheduled; the instant-KO recovery no longer depends on matching local RNG/event prediction. Manual two-client validation is still needed with Soul Plumber's Paladin Mode instant death and both player roles.

Windows and both Android ABI builds completed. Android package `com.al4xdev.dw2003`, versionCode 128, uses the same signer as 0.0.127 and updates in place. ARMv7/ARM64 APK SHA-256: `f7b3b226aeb03d0f20ac0fe12f4695177b42e02104bf023c86f4aa0e8b4bef36` / `a01209bfc2916890071804deaab4ed793ebdea38c6d463bb712aaa08a6a8dd0c`. Windows package/symbol ZIP SHA-256: `19b8c78a8e9a35d8c3db273a89076d8eceb8c2ff433d3a97a220f9810d039068` / `4b6c55d00d2b7cc6bcc0d0eb16fc45509974a88d2c2069a0edcb0fb189e042e7`. Package/version/ABI/signature checks, ZIP integrity, manifests, and `git diff --check` passed. Compiler warnings remain from existing project code. No live battle test was run; no server/VPS change is required. The active Windows client/direct EXE were left untouched.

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

- 2026-12-28 follow-up: the 13:51 Raider video and `.76` Windows log show the local actor waiting on fresh `raid.pose` updates; source explicitly sets its speed to zero. Restore immediate local FIELDSTG movement with sequence-associated prediction, then reconcile only after the Defender acknowledges neutral input. This is the control-path difference from the Defender local avatar. Actor ID 2 remains the shared Red Ghost art ID; actor type (`key2`) differs.

- `.77` paired logs (14:12): Android Defender reports Rush floating results while the Raider authority remains at `677,238`, with input ACK/lease still advancing. Windows Raider locally predicts to `1058,507`, then resynchronizes to `677,238`. Root cause: Raider local control kept moving during an authoritative non-FIELD pause. `.78` gates local input on the received FIELD phase and logs phase changes.

- `.78` paired logs/video (14:25): Windows records Raider phase `FIELD -> BATTLE -> FIELD` followed by `spawn synchronized` at `560,253`, which directly explains the pullback on same-map event resume. The attached Android Defender log is `.77`, so the clients were mixed builds. RTT is about 49–66 ms and the phase-adjacent pose is fresh; the visible jump comes from local same-map resynchronization, not unavoidable network delay. Raider local movement already uses native FIELDSTG movement; `.79` preserves that position across same-map resume and clears old prediction samples, keeping hard sync for initial spawn/map rejoin.

- Build `0.0.79` completed for Windows game/launcher and Android ARM32. APK package `com.al4xdev.dw2003` has versionCode `79`; its debug signing certificate SHA-256 matches `.78` (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates that debug-signed install without uninstalling. Build succeeded; multiplayer runtime has not yet been manually verified.

- 14:37 video and Windows `.79` log: reconciliation was deferred while local or ACKed input remained active; deltas reached about `-44,-49` pixels, then the neutral-state path could correct at 600 pixels/second. `.80` begins low-rate correction during movement (30 px/s) and raises it to 120 px/s only when neutral, to avoid a concentrated pullback on release. No new Android Defender log was supplied.

- Build `0.0.80` completed for Windows game/launcher and Android ARM32. APK package `com.al4xdev.dw2003` has versionCode `80`; its debug signing certificate SHA-256 matches `.79` (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates that install without uninstalling. Checksums verified; multiplayer runtime still needs manual verification.
- Matchmaking is role-based FIFO: each new client pairs with the oldest connected waiting peer of the opposite role. The server does not compare map IDs; a matched Defender leaves the waiting queue and cannot be paired with a second Raider simultaneously.

- When a Defender disconnects, the Raider client now restores the map, position, and direction saved at match start before matchmaking retries. A return request waits for an active field event/transition to finish, and map travel is issued once.

- Build `0.0.81` completed for Windows game/launcher and Android ARM32. APK versionCode `81` and signing certificate SHA-256 matches `.80` (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates the existing install without uninstalling. Checksums verified; the disconnect return still needs manual runtime verification.

- `.81` source review: Raider disconnect is handled on the Defender by removing the remote Raider actor/notice; Defender disconnect or local socket loss returns the Raider client to the saved origin. Inn field maps, Velvet Room, and Submarimon riding state send `SAFE`, remove the authoritative actor, and keep the Raider client from teleporting into the restricted area. These cases have not yet been paired-tested on `.81`.


- Paired 14:49 video and `.81` logs: Android input ACKs advanced normally, but the authority Raider stayed at `388,227` across two samples with direction 6 and an active lease. Windows prediction reached `748,286` against that authority pose; correction error reached 359 pixels, with another 202-pixel discrepancy after release. The evidence points to divergent collision movement, not delayed input delivery. `.82` routes the active local Raider through the same one-pixel swept collision movement as the Defender authority. Windows game/launcher and Android ARM32 APK built successfully. APK versionCode `82` and signer SHA-256 matches `.81` (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates in place; checksums verified. Manual gameplay validation remains pending.

- 15:04:51 video / 15:05:36 Android `.82` log: Raider input ACKs progress normally (Windows RTT ~50–59 ms, ACK gap 3–5); remaining rough correction is not explained by a sustained network stall. Android requests `pace 480` for fast-forwarded cutscene/loading work while Windows stays at normal pace. Build `.84` locked fast-forward and fast-loading at transport start until `multiplayer_stop()`. The 15:21:37 run shows that lock lifetime is too long; both settings should resume at `MATCH_READY`.

- Build `0.0.84` completed for Windows game/launcher and Android ARM32. APK versionCode is `84`; its signer SHA-256 matches `.83` (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates the existing install without uninstalling. APK SHA-256 is `d7cd73bf6c422347ee79ed15f49d261e9152474f4b4d86f4d6feaa7fc6a15c2c`. Windows `.83` artifacts and checksums are preserved under `windows/archive-0.0.83/`; `.84` checksums are recorded beside the artifacts.

- The 15:21:37 video and Android `.84` log show the Raider is still pulled at times, though less severely. Android Defender authority ACKs advance while its Raider pose stays near `318,398` through changing input and lease values. Windows reports local positions up to about 96 px from authority; RTT is about 51–56 ms, with ACK-lag spikes of 19–48. This points to authority movement stalling or diverging from local collision prediction, amplified by ACK backlog; the logs do not prove fast-loading alone causes the pullback.
- Build `0.0.85` unlocks fast-forward and fast-loading on `MATCH_READY`; `multiplayer_stop()` remains a disconnect cleanup unlock. Windows game/launcher and Android ARM32 APK built successfully. APK versionCode is `85`; its signer SHA-256 matches `.84` (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates in place. APK SHA-256 is `aa5cc3bde35df4d7a849621a934fb8265941c9903d892240f0a73ef652271b13`. `.84` Windows files are archived under `windows/archive-0.0.84/`; the `.84` Android APK is retained. Manual gameplay verification remains pending.

- Build `0.0.86` applies the AI Raider eligibility rule: no AI Raider on Raider-role clients, and a Defender despawns its AI Raider as soon as a player Raider match becomes active. The AI remains suppressed through that player session, including safe areas and transitions, then resumes under its existing cooldown after the session ends. Windows game/launcher and Android ARM32 APK built successfully. APK versionCode is `86`; its signer SHA-256 matches `.85` (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates in place. APK SHA-256 is `5d708f1f1267e95c6fd8afcbb451345618a56ad90ea85eca3fe0bd0028d27285`. `.85` Windows files are archived under `windows/archive-0.0.85/`, and the `.85` Android APK is retained. Manual gameplay validation remains pending.

- The 15:36:02 video and Android `.86` log show Windows holding normal 1x fast-loading while unmatched: its lock began at frame `785`, the map load happened before `MATCH_READY` at frame `6597` (about 97 seconds later), and Android matched after 8 frames. That was the `.86` policy; `.87` keeps configured speeds during the unmatched queue and locks only after a pair forms.
- The `.86` run still showed movement correction errors: Windows local X differed from authority by up to about 140 px; RTT was usually 55–67 ms with ACK-lag spikes to 19–22. Android authority continued moving. Both clients had automatic cutscene fast-forward requests at different times after `MATCH_READY`, so their field simulation rates diverged. `.87` keeps both speed mods normal throughout the paired session. The one `Raider spawn synchronized` log is the intentional initial map-follow sync; later pullbacks use the ACK reconciliation path. `.87` does not change that path, so manual validation is needed to tell whether equal speed removes the perceived rollback.

- Build `0.0.87` keeps configured fast-loading and fast-forward behavior during unmatched matchmaking. At `MATCH_READY`, both clients lock fast-forward and fast-loading to normal rates for the active paired session; disconnect, contact battle, or local session stop restores configured behavior. Windows game/launcher and Android ARM32 APK built successfully. APK versionCode is `87`; its signer SHA-256 is `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching `.86`, so it updates in place. APK SHA-256 is `a6cc36c502a8214df4717fc39132a23c9a93a41e2f35ec7eaf24a5b5bad11535`. Windows `.86` files are archived under `windows/archive-0.0.86/`; the `.86` APK is retained. Manual gameplay validation remains pending.


- Analysis of the 15:47:55 video and `.87` paired logs found the remaining pullback is not explained by ordinary RTT alone: RTT is mostly 50–80 ms and ACK lag is usually 3–5, before the final 155 ms spike and stale map-transition pose. The user confirmed Wind Dash was off during that test, so Dash is not the cause of the clip. `.88` was built as a Wind Dash synchronization experiment but was not manually tested; its Android versionCode is `88`, its signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches `.87`, and its APK SHA-256 is `22baf51904cd2663ca15fc9b7e9ccf98e067b27c235000d685fc8720bd0715e`. `.89` disables Dash during matched Raider play, replays unacknowledged local movement deltas from the Defender's ACK pose through the shared collision sweep, and applies residual correction through that same collision sweep. When history is incomplete, it skips correction until it can replay instead of applying an unanchored position change. Build and APK update verification for `.89` are recorded in the following entry; manual paired gameplay validation is still required.

- Build `0.0.89` completed for Windows game/launcher and Android ARM32. The APK reports versionCode `89`; signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches `.88`, so it updates in place. APK SHA-256 is `8f83852df5e3831d57bb7b6a915555a10631484d9455642dfb9752a480d2b61a`. Windows `.88` artifacts are archived under `windows/archive-0.0.88/`; `.88` APK is retained. The input replay reconciliation and matched Raider Dash lock need paired manual validation.

- The `.89` Android Defender log ACK advanced to `5377` and its Raider authority kept moving. The Windows crash report from the same run shows the Defender proxy render within 0–5 px of its received target, while local Raider position diverged by up to about 148×235 px. Every sampled ACK correction was skipped as `input history unavailable`. `.90` replays only through the latest input already simulated by the local actor, excluding the newest sent input that may not have reached the actor update yet; diagnostics now report sent/predicted sequence and the first missing history sequence. The matching Windows crash report also records an execute access violation at PC 0; its saved text has no resolved caller, so the crash needs separate follow-up.

- Build `0.0.90` completed for Windows game/launcher and Android ARM32. The APK reports versionCode `90`; signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches `.89`, so it updates in place. APK SHA-256 is `e9d480c51119fe4db7e8c259c1dbb1c915421490d950039b7336890569c93903`. Windows `.89` artifacts are archived under `windows/archive-0.0.89/`; `.89` APK is retained. Paired movement validation remains pending.

## 2026-12-28 `.91` Raider proxy collision diagnosis

The `.90` pair still diverged with input replay active. In the Windows sample, the Defender proxy was at `(544,676)` and local Raider at `(543,690)`, while Raider authority was `(611,564)`. The local view was within 1×14 px, but authority was 67×112 px away. Defender-side contact requires both axis gaps to be at most 20 px after the chase delay, so the authoritative Android client correctly did not start battle. ACK correction errors remained large (for example `68,-105` and `43,-132`) despite `replay=1`; ordinary RTT was about 50–70 ms.

Root cause: the Raider client creates its interpolated Defender preview as a `key2=1` NPC actor, and FIELDSTG includes `key2=1` actors in its collision-box cache. The Android Defender is the real `key2=0` player actor and is absent from that cache. Raider prediction on Windows can therefore collide with the preview while Android authority does not collide with its local Defender. `.91` excludes only the remote Defender preview during matched Raider movement/replay collision probes; map collision and other NPC collision remain enabled. Build and paired manual verification are pending.

The Android log records speed lock before the pair and later touch-pad fast-forward toggle events, but no actual `fast-forward: on` after the lock; Windows likewise logs fast-forward off at lock. The configured speed lock appears to have prevented those UI requests from changing simulation pace in this run.

- Build `0.0.91` completed for Windows game/launcher and Android ARM32. The APK reports versionCode `91`; signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches `.90`, so it updates in place. APK SHA-256 is `5ef1812957c2f4a1c51daa407e88de373291f51cb1316fbce81522d32d58e541`. Windows `.90` artifacts are archived under `windows/archive-0.0.90/`; `.90` APK is retained. Paired collision and battle-contact validation remains pending.

## 2026-12-28 `.91` manual result and `.92` reconciliation

The 16:42:51 video and 16:44:41 Android log show `.91` still dragging during active movement. Windows ACK replay errors reached about 220×145 px while RTT stayed around 49–68 ms and ACK lag was usually 3–6, so relay delay does not explain the main movement error. At rest, Windows local Raider and authority both reached `(506,675)`. The latest Defender proxy pose was `(540,624)`, 34×51 px away; battle requires both axes within 20 px. The final 2–4 seconds had stale pose ages, ACK lag 133–253, and peer disconnect, which can explain a final freeze. The Android authority log continues to ACK through 4786 and ends at `(506,675)`.

This confirms the Raider's live local prediction is what diverges while moving; after correction it settles to the Defender-side Raider authority. The Defender proxy is a separate received stream and becomes stale only during the late disconnect. The `.91` change that excluded the proxy from Raider collision probes was not sufficient. `.92` replaces replay of cached local position deltas with direction-based movement re-simulation from each ACK pose, using FIELDSTG's map movement step and swept collision. Paired gameplay validation remains pending.

- Build `0.0.92` completed for Windows game/launcher and Android ARM32. APK versionCode `92`; signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches `.91`, so it updates in place. APK SHA-256 `b5e6e3a1736494ef1d2e19ffc35d8c184aba0496f99fcf438841c26801d681b1`. Windows `.91` artifacts are archived under `windows/archive-0.0.91/`; the `.91` APK is retained. Paired input-replay validation remains pending.


- `.92` manual test: video `2026-12-28 16-59-54` shows some movement progress but continued pullback. Windows recorded 79 ACK correction samples, up to 164×111 px, with RTT 50–120 ms (mostly 50–80 ms) and ACK lag 3–16. Android authority kept acknowledging Raider input until the Windows client ended the session.
- The Windows Raider ended this run because its local invasion lifetime expired at frame 24075. Its saved origin was map `0x234`; it followed the Defender through `0x230`, `0x23F`, and `0x23E`. The lifetime-expiry path had omitted origin-return scheduling, unlike peer disconnect. The Raider now schedules origin restoration on either event and holds matchmaking until the return finishes. UDP would not correct the measured FIELDSTG movement divergence by itself; keep movement architecture as the next separate issue.

- Build 0.0.93 completed for Windows game/launcher and Android ARM32. APK versionCode 93; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .92, so it updates in place. APK SHA-256 aaa1f84f50e3687d49afc37371d6b7360cbf5a82796e86bd5faef8bf6fa1332d. Windows .92 artifacts are archived under windows/archive-0.0.92/; the .92 APK is retained. The lifetime-expiry return change is ready for manual paired verification.


## 2026-12-28 .94 split authority and Raider visual prediction

The Raider client now keeps its FIELDSTG actor at the latest Defender-authoritative pose. ACKed local directions are replayed only to calculate a separate render/camera position, capped to 8 pixels per axis from the estimated authority pose and eased at 360 pixels/second. This offset affects drawing and camera follow only; local collision, field interactions, and the Defender-side contact/battle check continue to use the authoritative actor. Initial spawn and map rejoin still synchronize at the received pose. If replay history is unavailable, the visual predictor holds its last position rather than moving the FIELDSTG actor.

The new diagnostic records both authority and visual coordinates, their offset, input/ACK direction, pose age, ACK lag, and RTT. Manual paired movement and contact validation remains required. Test continuous movement, releasing input, turns near walls/trees, and contact; confirm the visible offset stays bounded and battle starts from the Defender-authoritative contact.

- Build 0.0.94 completed for Windows game/launcher and Android ARM32. APK versionCode 94; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .93, so it updates in place. APK SHA-256 ef7daac36da9935dd338c9b8c3e46d865ac1928b61fe3d348cc08e968747e09e. Windows .93 files are archived under windows/archive-0.0.93/; the .93 APK is retained. Manual movement/contact validation is pending.


## 2026-12-28 .95 authority-bounded Raider visual prediction

The Raider client's FIELDSTG actor and contact checks continue to use the latest Defender-authoritative Raider pose. Review of `.94` found its 8-pixel visual cap was centered on an RTT-extrapolated pose, so the drawn Raider could exceed that offset from the actual gameplay actor. `.95` anchors and clamps the visual position to the latest raw authority pose, including after easing and at draw/camera access. The rendered Raider therefore stays within 8 pixels per axis of the position used by FIELDSTG collision and interactions. The Defender's local actor and its battle contact check are unchanged. The Defender avatar preview on the Raider client remains a separate network-smoothed stream and can still lag; screen contact may differ briefly from the Defender-side authoritative contact. Paired movement and contact validation is still required.

- Build 0.0.95 completed for Windows game/launcher and Android ARM32. APK versionCode 95; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .94, so it updates in place. APK SHA-256 2fc07689cd16488fdb3de7d1c07366afe1a2acb59500334e10a3326ce8e54705. Windows .94 files are archived under windows/archive-0.0.94/; the .94 APK is retained. Manual movement/contact validation is pending.


## 2026-12-28 .96 adaptive Raider render lead

The Raider client now lets collision-safe input replay move the rendered Raider up to 16 pixels total ahead of the latest raw Defender-authoritative pose while the Defender is far away. The lead tapers linearly from 16 to 0 pixels as the fresh Defender preview closes from 72 to 24 pixels on the larger axis. If that preview is stale or on another map, the conservative 8-pixel base cap applies. Lead is limited by the combined X/Y offset, so diagonal prediction cannot exceed the configured total. The visual predictor eases toward authority when replay history is unavailable or the lead cap shrinks. The FIELDSTG actor, collision, map transitions, Defender-side contact, and battle authority remain unchanged.

Windows logs now include lead_cap, defender_gap, and replay alongside visual offset, ACK lag, pose age, and RTT. Paired manual testing is required for steady movement, turns, releasing input, approaching contact, and stale Defender samples. Check that input feels lighter while far away, eases back near contact, and battle still starts from the Defender-authoritative positions.

- Build 0.0.96 completed for Windows game/launcher and Android ARM32. APK versionCode 96; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .95, so it updates in place without uninstalling. APK SHA-256 923f2da67c7303d5eb4381e2ecbdbd2523236d4efa8a5130e5b9de8606997e62. Windows .95 files are archived under windows/archive-0.0.95/; the .95 APK is retained. Adaptive visual lead behavior needs paired manual validation.


## 2026-12-28 .97 immediate Raider visual input

The .96 paired run keeps the Defender authoritative Raider moving and reaches contact. Its matching Windows log reports median RTT about 64 ms and median ACK lag 5, with one ACK backlog of 71 and repeated rendered offsets of zero while local input is active. The Raider client now predicts the newest sent input that has not yet been simulated by FIELDSTG, using the same swept collision movement as authority. If ACK replay is unavailable, the render-only position continues to apply the current held direction from its previous visual position, within the existing adaptive 16-pixel envelope. Releasing input or approaching a fresh Defender sample still eases the image toward authority. The actor position, collision, map state, and Defender-side battle/contact logic do not change.

The diagnostic now includes input_tail to show when this local visual movement supplied a step. Manually compare steady movement and turns in open space, near trees, during input release, and near contact. The Android Defender log confirms movement and contact; the Windows Raider game log is needed to evaluate input_tail, replay, ACK lag, and visual offset during the same manual run.

- Build 0.0.97 completed for Windows game/launcher and Android ARM32. APK versionCode 97; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .96, so it updates in place without uninstalling. APK SHA-256 b60624f1c2accbd3b264288b16b00c559a40e09251e72e55dcd71a70aa8e2bca. Windows .96 files are archived under windows/archive-0.0.96/; the .96 APK is retained. Input-tail prediction still needs paired manual validation.


## 2026-12-28 multiplayer .98 map-transition follow-up

Built .98 on `multiplayer-prototype`. Android now waits off the stale original-map actor during Raider rejoin and accelerates only CD data reads during a paired transition; fast-forward and game pace remain locked during the whole match. The Android .97 log shows a real SIGSEGV immediately after requesting map `0x237` while the local map remains `0x23F`; manual Android rejoin validation is still required. Windows AI Raider contact/battle worked before the user force-closed the app, so its `.152110` report is not treated as a game crash. The separate Windows `.151927` D3D12 report remains uncorrelated.

Artifacts: `import-artifacts/multiplayer-prototype/android/dw2003-0.0.98-android-armeabi-v7a.apk` (APK SHA-256 7796f100ab0cc42138fc12e70751738d01134710b4112ef24213cdebff7972a5; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d, same as .97 for in-place update); Windows game `import-artifacts/multiplayer-prototype/windows/dw2003-multiplayer-prototype.exe` (SHA-256 52c29118cadd5047fb1c617035d547db0938f2c71b1e8a4b3c717dffc6717e38); launcher is beside it. Previous .97 Windows files are preserved in `windows/archive-0.0.97/`. Manual paired validation is pending.

## Multiplayer Raider interaction lock

The Raider client is now blocked from talking to NPCs, opening field spots/items, activating map-event triggers, opening the field menu, or invoking port-provided NPC screens while its saved original-map location is active. Movement and Defender-directed map rejoin remain enabled. The lock ends only after the Raider is restored to its original map and position. Build .99 completed; APK signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .98 for in-place update. APK SHA-256 eceb183e112d153d29dbfa45ef5e3e283b6aefd212a96757c5a02d9459eda25e, Windows game SHA-256 a3e7d5d68f9014dc9a17d8a4d465aad05af35f293fbf44aec1124a66a270bf43. Paired manual validation is pending.

## 2026-12-28 Android .98 log review

The 22:51 Android export bundles a SIGSEGV report from build .97 (`7064675`) at the stale rejoin sequence from map `0x23F` toward `0x237`; it is not a crash from the later .98 sessions in the same archive. The .98 sessions continue across maps and reach Raider contact/battle. Several peer disconnects occur before the last successful pairing, but the Android log does not identify their source. This is the checkpoint before further multiplayer battle work.


## 2026-12-28 Raider movement follow-up

After .99, the Android Defender log shows a stable chase with mostly 50–90 ms RTT, followed by a peer disconnect and many immediate match/disconnect retries. The log cannot name which peer or relay ended those retry sessions. The Raider client's code was resetting its local actor from every authority pose while drawing a separately capped visual prediction. The follow-up removes that per-frame reset and render-only replay: local Raider movement now uses the ordinary collision-tested FIELDSTG actor, while the Defender continues to move the authoritative Raider from received input. Initial spawn/map rejoin remain one-time alignments; contact/battle authority remains on Defender. Pair stability and intermittent field sprite color remain unresolved pending Windows-side evidence and paired manual validation. Windows and Android ARMv7 .100 builds are complete. Android versionCode is 100 and its signer matches .99 for in-place update; APK SHA-256 is b58d71fe78d13a723919adafc756f043e8582a8d35cde017828f06812719396f. The .99 Windows and Android files are preserved. Paired manual testing is pending.

- Paired .100 test (23:40/23:43 videos): map 0x23C spawn aligned at 1195,1014, then Raider local movement diverged 400–788 px from Defender authority despite fresh poses, 55–61 ms RTT, and low ACK lag. This explains the missed contacts; battle checks use Defender authority within 20 px on each axis. Restore the previous authority reconciliation plus bounded smooth local render prediction for .101. Windows was force-closed by the user, not classified as a game crash. Windows and Android ARMv7 .101 built; APK versionCode 101 and signer matches .100. APK SHA-256 255cb7d0ef8a4b7c49008cee19baa307e12bb5fd8f524092430e04940c71967c; Windows game SHA-256 d7d3f7844fbf72cafa44e66fb6883eabce87f96bbfd26447af9c6784bfa828bc. Paired manual validation is pending.

- Reviewed the 23:54:56 .101 video: field movement and map changes look steadier, with no obvious large pullback or long walk-in-place. It shows one viewpoint and no clear battle start, so paired contact validation remains useful. User says the build is much better and approved pushing this checkpoint.

## 2026-12-29 `battle-multiplayer` transport foundation

The active branch is `battle-multiplayer`, based on `3778934` (`Checkpoint Raider authority sync .101`). The client protocol is v2 on Windows and Android, with resume-token auth framing plus builders/validators for offer, roster, and READY. The v2 relay reserves an active battle pairing for 60 seconds and can resume it with the same role token; v1/v2 queues remain separate.

The client now contains disconnect lifecycle hooks: same-pair token reconnect, a 60-second FIGHTSTG/input pause, and role-specific timeout routing. PvP is not playable yet because contact offers, runtime party exchange/READY, battle entry, synchronized turns/commits, and result handling still need to be connected. The VPS has since been updated with the v2/UDP server; full PvP battle build/runtime validation remains pending.

### Work to do

1. Keep battle modes isolated with an explicit context for ordinary single-player, AI Raider, and human-versus-human Raider battle. Preserve the existing single-player and AI Raider entry, combat, save, and Game Over paths.
2. Trigger PvP only from the Defender-authoritative same-map contact check. Add a distinct multiplayer entry point that keeps the peer session alive and locks both field clients while the battle offer, party exchange, and READY handshake complete.
3. Exchange each player's own active Digimon party as a validated, read-only snapshot. Show the same Raider roster on both devices and the same Defender roster on both devices; do not copy remote party data into either local save.
4. Reuse the existing battle UI and speed/event turn queue. The player who owns the active Digimon sends that turn's command; the other client waits. Make the Defender the proposed coordinator for validating turns, resolving combat/RNG once, and sending committed state to the Raider. Add battle IDs, turn IDs, and sequence checks to prevent duplicate or stale commands.
5. Connect the PvP contact/turn path to the disconnect hooks. During active PvP, preserve the last committed state and pause turns/input for a 60-second grace. Reconnect only to the same pairing. Raider timeout returns Defender to the contact map; Defender timeout returns Raider to its original map without Game Over. Actual combat defeat keeps its role-specific outcome.
6. Decide before implementation which battle costs/rewards persist (HP/MP, status, items, experience). Persist only each client's own Digimon data; never write the remote snapshot.
7. Complete typed turn/command/commit/result payloads and connect the battle runtime to the existing v2 relay reservation and resume hooks. Reconnect must recover the same peer and battle state, never general matchmaking. Keep the VPS out of combat simulation and preserve Windows/Android game-thread safety.

### Acceptance checklist

- Offline single-player and AI Raider encounters behave exactly as before.
- A human-vs-human battle begins once, only after Defender-authoritative same-map contact and both clients are READY.
- Each player's roster and battle state match on both screens; only the active owner's client can submit a valid turn.
- Raider defeat restores the original map without Game Over; Defender defeat enters normal Game Over.
- Setup disconnects abort cleanly. Active-battle disconnects pause for 60 seconds and resume the same battle if the peer reconnects; on timeout, Raider loss returns Defender to the contact map, while Defender loss returns Raider to the original map and despawns it. Disconnects never count as combat defeats.
- Test contact alignment and battle flow on paired Windows and Android clients after the field checkpoint is confirmed.

Open rules to confirm while implementing: whether turns follow the existing speed queue (planned) or must strictly alternate by player, and which normal battle rewards/costs should persist.


## 2026-12-29 battle disconnect implementation status

The `battle-multiplayer` client has disconnect hooks that preserve the token and battle memory, pause FIGHTSTG turn processing and input for up to 60 seconds, reconnect to the reserved peer, and route timeout aborts by role without a defeat/Game Over. The PvP entry and turn scheduler still need to call the public begin/active hooks and send typed battle messages; the current AI contact battle is unchanged, so end-to-end disconnect behavior is not yet testable. Deploy the v2 relay before testing. No build or paired runtime validation has been run.

PvP battle music must match the existing AI Raider BGM (`RAIDER_BATTLE_MUSIC`, `0x60880000`); disconnect handling leaves it unchanged.


## 2026-12-29 battle protocol/outcome follow-up

Added validated turn-owner and action-command wire fields for battle protocol v2, and separated PvP abort/defeat cleanup from the AI Raider defeat path. Disconnect or setup abort returns the Defender to the contact map and the Raider to its original map; losing as a human Raider does not invoke Game Over. PvP setup selects the existing AI Raider BGM `0x60880000` in the battle frame hook before WFIGHTMN loads its bank; the AI Raider track itself is unchanged. The game runtime still does not start PvP from field contact or replicate turns/commits, so this is not ready for battle acceptance testing. Manual paired Windows/Android checks remain required once the full path is wired.

- 2026-12-29: clarified the manual movement test: launch two Windows clients on this PC, both connected directly to the VPS. Hybrid transport sends only `raid.input`, `raid.pose`, and `raid.target` over UDP; auth, matchmaking, reconnect, battle, and results remain on WebSocket/TCP. UDP uses the paired session resume token, a separate configurable server port (default UDP 7444), ACK/heartbeat registration, and TCP fallback. Open TCP 7443 and UDP 7444 on the VPS before the user test.
- UDP transport validation: .NET server Release build succeeded with 0 warnings/errors; Windows `dw2003.exe` built successfully at `build/port-win/dw2003.exe` after fixing a Winsock parameter type. On 2026-12-29 the user deployed the server to the Windows VPS using `update-vps.ps1`; the script reported a healthy server (PID 4764 for that run) on TCP 7443 and UDP 7444. The user then tested two Windows launcher clients connected to the VPS and reported movement was noticeably better and more synchronized. This was a user-observed result; no client logs were supplied to verify the UDP handshake details.
- Android UDP Java/JNI bridge is present in source (`DatagramSocket` in `Dw3Activity.java`, exposed through `android_entry.c`) for movement packets. On 2026-12-29, ARMv7 and ARM64 APKs were built as version 0.0.102 test packages with application ID `com.al4xdev.dw2003.udp`, signed with the local debug key (its signer was later confirmed to match `.101`). This separate application ID lets the UDP test app coexist with the installed production app; it is still not an in-place update. APK SHA-256 values: ARMv7 `321bbdb5f304787843045785ec7326792465fead97e0d0c7e666410893b85dd6`, ARM64 `df5480d6b6c2743cc0e235e4c69e6e0d640c2ced366528c7f41f57f3d13db794`. Android gameplay validation remains pending.

- Windows 0.0.102 with the `TARGET FOUND` fix is flattened directly into `import-artifacts/multiplayer-prototype/windows/`: current game/launcher/updater EXEs, PDBs, mods, and package ZIPs are at the folder root. Current ZIP SHA-256 `8e8c8c652d6234f3c0cf3d62175e47abe0367a106314c2adc1a3b2178b41b272`; symbols ZIP SHA-256 `df694d285146bc189abc9d5fa98402171b8b8ea152e97c6837016a5cc4d820ed`. Existing historical archive folders were not changed.
- Added `multiplayer/server/scripts/update-vps.ps1`: clean-tree guarded branch fetch/pull, self-contained server publish, TCP/UDP Windows Firewall rules, executable backup, controlled restart, health check, and previous-executable rollback if startup fails. Provider firewall still needs UDP 7444 opened separately.


## 2026-12-29 Target Found join banner and matching .102 builds

The Raider-side blue `TARGET FOUND` window was opened when the local avatar first became the Red Ghost, before the initial authoritative map/spawn synchronization necessarily completed. The normal 200/240-frame toast timer started immediately, and map transitions correctly discard the old heap-owned `MessageWindow` pointer. This could make the notice disappear during the join while the match itself remained active.

`player_raider_notice_update()` now holds and recreates the join notice on the current map heap while the matched Raider has `multiplayer_remote_spawn_sync_pending`. Once a fresh authoritative pose completes initial spawn alignment and clears that flag, the existing short toast timer starts. No `MessageWindow` pointer is kept across map heaps. The game C path is shared by Windows and Android.

Windows game `dw2003.exe`, launcher `dw2003-launcher.exe`, updater, symbols, mods, and package ZIPs with this fix are placed directly under `import-artifacts/multiplayer-prototype/windows/`; ZIP SHA-256 `8e8c8c652d6234f3c0cf3d62175e47abe0367a106314c2adc1a3b2178b41b272`. Android ARMv7 and ARM64 0.0.102 APKs use application ID `com.al4xdev.dw2003`, versionCode 102, and the same signer SHA-256 as .101 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so they can update .101 in place. APK SHA-256: ARMv7 `012a1cee2cf9237dffedfbf93a79a78b6b543ef43a1cac9f85506071d164e9e4`; ARM64 `bb0ec5657125a859a3acdd20b12bdf13a87e236be6cba7e8e787ac275df7774e`. Windows and Android builds succeeded; paired gameplay validation of the banner timing remains pending.


## 2026-12-29 Raider rejoin after disconnect

The rejoin failure came from one shared incoming frame watermark for all raid messages. Defender map/phase state travels over reliable TCP, while `raid.pose` and `raid.target` travel over UDP. UDP can arrive first with a higher frame number, causing the later TCP `raid.state` frame to be discarded as stale. Since the Raider only sets its destination map from `raid.state`, it could remain on its origin map after a new match while the interaction lock stayed active for the paired Raider role.

Incoming freshness is now tracked separately for `raid.input`, `raid.state`, `raid.pose`, and `raid.target`. Per-type sequence checks still drop reordered old packets within each stream, while a UDP movement packet can no longer suppress TCP map state. The existing interaction lock remains active during a valid Raider session and is released through the existing origin-return lifecycle.

Windows game/launcher and Android ARMv7/ARM64 build 0.0.103 completed. Windows .102 direct executables and checksums are preserved in `windows/archive-0.0.102/`; the versioned .102 package ZIPs remain in place. APK versionCode 103 signer was verified against the corresponding .102 APK for both ABIs, so both install as in-place updates. Windows game SHA-256: `9934ccc5acf4dc6023494be50042807b684fd94a073c335036720770eae10f9d`. Android ARMv7 SHA-256: `95a6906c4f1a71b46fe530440aa5fc5be314a72b4a24895c3cbb957571b80537`. Android ARM64 SHA-256: `b6468d1d87ada07b57c7d85a32a3d1da75c4e7de6ba24d11949e14c2b3865e8b`. Paired disconnect/rejoin gameplay validation remains pending.


## 2026-12-29 Player Raider priority over AI Raider

A Defender paired with a player-controlled Raider despawns and suppresses its AI Raider, but the AI five-minute interval was left unchanged. If that interval had already expired, ending a human contact session allowed the AI to spawn immediately, reducing the chance for the player Raider to requeue and pair again.

While a Defender has an active Player Raider match, AI suppression now also marks the AI cycle as already used and resets its interval to zero. When the human session ends, the AI must wait its normal five-minute cooldown before spawning again, leaving time for matchmaking to pair the next Player Raider. Existing behavior still suspends the player Raider while the Defender is in an Inn, Submarimon, or an AI Raider battle; it resumes on a normal field. An AI battle already in progress completes before the player Raider enters the field.

Windows game/launcher and Android ARMv7/ARM64 build 0.0.104 completed. Windows .103 direct executables and checksums are preserved in `windows/archive-0.0.103/`; earlier versioned packages and APKs remain in place. APK versionCode 104 signer was verified against the matching .103 APK for both ABIs, so both install as in-place updates. Windows game SHA-256: `1105c8b1d94169988183e70298f27c29fde13bb1d658f58a30d24bffd50c669a`. Android ARMv7 SHA-256: `3a0a01a404850271483f05052ef2d127916f82c985f8b6248a68d44eadfada8c`. Android ARM64 SHA-256: `c593aec5d00ffbb2b9a4c86efa02693db22d2f482f64884fccc0621e7ccc6942`. Manual repeated-pairing and AI cooldown validation remains pending.


## 2026-12-29 Raider matchmaking and join status

The Defender now restarts the AI Raider's normal five-minute cooldown while a Player Raider match is active. This prevents an already-expired AI timer from firing immediately when a human contact battle closes its socket, and gives the next Player Raider time to pair. The AI remains suppressed while matched; if an AI Raider battle is already underway, the Player Raider field actor waits until that battle ends. Inn and Submarimon safe phases still hide/suspend the Player Raider without teleporting into those areas.

The Raider join banner now says `CONNECTING TO TARGET` while the destination map is unknown or the local map has not reached the Defender's map. It changes to `TARGET FOUND` only after the local map matches the Defender map, and remains visible through the first authoritative spawn synchronization.

Windows game/launcher and Android ARMv7/ARM64 build 0.0.105 completed. Windows .104 direct executables and checksums are preserved in `windows/archive-0.0.104/`; previous APKs remain in place. APK versionCode 105 signer was verified against the matching .104 APK for both ABIs, so both install as in-place updates. Windows game SHA-256: `ec6dcc5af7b0025b23f6d31cd86b46d3f0f627c6b601aa6eff89476ecf242834`. Android ARMv7 SHA-256: `45575f28f1eaccbb58a01bd92ecb6a053ebef907d8c46dc080a11c008adbdda5`. Android ARM64 SHA-256: `28e53c8f2b6029b860528ea43b3f5a97a9b034a25399d090cf038165dff11ba2`. Repeated pairing, safe-area, AI-battle, and banner timing need manual validation.


## 2026-12-29 Raider matchmaking and join status

The Defender now restarts the AI Raider's normal five-minute cooldown while a Player Raider match is active. This prevents an already-expired AI timer from firing immediately when a human contact battle closes its socket, and gives the next Player Raider time to pair. The AI remains suppressed while matched; if an AI Raider battle is already underway, the Player Raider field actor waits until that battle ends. Inn and Submarimon safe phases still hide/suspend the Player Raider without teleporting into those areas.

The Raider join banner now says `CONNECTING TO TARGET` while the destination map is unknown or the local map has not reached the Defender's map. It changes to `TARGET FOUND` only after the local map matches the Defender map, and remains visible through the first authoritative spawn synchronization.

Windows game/launcher and Android ARMv7/ARM64 build 0.0.106 completed. Windows .105 direct executables and checksums are preserved in `windows/archive-0.0.105/`; previous APKs remain in place. APK versionCode 106 signer was verified against the matching .105 APK for both ABIs, so both install as in-place updates. Windows game SHA-256: `e94f201be0781185f44226683a25d562697fa343c30d552aaa5f795df3a2d39f`. Android ARMv7 SHA-256: `a96a0c8450d11abc7db0ccef9de7a4552ce7e95e75fd93f99c14a6e255994863`. Android ARM64 SHA-256: `b4b0f681652e3fb6678ef81fd6740f89f4d34507e2cbd119247871a9a0020677`. Repeated pairing, safe-area, AI-battle, and banner timing need manual validation.


## 2026-12-29 Player Raider has no spawn cooldown

Player Raider eligibility is controlled by the active matched session and Defender state. The Raider must appear as soon as the Defender is on a normal field, with actor creation retried if FIELDSTG temporarily cannot create it. Entering an Inn, Submarimon, or a battle still hides/suspends the field actor; leaving those states resumes immediately. The AI Raider keeps its own five-minute cooldown, including its Inn behavior. A failed Player Raider actor spawn can no longer inherit that AI timer and silently wait up to five minutes.

The Inn path itself keeps the multiplayer transport and matchmaking session active: the Defender reports `SAFE`, and normal field play reports `FIELD` on return. The relay has no AI-based matchmaking cooldown. If the Player Raider still fails to appear after this change, the next diagnostic should be whether the clients reached `MATCH_READY` and whether the Defender returned to `FIELD` in the log.

Windows game/launcher and Android ARMv7/ARM64 build 0.0.107 completed. Windows .106 direct executables and checksums are preserved in `windows/archive-0.0.106/`; previous APKs remain in place. APK versionCode 107 signer was verified against .106 for both ABIs, so both install as in-place updates. Windows game SHA-256: `af323888540547a43988923e13d75f2a28d8fad03e3f360bfc800104af004343`. Android ARMv7 SHA-256: `d7c43af5a08a5ab48709da0b6ec5395b333a9e6e70623b1546c78f0e3213653a`. Android ARM64 SHA-256: `6df37c9d55327952cf9d59cf69192e6daeb0e12dd40a8420b74902080baa802e`. Manual Inn exit, Defender eligibility, actor spawn retry, and AI cooldown validation remains pending.

## 2026-12-29 VPS movement relay crash investigation

A VPS log showed the UDP relay's TCP fallback racing a WebSocket close. Kestrel raised `OperationCanceledException` with inner `ObjectDisposedException` from `RaidPeer.SendTextAsync`; the unhandled background-service exception triggered `StopHost` and shut down the server, which would prevent all new connections until restart. The relay now drops expected send failures for a disconnected peer while preserving normal host cancellation. Rebuild/redeploy this server change, then verify that a client disconnect no longer stops the VPS process and that a new client can still pair. This explains connect failures after host shutdown but does not prove the initiating matchmaking issue.

## 2026-12-29 Server-only matchmaking reconnect fix

Keep clients at .107. The server's old field disconnect path reused a Defender WebSocket after sending `match.peer_disconnected`, while the shipped client closes that WebSocket and reconnects. The server now closes both ends of a field pairing through the existing transport-disconnect lifecycle; battle-active disconnects still keep the 60-second resume grace. This is a server-only source change. Build/redeploy the server and confirm repeated .107 pairing stays stable; inspect the new `RaidWebSocket` role log alongside client logs if a disconnect recurs.

## 2026-12-29 WebSocket heartbeat for existing Windows .107 client

Kestrel showed repeated WebSocket lifetimes of 9.8–9.9 seconds. The existing Windows WinHTTP transport sets a 10-second receive timeout; the server heartbeat was 20 seconds. The server heartbeat is now a ping every 4 seconds with a 5-second pong timeout. This is a server-only compatibility adjustment; keep Windows and Android clients at .107. Build and run the server in foreground on the VPS, then verify the new `RaidWebSocket` disconnect-role log and that connections remain open past 10 seconds.

## 2026-12-29 Inn exit pairing retry and client build 0.0.108

A Defender state send can fail transiently when the transport queue is unavailable. Previously the client cached the new map/phase before checking `dw3_mp_transport_send()`, suppressing retries until a later transition. It now updates the cache only after enqueue succeeds and retries from subsequent field frames. Movement synchronization is unchanged: `raid.input`, `raid.pose`, and `raid.target` still use UDP; `raid.state` uses WebSocket/TCP.

Server commit `64dba8c` adds .107-compatible text heartbeats and disconnect diagnostics; client commit `dbd63d9` retries Defender state until its TCP queue accepts it. Windows WinHTTP now has no idle receive timeout.

Built Windows and Android client version 0.0.108. Windows package SHA-256: `2330b4a0c745fb4d442082bca6d19902d743ec60bf40915713219bc8268abad6`; symbols package SHA-256: `8930b78a6f01768f1c3429117b25b836d17c114379b4d2557d75aebcb95b180a`. Android ARMv7 APK SHA-256: `4c2a7f63473920f8a7bcbd74135cbcbf048c15f814d66b5f5114db14d0bcde05`; ARM64 APK SHA-256: `1a441c1ecd24a5523c8ba0640f9e327da88ac492c78ac551371df8168fceb476`. Both APKs have versionCode 108, package ID `com.al4xdev.dw2003`, and the .107 signing certificate. Existing Windows direct files were preserved under `import-artifacts/windows/archive-before-0.0.108/`; older APKs were retained. Build validation passed; paired gameplay test after leaving an Inn is still pending.

- Raider matches now wait for an explicit confirm: the lower notice changes between `CONNECTING TO TARGET`, `TARGET BUSY - WAIT`, and `PRESS <mapped confirm> TO ENTER WORLD`. A press sends `raid.join` over TCP; the Defender only activates the Player Raider after that message. Movement packets remain on UDP; server source does not need an update. Use matching updated clients on both roles.
- Windows build 0.0.109 is staged under `import-artifacts/windows/`; the prior direct files are saved in `archive-before-0.0.109/`. Package SHA-256: `dab446baf1d7104872fed2bf525bc83cd74e43cdef3549c9acb2486db48c42f2`; symbols SHA-256: `0d4fd34c7e1e0334d05c43ada97b369701129185e971e1e31389f5db7ac07536`; game SHA-256: `3932c05a260bc4fb5141d4291f89a09f169cf067e9aa19851f6dd4c9c80291df`.
- Android 0.0.109 ARMv7/ARM64 APKs are staged under `import-artifacts/android/`, package ID `com.al4xdev.dw2003`, versionCode 109. The local debug keystore fingerprint matches the .108 APK signer `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, preserving in-place update compatibility. ARMv7 SHA-256 `4cd0fc7b4952f31a621fedf20401279d5a3029f1c4059deb7f20221ccc6e58c8`; ARM64 SHA-256 `3b2ed4872823eb36f0457b4980c98587e9a5c85972a4350cb8ca873128a29686`. Paired gameplay validation remains pending.

## 2026-12-29 Superseded 0.0.110 reconnect diagnosis candidate

The first .110 candidate pursued a missing `raid.battle.result` as the cause. A follow-up path review showed that the active player-Raider contact path stops the field transport before the existing AI-handled battle; the PvP battle entry/turn hooks are not wired yet. The .110 candidate is superseded and should not be used to validate this reconnect issue.

Windows client 0.0.110 built and passed package GUI-subsystem, manifest, and import checks. Game EXE SHA-256: `838397a7eeb287530ead43503c41e5255f08181f5cc2ffbd6505c2e8115c1b41`; package SHA-256: `a0f082f9aeb328431ef8da564ef174888cc7f03bbc5ebcd1a479bd139251dce2`; symbols SHA-256: `fe0f9cbb1e24ba05e1c217110479e6f6ff685d4cdbd7f4e0312395df6a2b00b4`. Direct Windows files are in `import-artifacts/windows/`, with .109 preserved in `archive-before-0.0.110/`.

Android ARMv7/ARM64 0.0.110 APKs built with application ID `com.al4xdev.dw2003`, versionCode 110, and signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matching .109. They update in place. APK SHA-256: ARMv7 `f192794d4757eac0ea955bb08690093f8be757b7154cc1bb73dec1acf7661df4`; ARM64 `3c31023feda6dbfa32e0cc3d8d8ffcda588e39547ac424ed022b40eea02ffcf7`. Artifacts are in `import-artifacts/android/`. Paired manual battle-end/rejoin testing remains pending.

## 2026-12-29 Client reconnect after contact battle and build 0.0.111

The field contact flow stops the active multiplayer transport when it enters the existing battle. On return to the field, an old Android socket worker could finish late and clear or interfere with the newly started session's socket, queues, or running state. Android TCP and UDP bridge workers now use per-session generations and queues so stale workers cannot alter a newer session. Windows retains the old WinHTTP worker handle until that thread exits; if it is still stopping, a retry is allowed to start a new connection after cleanup. This is client-side lifecycle handling; no server update or movement packet/protocol change is needed. UDP still carries high-frequency movement, and TCP still carries matchmaking/state.

Built Windows and Android clients version 0.0.111. Windows package SHA-256: `87b37c15662c2d8d4829f5a927a6561426875d4635dd226545705984c6f5bc29`; symbols package SHA-256: `de082757c32037a5c9f9f841bc117b99f7feb57bc2c035fbd6301865c3aaba99`; Windows game EXE SHA-256: `b634fbc1e9469b36f18956e8ef541881ee1b999f7704ea27086c9dd1accd8124`. Previous direct Windows executables are preserved in `import-artifacts/windows/archive-before-0.0.111/`. Windows build checks passed for GUI subsystem, manifest, imports, and ZIP integrity.

Android package ID is `com.al4xdev.dw2003`, versionCode is 111, and the signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches .109. ARMv7 APK SHA-256: `41a2dd9ed452bd13a1587761db95260892625cb557032da0849c5334aef68339`; ARM64 APK SHA-256: `65900a757b101f566b0221f2435aff5812e526d569dfe18bb6051ab9c1f5173e`. Both install as updates over the existing package. Use .111 for the next manual test: finish a Player Raider contact battle, return both players to the field, then check that the Defender is available and Raider can press A to enter again. Manual gameplay validation remains pending.

## 2026-12-29 Raider invite crash on random battle exit; client 0.0.112

The latest Windows dump (`crash-20261229-090520.txt`) was resolved with the matching Windows PDB. It crashed in `heap_stop_object()` at `src/main/heap.c:424`, called while `def_player_raider_frame()` refreshed the pending Raider join notice. The log shows a Rare Target encounter, `Run away!`, FIELDSTG/WSTAG465 returning, then the access violation. Battle startup replaces the field heap without necessarily changing the map ID. The invite notice's heap pointer therefore became stale, and a status-label refresh attempted to stop that freed object. Other reports in the same folder have different signatures (including null/invalid execute addresses); the actionable latest report is this stale notice pointer.

Before a normal battle heap transition, `def_raider_battle_prepare()` now drops the player Raider notice pointer and resets its UI state without calling `heap_objects.stop()`. The pending matchmaking state remains, so the notice is recreated on the new field heap. This is shared native code for Windows and Android; no server or UDP movement change is involved. The available Android archive is older launcher 0.0.107 and has repeated transport disconnect/reconnect messages, but no matching random-encounter crash sequence. A fresh .112 Android log is needed only if this same crash occurs there.

Windows 0.0.112 package SHA-256: `f8aa5236025947ef7b0cc6da9b8dafd74e3751033d51066321b7ec3deff4e8aa`; symbols package: `91617161ae74126e01e9e3b4ace30bebf11904e1c121f03460210dea0d80216f`; game EXE: `20ecba7f3959a30019dfbd75409839f2aabebcceb47edfe0cee9345c7b4cb9fd`. Windows package checks passed. Android APKs are package `com.al4xdev.dw2003`, versionCode 112, with signing certificate matching .111. ARMv7 SHA-256: `16bb47c0377a04edf86e667fb32351a16bce30dc31ba8da71134e88c6cd6d0ee`; ARM64 SHA-256: `195318688196ec7def26ef127db562c6dc0d5a41d28d61b3a4ba0754caecfc6c`. An initial local .112 candidate was preserved before rebuilding; use only the final package checksums listed here. Recheck the reported Raider flow on .112: receive an invite, enter/run from a random encounter, and return to field without crashing. Server update is not required.

## 2026-12-29 Raider movement prediction under jitter

The client log showed RTT up to 528 ms and ACK backlog up to 26 inputs while the Raider visual lead stayed capped at 16 px. The Raider visual prediction now expands with ACK backlog or half-RTT, capped at 64 px; it tapers to zero near a fresh Defender target and uses a 32 px cap when that target sample is stale. This only changes Raider rendering/prediction. Defender position, collision, battle contact, UDP movement, and TCP control remain unchanged. Build and manually test both Windows clients during a stable run and a jittery run. The current shared Windows `game.log` interleaves both clients; VPS logs are still needed to explain failed WebSocket pairings.

Built Windows and Android clients version 0.0.113. Windows package SHA-256: `3f20e7139037abd2245468865e6ddc50899467acd0a3d3d5ca4a158a45aaf236`; symbols: `1cd16e32a83e7db8e320d70f665776d18826cf12cd30716f8f6734aa2e710507`; game EXE: `b5f9aa6dd5622d4c6adc0e964b63c557e8def317f6107b02af7dc056d072c329`. Android package `com.al4xdev.dw2003`, versionCode 113, signer matches .112. ARMv7 APK SHA-256: `6d0ec03d91c8021918b1cacc7d500094fabdbdc4d9d55639b0383028b10947eb`; ARM64: `53c97733df7fca57fe8898f0ced56cd24fc9bcf0aaf13fa777baf31ddd177fdd`. Previous direct Windows binaries are saved under `import-artifacts/windows/archive-before-0.0.113/`. Automated package, version, and signer checks passed; manual network gameplay validation is pending.

## 2026-12-29 Disable pause during matched sessions

When the multiplayer client receives `match.ready` or `match.resumed`, it disables the configured pause hotkey action (normally P) and the FIELDSTG Start input that opens the in-game menu. This covers both Raider and Defender on Windows and Android. The original hotkey action is restored when the match session stops. Check that P and Start are ignored during an active match and work again after the session ends; no server or movement protocol change is needed.

Built Windows and Android clients 0.0.114. Windows package SHA-256: `ddb0e46475bd14620b602cbaf7939d0d4dcd97d88ec34f61866a196792b8a1be`; symbols package: `43957009f8e9bbda3c7ca5c2ee41b618595df3f6837ca2b179e5f2bc76b78c7d`; game EXE: `4c2535bd239463f5093047e14eb37081b08a14f640cbf85caada970b9aae9ae0`. Android versionCode 114 and signer match .113. ARMv7 SHA-256: `4ab0e8c0eacf87531a6b6d426df667ec1b88d2baddcc87d1085f99805fdb6c3c`; ARM64: `b61529ac4205233c46fb4cf0f127533379a7baeab9d92159a00a64319aacb08c`. Windows .113 binaries are archived under `import-artifacts/windows/archive-before-0.0.114/`. Build/package checks passed; manual multiplayer pause validation remains pending.

## 2026-12-29 Raider collision stall diagnosis and fix

Matched the Android Raider archive with the Windows Defender `logs/game.log`. The Defender received continuous direction-9 input at the same time its authoritative Raider stayed at `(662,854)` for 12 diagnostics. Its input lease remained active and ACK rose 2216 → 3027, then the Raider advanced to `(623,844)` and contact triggered. The client log had fresh poses at the unchanged coordinates. This isolates the stall to collision response for the diagonal movement step. The Windows FIGHTSTG crash report at the end was a force close, per user confirmation.

The shared Raider movement helper now tries remaining horizontal and vertical travel separately after the diagonal sweep hits collision. It moves along whichever axis has a clear opening (alternating equal choices), while still applying FIELDSTG collision checks to every step. No movement authority, UDP/TCP routing, battle-contact rule, or cardinal input behavior changed.

Windows and Android client 0.0.115 builds completed. Windows package SHA-256: `fef63f4d94034dab08fcf8c3e20d95406a46840213189d05f30f7401352b7f12`; symbols: `377b88979c6c20484218bc4a177d56c9bb01f529f122b88e279ef1c0c10b031a`; game EXE: `0d60fc4fc147736c530f4913378ca80f2e907531df8d166c7103a796a1a503ff`. Prior direct Windows files are preserved under `import-artifacts/windows/archive-before-0.0.115/`. Android package `com.al4xdev.dw2003`, versionCode 115, signer matches .114. ARMv7 SHA-256: `41d83ef182bf40acd924b81ae353dd3cfa8e65b0455aa86895ca8e5f0f99cd2f`; ARM64 SHA-256: `60b7d7d3b075c423a6af8386c36a3ff90050eefe262d795dee9c5bdda9d4b139`. Package checks passed; manual Raider movement validation remains.

## 2026-12-29 PvP stage 1–2 implementation

At Defender-authoritative Raider contact, the client now starts a separate PvP setup handshake instead of stopping the field session and entering the AI Raider battle. It sends a TCP offer, both clients lock field input during setup, build and exchange their own read-only party snapshots, validate the peer role/battle ID/sequence, then send READY after receiving both rosters. The snapshot carries the party species, level, current/max HP and MP, stats, resists, penalties, and base-form signature technique; remote data stays in memory and never overwrites a save. UDP movement routing and the server relay are unchanged.

When both READY messages arrive, the field unlocks and contact is suppressed until the actors separate. A 10-second setup timeout also unlocks the field, so an incomplete handshake cannot leave a player frozen. This implements only offer/roster/READY; the FIGHTSTG battle entry, turn processing, commits/results, and active battle reconnect flow remain pending. A roster-copy API is exposed for the next phase. Windows native target `cmake --build build/port-win --target dw2003` compiled successfully; no client package build or manual paired gameplay validation has been run for this change.

## 2026-12-29 Multiplayer battle turn/result implementation and debug Kimeramon

The PvP READY flow now starts FIGHTSTG. The standard event queue selects turns; the action owner sends a command over TCP, the Defender resolves it once, and the Raider applies the Defender's runtime commit. Supported commands are attack, technique, digivolve, switch, and team technique. Escape is blocked and item/Blast/unsupported commands currently become basic attacks. Existing role-based outcomes and the 60-second battle disconnect recovery are connected; the Defender's loss goes to Game Over, while a Raider win or loss returns the Raider to its origin. Field movement still uses UDP.

On Windows, O arms a temporary Bk Kimeramon replacement in local battle-party slot 3, provided the local party has three members. It uses model/species 237 and black recolor, shows as `Bk Kimeramon`, and takes Armageddemon (AI Raider record 382) level-50/4200-HP/1200-MP/scale-16 stats and signature technique. The original Digimon in the third saved slot does not receive Kimeramon's HP/MP changes or battle EXP. The debug shortcut is not available on Android, though the peer may display the roster entry sent by Windows.

Windows and SDL native builds completed, followed by Windows 0.0.116 packaging and Android ARMv7/ARM64 APK builds. Windows files are in `import-artifacts/windows/`; game SHA-256 `23f2e927489a9ec8ae8dd35d2e15ac975b19db69c4ea5b8b38a4d1a8b5f9a647`, package ZIP SHA-256 `52ef46a9598d05a0cff62626c4dcb32e897f90bbd4385f255bf7bdd9fc928cb1`. Previous direct .115 Windows binaries are preserved in `archive-before-0.0.116/`. Android files are in `import-artifacts/android/`, package `com.al4xdev.dw2003`, versionCode 116, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matching .115. ARMv7 SHA-256 `6f4d0fdc9ab3a742dc347d12ad5cee71b4499705c4535759cb7d8d6f6d22eab6`; ARM64 `efccf6368a8b990c1cbd5b49c861dcdfc04a8b3f7e6eaeab4cdb5400ee6bc4c9`. Windows package GUI/manifest and APK package/signature checks passed; no paired battle session has been tested.

No new VPS source change or firewall port is needed if the VPS is already running the protocol-v2 relay. Battle frames use TCP/WebSocket 7443; movement remains UDP 7444. Next: install .116 on Windows and Android, then test both roles, turn/commit synchronization, party switching, O debug slot 3 on Windows, battle result/map returns, and disconnect/reconnect. Item, Blast, and unsupported actions currently resolve as basic attacks.

## 2026-12-29 Contact handshake queue-priority fix and client build 0.0.117

Android log `dw3-logs-20261229-200802.zip` showed setup offers and rosters arriving for multiple contact attempts, but the clients repeatedly timed out before starting battle. UDP fallback was frequent, and its TCP fallback frames shared the bounded send queue with battle setup/control messages. Windows and Android now keep TCP fallback movement in a bounded drop-oldest queue and send control frames first. UDP remains the primary movement transport; matchmaking and battle control remain TCP. The Raider preserves the active handshake when another battle offer arrives. Client logs explain local offer rejection, while the server source logs relay results.

Windows and Android 0.0.117 builds completed. Windows package SHA-256: `d6483b3532b8c6034ed8a9a8d6dfce6f5ea49ff3396e603f3e6bc0ae5361efd2`; symbols: `4554448fb3a5f65c77fa9d37849efd701e4a072331d74e3e3bcdd45f975cf974`. Direct Windows game, launcher, and updater are under `import-artifacts/windows/`. Android package is `com.al4xdev.dw2003`, versionCode 117. ARMv7 SHA-256: `810bb56c4d1efe6cfad62ea882a9133fbba3d5b397eb395654ffacbf6e82f18c`; ARM64: `f802b75e6777f94c66726d5568a9e2105d7b5ca0562b766ee48a4ae302b51d78`. Both APK signatures match .116 for in-place updates. Windows package checks and Android package/version/signature checks passed; paired gameplay validation is pending.

Install 0.0.117 for the next test. Exercise repeated Raider/Defender contact and confirm setup reaches FIGHTSTG rather than timing out, including when movement falls back to TCP. The client change does not require a VPS update; added server relay logging is source-only. Battle item effects are still not synchronized: item command 3 currently becomes a basic attack.

## 2026-12-29 PvP crash and turn waiting fix; client 0.0.118

The paired logs identify battle `388193049`; Windows' 0.0.117 dump symbolizes to `fightstg_rules_get_enemy_stats()` dereferencing a missing enemy record. PvP now maps runtime forms through the active remote member slot, applies that member's synchronized stats to a valid record, and has a final null guard. Opponent model slot `0x10` is now created after the remote roster is applied, and Raider-side commits reconcile the active opponent model at event boundaries.

The waiting client now sees `PLEASE WAIT` with battle input locked while the peer owns the turn or while commit/turn data is pending. Turn ownership continues to come from the existing FIGHTSTG delay queue, which uses current speed stats and buffs/modifiers on the Defender; no fixed role alternation was introduced. UDP movement and TCP battle control are unchanged. No VPS update is needed. Pairing and battle gameplay still require manual verification.

Windows 0.0.118 package/symbol SHA-256: `34e7bb89083cac03b273ad54eb6ec9c73cb5cdf840d56ea15275ec6687ff67ec` / `af80165136125f12e3903bd52774da99ab606fcba0262dd0931c046d389a66bc`. Windows game, launcher, and updater are in `import-artifacts/windows/`; prior direct .117 files are archived under `archive-before-0.0.118/`. Android package `com.al4xdev.dw2003`, versionCode 118, signer matches .117 on both ABIs (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). ARMv7 APK SHA-256: `c726b84e55ad41277e9fa85454370e30853c84b73ac30b5f28ebfaad94756f74`; ARM64: `754b32330d0b3c5aae364fa45fa4b71a7a2f6c907e2813f29728e7478a84cc9f`. Windows packaging and Android build, package, ABI, and signature checks completed. Manual paired test remains pending.

## 2026-12-29 Responsive PvP wait indicator; client 0.0.119

Moved `PLEASE WAIT` to the lower-right of the active game view with a 12-logical-pixel inset. Its panel width follows the measured label and clamps to the current viewport. Other Raider notices, turn-order rules, battle synchronization, and UDP movement remain unchanged.

Windows package/symbol SHA-256: `1d39e8bc3bb174007ebd8f94c366cfbf3e2007eccca0e79b65628e55bc416cd8` / `1dbd326bb4d9b8975c1a5d372a3174cf4ba7f027391960d6bc6dcd1eb9dadc7d`. Windows executables are in `import-artifacts/windows/`, with previous direct .118 binaries preserved in `archive-before-0.0.119/`. Android `com.al4xdev.dw2003` versionCode 119 APKs are in `import-artifacts/android/`; both ABI signatures match .118. ARMv7 SHA-256: `c9f5d9978bac67e5921082dcee886931e5ffd39505eb36e9931af989b872f048`; ARM64: `8b1e1eab7a9ae7a7d1da93e0d37cd9eff93c5721af5424be1f9cc129c6825466`. Windows packaging and Android package/version/ABI/signature checks passed. Manual paired battle testing is still pending.

## PvP black opponent-camera fix; client 0.0.120

The FIGHTSTG camera rotates between the two Digimon. Its enemy-side camera path assumes a type B camera record, while a remote player's Digimon may have only a type A player camera record. Interpreting type A offsets as type B sends the camera away from the arena; the local Digimon shot still renders, but the opponent shot is black. The PvP camera now detects this case and reads valid type B camera data from model 382 while retaining the opponent's real model. This applies to enemy close-up presets and the default camera. Windows and Android native builds completed. No server or UDP movement change was made; paired camera validation remains pending.

Windows 0.0.120 package/symbol SHA-256: `190ba861251debe0ecc7a5576fde3077665cf0c36d5f4c61bc99149d8aefb2fb` / `089fddeffa68693a240ed7d32188429e844d431c34fac040dfb4b2d9eb362713`. Direct game EXE SHA-256: `5c8b020fd1c844a6af1884ad29b52fcf3fb12504489d4474470d72861ae33213`; previous direct Windows files are preserved in `import-artifacts/windows/archive-before-0.0.120/`. Android APKs are `com.al4xdev.dw2003`, versionCode 120, in `import-artifacts/android/`. ARMv7 SHA-256: `233a349e129f6174b663ff36ba00a20ce752d7c6b7a20c3332af33d4cb2e3c52`; ARM64: `f5b2990d1b48c66e07ad33e7814da32e83e0f86633b2c3a25bd4024dd236bf04`. Both APK signer fingerprints match 0.0.119 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`) so these install as updates. Package, ABI, version, signature, and ZIP integrity checks passed. Manual paired battle testing remains pending.

### Android build environment rule

Always build Android clients with Docker image `dw3-android-builder:latest`, mounting the repository at `/work`; run each ABI separately because Gradle writes both builds to the same output filename. The container's default debug keystore is different and produces APKs that cannot update the current install. Use the shared `.dumps/android-home/.android/debug.keystore` explicitly and verify both APK signer fingerprints against the previous release before staging them in `import-artifacts/android/`.

```sh
docker run --rm -v "$PWD:/work" -w /work \
  -e HOME=/work/.dumps/android-home \
  -e ANDROID_USER_HOME=/work/.dumps/android-home \
  -e GRADLE_USER_HOME=/work/.dumps/gradle-home \
  -e SDL3_ANDROID_DIR=/opt/SDL3 \
  -e DW3_VERSION=0.0.125 \
  -e DW3_ANDROID_KEYSTORE=/work/.dumps/android-home/.android/debug.keystore \
  -e DW3_ANDROID_KEYSTORE_PASSWORD=android \
  -e DW3_ANDROID_KEY_ALIAS=androiddebugkey \
  -e DW3_ANDROID_KEY_PASSWORD=android \
  dw3-android-builder:latest bash -lc \
  '.dumps/SDL3-3.4.18/android-project/gradlew --no-daemon -p android :app:assembleRelease -PabiFilters=armeabi-v7a -PdxcPath=/work/.dumps/dxc-android-wrap.sh'
```

For ARM64, rerun with `-PabiFilters=arm64-v8a`, then copy `android/app/build/outputs/apk/release/app-release.apk` to its ABI-specific name in `import-artifacts/android/` before running the other ABI build.

## 2026-12-29 PvP per-action commit barrier; client 0.0.121

To prevent the Defender's Mega Heal or another action from running before the Raider sees the previous hit, every resolved action now has a receipt barrier. The Defender sends the full runtime commit, then pauses FIGHTSTG event dequeue until a `raid.battle.commit.ack` arrives. The Raider applies that commit to both rosters and the current model first, then queues the ACK. While a side has already submitted its action, awaits the commit, or waits for a fresh turn event, `PLEASE WAIT` is shown and pad input remains locked. This keeps actions from overlapping on either client.

The existing speed/delay queue still determines each next turn, including consecutive turns from speed stats and buffs; no fixed Raider/Defender alternation was added. The server generically relays the new `raid.*` ACK frame, so no server/VPS deployment is needed. Both Windows and Android clients must be on 0.0.121 or newer together; 0.0.120 does not acknowledge commits. Movement remains UDP and battle control remains on the current TCP WebSocket.

Windows package/symbol SHA-256: `3b3e29317addf6f1708177e796cbcdacf0b90b59494321bf012655e863df48ce` / `e274861e8658604ed99ac3b021d3398d56a7efd4470d638dd128bda1a25b487b`. Direct game EXE SHA-256: `4a66396883994c17e201a9a706216a51cc157eff70ee75f0ad657f15c10f2a87`; previous direct files are in `import-artifacts/windows/archive-before-0.0.121/`. Android 0.0.121 package `com.al4xdev.dw2003` versionCode 121 APK SHA-256: ARMv7 `504a7dff0d5b12b1a8b128020e5bff79f4fcc05e0bd64c1618341b63a7691c29`; ARM64 `49ddfca9e1be27a430bc88cc259b3514ef77cd103f73a7f83c0f7d3e111a829d`. Both APKs have the same signer as 0.0.120 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). Windows and Android builds and artifact/signature checks passed. Manual two-client battle validation is pending.

## 2026-12-29 PvP turn UI exclusivity; client 0.0.122

The screenshot showed the TECH action list still visible underneath `PLEASE WAIT` on Android; the same issue was reported on Windows. The pad lock only prevented new input and left the open menu objects drawing. When a PvP turn enters its wait state, `fightstg_command_update` now ends the command and submenu child objects, immediately cuts the TECH/ITEM sheet and INFO panel, and resets the command controller to the top-level menu state. It recreates the menu only after the local turn is available. Thus remote turn = `PLEASE WAIT` only; local turn = action menu only. The wait predicate is shared by both Windows and Android builds. Turn order still follows FIGHTSTG speed stats/buffs and commit acknowledgements; no role alternation, movement transport, or server changes were made.

Windows game EXE SHA-256: `24d0fac20e50de894b3a1277117f13a2c740cef581936aa9b1a82e34f6432a5c`; PDB: `01cdf44f4ba2dcaf50dc475e8f12fe527c8e8679cb8c9ae0ce9eea88e501d3f6`. Windows package/symbol ZIP SHA-256: `09c09068dbdf68cb1b4cfd6874c6d300529caf03b4019b6c55e52367bb456cb3` / `62852d65c561f5189369f1bb7dd09cfedab93b604d85fda43f96cdb611b37614`. Previous direct Windows files are preserved in `import-artifacts/windows/archive-before-0.0.122/`.

Android package `com.al4xdev.dw2003`, versionCode 122, signatures match 0.0.121 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so both APKs install as updates. ARMv7 SHA-256: `f0c3d0c1d4a33d9e8e49e5b3dd08b3d495b16a6792cfd2b6aea5aec4048b8a71`; ARM64: `d1d4dd4100de0928bc06c2a840a8c9bf2ee019019fceb575d6cd22cd29ac8007`. Windows and Android builds completed; package, version, ABI, signer, and ZIP integrity checks passed. Manual paired gameplay validation remains pending: test that the action menu closes before `PLEASE WAIT` appears, then returns only after the local turn arrives, on Windows-to-Windows and Android-to-Windows clients.


## 2026-12-29 PvP wait banner follows opponent turn; client 0.0.123

The Android log for battle `1104141003` records `received commit ACK turn=1`. The user clarified both clients were already locked with `PLEASE WAIT` before Windows was force-closed, so the later Windows close/crash report and Android `peer reconnect grace=60 seconds` do not explain the original double-wait. The previous UI used the broad input-lock state to decide whether to display the label; the acting client is also input-locked while its action resolves, which can make both clients show it. Repeated UDP fallback entries are movement only; battle control remains on TCP.

The wait display is now separate from the input lock. During a connected action/commit, only the client waiting for the opponent's turn displays `PLEASE WAIT`; the acting client sees its animation without a duplicate banner. After commit application and authoritative local-turn assignment, the menu returns. The 0.0.122 menu cleanup prevents menu/banner overlap. Both clients may still show `PLEASE WAIT` during first-turn setup or reconnect suspension. Client 0.0.123 contains the connected-turn UI fix, but paired validation is still needed to confirm the indicator switches correctly in both role directions. Turn calculation, TCP battle protocol, server, and UDP movement are unchanged.

Windows game EXE SHA-256: `1b767ac211a06c5df348f02833202fbb2dc6a135cc123f3c125fa38d03b0452e`; PDB: `be7f59580ed9ffb674c1cb8aa9291ecbd267b39c807328a499c10de58adc46b6`. Windows package/symbol ZIP SHA-256: `8243f040402d6cdd8d21fee1d14f51f3f09006916802be10e5c893890340b8da` / `75ae3c9575b829f29adae170092316829eb15bdd373d9e8253071507ef80be9e`. Older archive copies were removed after release during the 2026-12-29 disk cleanup.

Android package `com.al4xdev.dw2003`, versionCode 123, signatures match 0.0.122 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). ARMv7 SHA-256: `a1983892156b3528ba9fd5d3a1be3ffd71dc8660ae6699d95114e5d23e0bdfa0`; ARM64: `af83c84fd48e4c157654d3610924dd0ebb0c48b5b9981018559269cdeef552c1`. Windows and Android builds and package/version/ABI/signature/ZIP checks passed. Manual validation remains pending: one client waits while the opponent acts; after commit and turn assignment, only the newly active client's wait indicator disappears and its command menu opens. Test both role directions. No VPS update is required.

## 2026-12-29 PvP authoritative turn receipt fix; client 0.0.124

Android log `dw3-logs-20261229-230524.zip` and the matching Windows log share battle `1649462025`. Android Defender sent command and commit for turn 1 with Defender ownership. Windows Raider had already received `TURN turn=1 owner=defender`, but its local owner value remained Raider until its FIGHTSTG event queue consumed the pending turn. During that gap it opened its command menu and sent a Raider command for the same turn. Android then received the duplicate-role command; no next-turn frame appeared before reconnect pause/force close. The Windows close entry is kept separate from this pre-close double-wait/duplicate-command sequence.

The Raider now applies the authoritative owner as soon as it receives a TURN frame and keeps input locked until its queued event consumes that turn. Command submission also rejects a still-pending turn, and both clients reject a received command unless its role owns that turn. The existing speed queue still chooses the owner, so consecutive 2–3 turns remain possible. The remote client keeps `PLEASE WAIT` through each same-owner action and commit; the banner clears and its menu opens only when a later TURN assigns it ownership after the preceding commit has been applied. Movement stays UDP; battle control and commits stay TCP. The server is unchanged.

Windows game EXE SHA-256: `bab4564aa6513dfef11a429dc3e1d00ebffc0b96e3dd70cc08d81cc08a12cae9`; PDB: `1bb679c312078de45f0926cb5edf215127b44e0a194811e654c3430814f51706`. Package/symbol ZIP SHA-256: `797991720cefa8f3ab510bfecd047ba2d3c650b053e795d01ffb5a2d433ba03a` / `110d034aaba4d969584ef5310d6a587d735e2c45f209c8160530c8896d1e796c`.

Android package `com.al4xdev.dw2003`, versionCode 124, ARMv7 SHA-256 `11a5d68fc22226dcfb258925c23875623689b6100a4ec81633e7a5bd1225fa6c`; ARM64 SHA-256 `0033a78c844d89831985c06f34e30643c45fed88dae7e69bd7c6ebb19294a408`. Both signer fingerprints match 0.0.123 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so they install as updates. Windows and both Android ABI builds completed; APK metadata/signatures, package ZIP integrity, and embedded Windows EXE/PDB hashes were verified. Manual two-client animation/turn validation remains pending. Superseded 0.0.123 APK and Windows packages were removed; only 0.0.124 client artifacts remain. No VPS update is required.

## 2026-12-29 PvP full action animation and barrier wait; client 0.0.125

The Android log showed the enabled `battle_animations` mod cutting Inferno's 131-word multi-hit script. Client 0.0.125 preserves complete action animations during PvP even when that setting is on. The acting client hides `PLEASE WAIT` during its animation, then displays it at the commit/ACK barrier; the opponent keeps waiting until a new TURN gives it ownership. Offline animation settings are unchanged.

Windows and both Android ABI builds completed. Android package `com.al4xdev.dw2003`, versionCode 125, uses the same signing certificate as 0.0.124 and updates in place. ARMv7 APK SHA-256: `b90fc85f509430d6eaad8d4e14e42f7d48a6b5f778b5ab0bc48c5c15710d22ce`; ARM64: `6d497f24ef56d63859842f3d5a3ac6e77a46e7a8f75fe86d245874250113bd3e`. Windows game EXE/PDB: `ef69df0600e6c98fc22c435e7cc6b660822782296fd92d6106585df9467b7eb7` / `a6bd8f3e10a7087b9efad17bb76eb2bf8ca2ba366f122a1a70339f36119eccc8`; package/symbol ZIP: `dc10e52c030a9c31a038be245e54c58d2555b291826288b845a3d196b7e70446` / `63df516408630f61775b033cff6d73d48e8f3cc43becb6fbc44f26ef44791df2`. APK metadata/signatures, Windows ZIP integrity, embedded game EXE/PDB hashes, and SHA-256 manifests were checked. Paired gameplay validation remains pending. No server update is required.

## 2026-12-29 PvP first-turn event handoff; client 0.0.126

The active Windows Raider session `2621354564` remained connected and kept writing its game log. It received the Android Defender's `TURN`, Inferno `COMMAND`, and runtime `COMMIT`, but never accepted the turn, applied the commit, or sent a commit ACK. This was not a force close and does not point to a VPS or UDP issue. The Raider had entered a provisional first party turn before authoritative ownership arrived; its command handler waited for local input, and the event gate left the old WFIGHTMN scheduler state active instead of returning cleanly to wait for the remote turn.

Client 0.0.126 ends that provisional command phase and returns to the scheduler while turn ownership is pending. The scheduler stays parked at its event boundary until the TCP TURN arrives, then consumes the next normal FIGHTSTG speed event and maps it to the authoritative role/member. This lets Raider execute the received action, play its animation, apply the Defender commit, and ACK it. Speed/stat/buff turn order, the commit barrier, TCP battle traffic, and UDP field movement are otherwise unchanged. The server does not need an update.

Windows 0.0.126 package/symbol hashes: `31802dd0544c26e9f83aa9654bdd1b56f0e77d860b304b3374cbf65a28db5a83` / `190e59dd605739fc7dbc57d557b26f785388cf6a613ab9e6c01c1568dd483dab`. Android `com.al4xdev.dw2003`, versionCode 126, ARMv7/ARM64 APK hashes: `0afb37840da445bad1c41e7d832e2395cc495afa11fcbf6848f13ff5cfd10190` / `d8f4c7d46fa25ed691d12b0e6a13a608b867978092d969926651c3935bf8f847`; both signatures match 0.0.125 for in-place updates. Windows packaging and Android Docker builds completed; package integrity, metadata, ABIs, and signatures were checked. Direct Windows EXE/launcher stay on 0.0.125 until the current client closes; use the versioned 0.0.126 ZIP for the next manual Windows run. Two-client gameplay verification of Inferno and both role directions remains pending.

## 2026-12-30 PvP retest build identification

Windows remained active during the latest report. Its PID 39952 is running `import-artifacts/windows/dw2003.exe`, ProductVersion `0.0.125`, SHA-256 `ef69df0600e6c98fc22c435e7cc6b660822782296fd92d6106585df9467b7eb7`. The latest battle `3752344116` log still lacks turn acceptance, commit application, and ACK, but it came from .125, so it does not exercise the .126 fix. The active process was not stopped or overwritten. For the next test, .126 is extracted separately at `import-artifacts/windows/client-0.0.126/dw2003-0.0.126-windows-x86_64/`; use its `dw2003-launcher.exe` and install the matching versionCode 126 Android APK. No source change was made after the .126 build.

## 2026-12-30 PvP forced replacement after knockout; client 0.0.127

The forced KO switch now has its own TCP battle command, separate from speed-queue turns. The KO'd local player can use the required switch menu even while the peer owns the ordinary turn. The other client displays `PLEASE WAIT`, waits inside its KO event for the chosen party slot/form, and plays that form's entrance. Defender then sends the full runtime commit, including active slots/forms and all party HP/MP/status/modifiers; Raider applies it and ACKs before event processing continues. Normal speed/stat/buff turn selection remains intact.

The authoritative member HP values drive both clients' health bars. There is no separate cumulative `total damage dealt` field in the current battle protocol; the synced value is the resulting HP state. Manual tests remain: KO a Defender and Raider Digimon in turn and check switch selection, entrance, wait-banner handoff, and HP bars in both role directions. A fresh local paired run has not been performed yet.

No server/VPS deployment is needed. Movement stays UDP; battle control and commit/ACK remain TCP. Windows package/symbol SHA-256: `53b1a649eb4bdeee8d34ffe2391e72595538ab462738fa219747afe666fd0c51` / `203e7382ea23658c69d511a7b3661a99572b22ff66c4854d779bae62a65f2d03`. Android versionCode 127 APK SHA-256 ARMv7/ARM64: `730b707844f7020d7b81c6946bc5fbc0a30cdd9076aa6a18dd497ca213995bfd` / `fd8eb9ef4f173b49dcdc8155508a1f7c2000dec2ab92f127711f6696ab024d7e`; package `com.al4xdev.dw2003` and signer match 0.0.126. Windows package and both Android ABI builds completed; artifact checks passed. Android emitted C compiler warnings but each Gradle build succeeded. The live Windows client/direct executable were not replaced.

## 2026-12-30 PvP authoritative HP/KO reconciliation; Windows client 0.0.129

The Soul Plunder report showed a Digimon defeated on one peer while the other still showed it alive. Raider could receive a Defender runtime commit without having `turn_dirty` set locally; the old gate could then continue from its local predicted HP/KO state without applying or acknowledging the snapshot. Raider now blocks event progression for every received Defender commit, applies the full party snapshot before the next event, discards predicted KO events that conflict with committed current-member/HP state, and queues any missing KO event when the committed active member is at 0 HP. The existing forced-replacement flow then proceeds from the same committed KO result on both peers.

Runtime commits include party HP/MP, active slots/forms, status bits, modifiers, and stored paralysis/sleep/confusion power values. Ailment timers and event queues are still not serialized, so exact ailment timing may diverge. This is client-only: battle commands and commits remain TCP, field movement remains UDP, and no server/VPS update is needed.

Windows package/symbol ZIP SHA-256: `72d4579cb8ce200de6d82617a5b815b85217ab995b6b49dbf04d78dd50b63621` / `55461934803b8a4d273becbf58bf575e3d9857c3cbe65cefa1b02f11063450b3`. Extracted package: `import-artifacts/windows/client-0.0.129/dw2003-0.0.129-windows-x86_64/`. Windows packaging and ZIP integrity/checksum checks passed. Android remains 0.0.128; no 0.0.129 APK was staged while testing Windows first. Existing running clients and direct Windows files were left untouched. Manual test with both Windows clients on .129: use Soul Plunder/Paladin Mode to cause a KO, then compare HP, KO/replacement sequence, PLEASE WAIT/menu handoff, and battle result. Paired gameplay verification is pending.

## 2026-12-30 Multiplayer exit/disconnect entity cleanup; client/server 0.0.130

Cross-check found that `transport.disconnected` in FIELDSTG stopped matchmaking but did not remove the Raider-side Defender proxy, while PvP disconnect handling froze the battle for the existing 60-second reconnect grace and left the remote battle model visible. Field disconnect cleanup now removes the local player-controlled Raider and notice if they belong to the current heap, removes the remote Defender proxy, restores a locally borrowed avatar's normal controls, and clears movement/pose histories. PvP disconnect removes the opponent model from battle slot `0x10` and forgets field proxy pointers without touching the replaced map heap. If the peer resumes during the 60-second grace, its model is recreated from the retained battle state; otherwise the existing disconnect timeout ends the battle. The disconnected WebSocket is disposed and both UDP endpoints are unbound while suspended.

Windows and Android transports send a `raid.heartbeat` text frame every 3 seconds; the clients filter each other's and the server's heartbeat frames from the game queues. The server now treats heartbeat send failure as a dead connection and ends its receive loop, and its 12-second receive deadline cleans up a silent TCP connection. Android also stops its relay workers on Activity teardown and after the in-process game returns. A force-killed process may skip Android lifecycle callbacks, so server heartbeat detection handles that case. The 60-second PvP reconnect grace from the prior requirement remains.

Windows 0.0.130 package/symbol ZIP SHA-256: `31ab15a55bd2b581a626ce3386e41120bb46a47ebfe2501ed902a30c1823e63a` / `aeb74701acf6f5ab6340a31783e9df2b775327ce2975b398eb09e41ec4a57d0e`. Extracted launcher: `import-artifacts/windows/client-0.0.130/dw2003-0.0.130-windows-x86_64/dw2003-launcher.exe`. Windows package integrity checks passed. The multiplayer server project compiled in the .NET 10 Docker image with 0 warnings and 0 errors. Android changes were not built or staged in this iteration, following the request to test Windows first; do not deploy the new server timeout until Android clients are also updated to .130, because older .128 clients do not send the required text heartbeat. No server was deployed and no push was made. Manual cleanup verification remains pending on two .130 Windows clients: force-close a participant in field and PvP, check the remote sprite disappears, verify the connected player's socket rejoins matchmaking, and verify a reconnect within 60 seconds restores the battle model.

## 2026-12-30 PvP forced-switch commit barrier; Windows client 0.0.131

The Windows session log shows Soul Plunder causing a KO, the Defender sending a forced replacement, and both clients entering `PLEASE WAIT`. The Raider received and applied the Defender's runtime commit, then queued the authoritative KO event. The next turn was assigned to the Raider. The code path re-armed `waiting_for_forced_switch_commit` when Raider consumed the queued replacement, even though the replacement commit had already cleared that wait. No second commit follows the entrance animation, leaving Raider blocked while Defender waits for Raider's turn. The later reconnect-grace lines follow the Windows force-close noted by the user and are not the cause of this handoff bug.

The Raider now starts waiting for the Defender commit as soon as it receives a forced-switch packet, before processing the KO event. Applying the commit clears the wait; consuming the switch no longer arms a second commit wait. Normal KOs and instant-death KOs use the same forced-replacement path. This is client-only: battle traffic stays TCP, field movement stays UDP, and no server/VPS update is needed.

Windows 0.0.131 was built in Docker and staged at `import-artifacts/windows/client-0.0.131/dw2003-0.0.131-windows-x86_64/`. Launcher: `import-artifacts/windows/client-0.0.131/dw2003-0.0.131-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `4903800e17bb113e3ac113df6553c42a3cc1e900c9aed78e4cde26d2c2ca9f01` / `9ece9a690d280b244c6b00a8003b5c9d4acf67fab8bcdbeac8e03db64cffcde9`; game EXE SHA-256: `dc3eb598a18da7ad67d086ecca3e851dd179a34a181281f7a646b9ce4df482a2`. Package and ZIP integrity checks passed. No Android .131 APK was built or staged; Android remains .128 as requested for Windows-first manual testing. Retest both role directions with a normal KO and Soul Plunder, confirm the replacement entrance finishes, then the active side gets the command menu and the other side remains waiting.

## 2026-12-30 — PvP final KO/result sync, Windows 0.0.132

Log review confirms Soul Plunder turn 6 reached the peer and its HP commit was applied and ACKed; the freeze was after the final KO message. Wait/input unlock now covers KO resolution for either battle side, so the winner can advance the opponent's KO event. When a roster is exhausted, WFIGHTMN marks the KO'd side as loser and the remaining side as winner; Defender sends the terminal result immediately and Raider applies that result. Added roster/result send/receive logs. This changes no server or UDP movement path.

Built Windows 0.0.132 in Docker; package at `import-artifacts/windows/client-0.0.132/dw2003-0.0.132-windows-x86_64/`. Package/symbol ZIP SHA-256: `9ec35a4d553c8a9a6577cccf8aee4f0dbffac22c61943b538cb3bc15530cc245` / `3f253b30f8c97cf82f162db553a7b09fc4460e44781c5399a83c08c66cac6983`; game EXE SHA-256 `1cdc489d552172a165d83919170aab37c75cc5688eae7091cf1dd3821714645f`. ZIP integrity/package checks passed. Android remains .128, per Windows-first testing. No game or launcher process was running at the final process check; paired manual verification is still required.

## 2026-12-30 — PvP DV Plug/result authority guard, Windows 0.0.133

The .132 test log confirms the 1 HP event was DV Plug Last Stand. It was a local-only passive: it consumed the local Plug and restored the Digimon/gauge only on the client running that player's side. The same log shows Raider could end from its own predicted exhausted roster instead of waiting for Defender's result. For PvP only, Last Stand is now suppressed until it can be sent as a synchronized event; single-player is unchanged. Raider now waits for the Defender-authoritative result and shows PLEASE WAIT while waiting. Defender remains the only result publisher.

Cross-check: supported PvP actions go through TCP command/commit and the commits carry member HP/MP, forms, statuses, and modifiers. Items, escape, Blast, and unsupported commands are remapped to basic attack, so their local-only effects do not execute. Status timers and the full event queue remain local timing state and are not serialized; their exact timing is still a known limitation. No server change; field movement remains UDP.

Windows 0.0.133 built in Docker and staged at `import-artifacts/windows/client-0.0.133/dw2003-0.0.133-windows-x86_64/`. Package/symbol ZIP hashes: `065ec48caf76ced6bd49b45030a8f69fa4165c3e2c882f0bdea7f32bdcde3134` / `f12bc55c8967c66ce8f99fec19866008d68238fe6fffb0f4536a8e74858855e7`; game EXE `044e5f6a18f79c7ceb3d9d559146e6edfca00e7e6d2780d053d702577dea0f0e`. ZIP integrity checks passed. Android remains .128 and was not built. Two-client manual verification is pending.

## 2026-12-30 PvP items disabled and KO regen guarded; Windows 0.0.134

Built Windows .134 in Docker only. PvP item actions are disabled in the UI and legacy incoming item commands are safely resolved as basic attacks without consuming items; single-player item behavior is unchanged. A PvP passive-regen event now cancels if the authoritative member HP is already 0, preventing a queued heal from reviving a committed KO. Soul Plunder's existing probability is unchanged. No server or UDP movement changes; Android remains at .128 and no APK was built.

Launcher: `import-artifacts/windows/client-0.0.134/dw2003-0.0.134-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `606693bff9f5feea5b41abaadfd5b1bb9821ffcf482609a37419cab2405fed7f` / `08f7712ac4aacd55d60b5693a44240be4dd2dee5a5e03ab51049ba46b097e8de`; game EXE SHA-256: `63d0c1dbc632f274652fc587913f7ef655c14aacc10ce123447311c1908f259a`. Windows packaging checks and ZIP integrity checks passed. No paired gameplay test was run; manually verify item blocking and Soul Plunder KO persistence on both Windows roles.

## 2026-12-30 Defender PvP loss title input; Windows 0.0.135

The .135 change added confirm/A to the title prompt for one mapped face bit. The Defender's PvP loss transitions to `0xE00`, which enters the title root and `stdwtitl_menu_update`; some layouts map A through another face bit, so .135 could still leave the prompt stuck. .140 changed the separate picture-screen handler, not this `0xE00` prompt. .142 now accepts all face buttons in the actual title menu. Built Windows .135 in Docker at `import-artifacts/windows/client-0.0.135/`; package/symbol ZIP SHA-256 `3e42eb6d803009ecfa7af22c56ee042a27a2d294934ada3ff545bfcf914c6668` / `1c700b2b25344a1a224cbc71bb56a0a9013cc74c2f64626e36aef75d12f70db0`; game EXE SHA-256 `35f36dc5d99192fe252873f3127138d58048de4c3abf62c8acfd86470f55b923`. Package checks and ZIP integrity passed. Android remains .128.

## 2026-12-30 Hard Mode debug roster slot and Windows 0.0.136

Bk Kimeramon's Windows PvP O shortcut now appends it into temporary battle slot 3 when the saved local party has two Hard Mode Digimon. Two saved members remain unchanged; the PvP roster sent for that battle contains Kimeramon as its third member. With a three-member party, it still replaces only battle slot 3. Windows .136 was built in Docker at `import-artifacts/windows/client-0.0.136/`; package/symbol ZIP SHA-256 `48f0605de927a9bcd264c12a1959bde4a05d5579e3b6c3887225e8fad36a7d33` / `7f3637d9057a93c3a99087650dba3ac3570450ba8b653e3d5eedd455cdefaaee`; game EXE SHA-256 `c5b91e9aa82e91842544f62781af36e11a97a9395a37b14065a8a0c4a71281b8`. Package checks and ZIP integrity passed; manual validation pending. This build is local, not pushed.

## 2026-12-30 PvP passive gear sync — client 0.0.137

Both PvP clients now receive the party members' six equipment IDs and use matching gear stats/procs with deterministic PvP random rolls and event ordering. The attack commit/ACK barrier holds through nested counter animations. Auto-heal regen events hold the event queue until each client finishes the animation; Defender sends the updated state and waits for Raider's ACK, and Raider waits for that commit before continuing. The next turn must not begin before those barriers complete. Battle items remain disabled in PvP; this covers passive gear effects only.

Windows O-debug Bk Kimeramon replaces temporary party slot 2 and does not expand or save the roster, including Hard Mode's two-member party. Windows package and Android ARMv7/ARM64 APKs are .137, package ID `com.al4xdev.dw2003`, versionCode 137. APK signer matches .128, so it updates in place. Windows launcher: `import-artifacts/windows/client-0.0.137/dw2003-0.0.137-windows-x86_64/dw2003-launcher.exe`; APKs: `import-artifacts/android/dw2003-0.0.137-android-armeabi-v7a.apk` and `dw2003-0.0.137-android-arm64-v8a.apk`. Build/package/signature/checksum verification passed; live two-client gameplay remains to be tested. No movement/UDP or server/VPS change; no push made.

## 2026-12-30 PvP passive event barrier follow-up — Windows 0.0.138

Fixed the remaining ordering gap in Recover Crest: Defender commit metadata now identifies the passive regen role/member/serial and exact amount. Raider forces and plays the matching regen before applying the committed HP/MP/status snapshot and sending its ACK; Defender waits for that ACK before proceeding. This keeps the peer animation, health bar, and next action in sequence, including a zero-heal/KO case. PvP action resolution now runs passive player gear procs for the simulated Raider roster as well as the local roster. Counter Crest no longer gets masked by a weapon proc; PvE's original precedence stays intact. No server or UDP movement changes.

Windows .138 Docker package is staged at `import-artifacts/windows/client-0.0.138/dw2003-0.0.138-windows-x86_64/`. Package/symbol ZIP SHA-256: `38ea45588cfdd6ec1b6a8f5b87edfd0709012884cb1ac171a176c62245d813d6` / `f680f337d50f871baa9e3a8f3d4a5e87e0879f454c4a769fefcb365aba2eaf17`. Windows build and package checks succeeded; both ZIPs passed integrity checks. Android source has the changes but no APK was built, per the request; available APKs remain .137. First test with two .138 Windows clients; a later Android cross-platform test needs a matching new APK. Manual gameplay verification is pending. No push or VPS deployment.

## 2026-12-30 Recover Crest and battle-entry follow-up — Windows 0.0.139

The cumulative Windows log's newest build markers are .137 and `0.9.7-64-gb76f5ad-dirty`, so it does not verify .138's passive-event metadata. Its first recent encounter rejected Raider's temporary Bk Kimeramon slot 2 (species 237/debug marker), then timed out after 10 seconds; a later normal-roster encounter completed READY and started. .139 accepts only the exact marked Bk Kimeramon member and sends an abort immediately for unsupported roster data. Setup elapsed time is now logged to separate a handshake wait from the map-to-battle transition.

For passive regen, Defender remains the only scheduler for gear events. Raider suppresses its local gear event and waits for the Defender's matching role/member/context/serial/amount commit, plays the event, then applies the HP snapshot and ACKs. Gear and technique regen contexts have separate serial tracking. Raider removes the recurring copy of a forced gear event, so later regen ticks also wait for authority. Battle control stays TCP, field movement stays UDP; no server changes.

Windows .139 was built with Docker and staged under `import-artifacts/windows/client-0.0.139/`. Package/symbol ZIP SHA-256: `4af460d6e9cee93d61c9b69ed8b99b29793f0f67fea4b5cfc12d736a67b7ca39` / `bed747e996952b9e59ff92fdf3f5ef135524e1c3b322b0cb85a98e9ff12cff35`; game EXE SHA-256: `e3ea5c8d09ac8cd1f84a8abaafd8ff35005653dffd1043f8cf600061f231867c`. ZIP and package checks passed. Android remains .137; no APK build, gameplay test, push, or VPS deployment was done. First verification should use two .139 Windows clients and check Recover Crest on both roles, HP bars, animation completion, and `handshake_ms` in logs.

## 2026-12-30 Annihilated screen input and Windows 0.0.140

Correction from .142 source review: map `0xE00` enters the title root and its `stdwtitl_menu_update` “Press Start” prompt; `stdwtitl_picture_update` belongs to the separate title picture path whose map ID has low byte 13. The .140 change broadened the picture handler, but the actual title prompt still checked only one face-button mapping. PvP loss routing remains `wfightmn_battle_end` → `0xE00`; `def_multiplayer_battle_finish()` releases the multiplayer input lock before that map is entered.

Windows .140 was built with Docker. Launcher: `import-artifacts/windows/client-0.0.140/dw2003-0.0.140-windows-x86_64/dw2003-launcher.exe`; direct launcher/game binaries are also in `import-artifacts/windows/`. Package/symbol ZIP SHA-256: `03175e59407cd98a0664c9c585318372511b8b469c4228c6cd6b4fcfcd1a5686` / `4c682300f56977bead8303bae1684df21389789296b20c2a1a9d2efb240316ae`; game EXE SHA-256: `c40859d79fe7c53a88fefe4356b0e2bb53d7c82b7599c69646725ae5ecbc94c7`. Package/version checks and ZIP integrity passed. No gameplay test was run. Android remains .137 and was not rebuilt; no server/VPS deployment is needed. Manually test a Defender PvP loss, press A on the Annihilated image, and confirm transition to the title screen.

## 2026-12-30 Annihilated screen confirm; Android 32-bit 0.0.141

The .141 build included Start/confirm input changes, but the title-flow diagnosis was wrong: map `0xE00` uses the title root and `stdwtitl_menu_update`, while the separate picture handler is selected for map IDs with low byte 13. The actual title prompt still accepted only one face-button mapping; .142 broadens the prompt. APK .141 package ID `com.al4xdev.dw2003`, versionCode 141, versionName `0.0.141`, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`; artifact `import-artifacts/android/dw2003-0.0.141-android-armeabi-v7a.apk`, SHA-256 `70d16f155179065bca520724495169f3db87f80ee9cb9ebacbeca68953a96ada`.

## 2026-12-30 PvP HP display gate and Game Over input follow-up

The Defender PvP loss route enters `0xE00`, the title root. Its actual “Press Start” prompt (`stdwtitl_menu_update`) now accepts Start or any face-button bit 12–15, so A works across face-button layouts; the separate picture handler also accepts all face buttons. `wfightmn_battle_end` calls `def_multiplayer_battle_finish()` before transition, which releases the battle input lock.

The Raider's visible HP bars and numeric HP are held at the last committed state while the Raider plays a locally simulated PvP action. They update after the Defender's runtime commit is applied, preventing a predicted critical/KO HP value from being shown and then corrected by authoritative HP or passive-heal state. Per-hit values are locally mirrored using exchanged roster/equipment state and deterministic PvP random inputs. The protocol does not carry a separate per-hit damage result, so verify Inferno's displayed hit values on both clients.

Android ARMv7 (`armeabi-v7a`) 0.0.142 was built in Docker and staged at `import-artifacts/android/dw2003-0.0.142-android-armeabi-v7a.apk`. Package `com.al4xdev.dw2003`, versionCode 142, versionName `0.0.142`; signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches .141 for an in-place update. APK SHA-256: `5f8fe0ce288df32f11f25ca5d5353bfb40e550f6c68b6eaf1fb69ccf105ba666`. Docker build and signature/package/version/ABI checks passed. ARM64 was not rebuilt; Windows .142 is built in the next section. No gameplay test/push/VPS update was done, movement remains UDP and battle state remains TCP. Earlier artifact deletions were preserved.

## 2026-12-30 Windows client 0.0.142

Built in Docker with `.ci-cd/windows/package_windows.sh --version 0.0.142 --jobs 8`. The package script verified the game, launcher, and updater as GUI executables with manifests and no non-Windows runtime imports. Both ZIPs passed integrity checks and their staged SHA-256 file verifies. Game EXE SHA-256: `0110954ad768cb03516119ac635497d6fde86b453f793b7260a3fbe3136bec07`. Package ZIP: `import-artifacts/windows/dw2003-0.0.142-windows-x86_64.zip`, SHA-256 `b24b6da84b39ea2d5872a75b9be5ef2b2e7951ad0825373f151db597a46fd12b`; symbols ZIP: `import-artifacts/windows/dw2003-0.0.142-windows-x86_64-symbols.zip`, SHA-256 `d1287e0da49281b24f5ef7323fb8d979ae072a11adb01220d59238aa1cf1a6ad`. Extracted client folder: `import-artifacts/windows/client-0.0.142/dw2003-0.0.142-windows-x86_64/`; use `dw2003-launcher.exe` there. Version strings are 0.0.142. No Wine or paired gameplay test, push, or server/VPS change was performed. Existing direct Windows executables and prior artifact deletions were left untouched.

## 2026-12-30 PvP ailment synchronization; client 0.0.143

Runtime battle commits now carry ailment event delays and poison tick power alongside status flags and powers: poison, paralysis/Frozen, confusion, sleep, and both seals. The Raider applies the authoritative status/event queue state at the event boundary before ACK. If the transport disconnects while a received commit is pending, the event loop waits for that commit to apply and ACK before entering reconnect pause; after resume, it requeues the last applied ACK. PLEASE WAIT is still expected while the opponent owns the turn or the commit/animation barrier is active.

Windows .143 launcher and package are under `import-artifacts/windows/client-0.0.143/dw2003-0.0.143-windows-x86_64/`; game EXE SHA-256 `8de72c1ade39ec5c61440edcf03008f65757fe02842aece5df78c5e2fdd76804`. Windows package/symbol ZIP SHA-256 `c619bf7a74850f70703436ba15ccea0b024bb2c2a248142cb5108a1e0f53f954` / `1af7ad00992732fb3739978b0071fdaaf157110d8feabbac8453b112fa932074`. Android .143 APKs: ARMv7 `import-artifacts/android/dw2003-0.0.143-android-armeabi-v7a.apk` (SHA-256 `bc459a72c171922c29502e5f43a8133fbef3067ab3015790cd2030817eb2d3ed`) and ARM64 `import-artifacts/android/dw2003-0.0.143-android-arm64-v8a.apk` (SHA-256 `29d772a32b16bfca5847f00d64af68984cfa7e1d61ec70734ab73d7e208c33c3`). Both APKs are package `com.al4xdev.dw2003`, versionCode 143, and signer-compatible with .142. Docker builds and package/version/signature/ABI checks passed. Cross-client manual test remains: test Frozen/paralysis, poison tick, confusion, sleep, cure/expiry, and PLEASE WAIT handoff with both peers on .143. Movement is still UDP, battle state remains TCP; no server change or push. Existing artifact deletions were left intact.

## 2026-12-30 PvP Soul Plunder KO delivery and reconnect timeout; client 0.0.144

The Windows Soul Plunder log showed the 0 HP Defender snapshot reach the Raider and be applied, but the resulting authoritative KO event (`0x14`) was blocked by the same commit-ACK barrier that was supposed to wait for the state to sync. That made the Raider's screen go blank/stay waiting instead of running the KO text and forced replacement/result path. The Raider allows the next authoritative KO message through before ACK; the ACK releases after that message closes so the Defender can proceed to replacement or result. Additional KO events remain queued for normal event processing after that handoff. A retransmitted commit for the same already-applied turn is ACKed again without reapplying the snapshot.

The Defender retries a pending runtime commit every two seconds until the matching ACK arrives, and retries failed TCP queue sends. Reconnect does not reset the original 60-second commit delivery deadline. If the commit/ACK still cannot be delivered within that minute, battle ends without a winner: Raider returns to its saved origin map, Defender to the contact map. Raider retries a commit ACK if the local TCP queue is full, with the same 60-second cutoff. Movement transport remains UDP; battle commit/control remains TCP. Server code and VPS are unchanged.

Windows .144 was built in Docker and staged under `import-artifacts/windows/client-0.0.144/dw2003-0.0.144-windows-x86_64/`. Current direct `dw2003.exe`, `dw2003-launcher.exe`, and updater are in `import-artifacts/windows/`. Game EXE SHA-256: `9f85e5d06ff10a3a1e37d7e961b674886f95e9523820268203df4838192698c8`. Package/symbol ZIP SHA-256: `2a4572f0e441d266eb510888eb9ca57fbda14f2418f8820a05e57ef6fbd3a2ae` / `8e26fe76e00f778c44300d2bc37949a3d9d724b34f5f1d84dd6fd190b5ca1dbb`.

Android ARMv7 and ARM64 .144 APKs are in `import-artifacts/android/`. Both use package `com.al4xdev.dw2003`, versionCode 144, and the same signing certificate as .143. SHA-256: `84d3a8952c76047c08b309d6e46a9cee95bd9427d1017c286fe4bae80cb6bb60` (ARMv7) / `14452782749254be8fec01fe81a59ca4b6acd6365768b7630d2b27b7024be5ba` (ARM64). Windows and Android Docker builds and package/signature/version/ABI checks passed. Manually test Soul Plunder instant KO on both peers, reconnect during a commit before the minute expires, and the 60-second abort/map return after leaving the connection down. No live PvP test, server update, or push was performed. Previous artifact deletions were preserved.

## 2026-12-30 Simultaneous PvP KO UI deadlock; client 0.0.145

The report was that Soul Plumber KO'd both active Digimon and left both clients without a command menu or PLEASE WAIT. The latest available Android log predates this reproduction, so the exact runtime event sequence is not captured. Code inspection found two UI/queue hazards: locally predicted event timing could choose the opponent's KO first on both views, making both KO handlers wait for the other's replacement; and the wait-banner predicate treated any queued KO as if its KO message were already being shown, hiding PLEASE WAIT while that KO was blocked at a commit or forced-switch boundary.

PvP now orders simultaneous active-member KOs consistently by role: Defender's KO/replacement resolves first, then Raider's. The wait banner and input lock now take priority while awaiting a forced switch, and queued KO events no longer suppress PLEASE WAIT; only the KO event currently being displayed can do so. The actual local forced-switch menu remains available to its owner. This is a client battle-flow change only; movement remains UDP, battle state/control remains TCP, and server/VPS code is unchanged.

Windows 0.0.145 was built in Docker and staged under `import-artifacts/windows/client-0.0.145/dw2003-0.0.145-windows-x86_64/`; the direct `dw2003.exe`, launcher, and updater are also updated in `import-artifacts/windows/`. Game EXE SHA-256: `466073ef1620bfe580053d9388122641d85f1e603436c3bdaf1d26e7728ca9fb`. Package/symbol ZIP SHA-256: `6499b8a6feb6d659dec988c954b386aee46cb8a5067311a355837db8418ced57` / `45f21fbf72172372ca000b414e5c8d931e025ae2a8e6ca508c8e1db377c74205`.

Android ARMv7 and ARM64 .145 APKs are in `import-artifacts/android/`. Both use package `com.al4xdev.dw2003`, versionCode 145, and the same signing certificate as .144, so they install as updates. SHA-256: `d5fb66f1750dea41468f5b5ee1c53ea0ff3fd674b9f1e34b5dbab987af460679` (ARMv7) / `0841832f9b9edaf3d53c7e38ca6e2b01095cfee0449e516d050ca62e3b88dc15` (ARM64). Docker builds, Windows ZIP integrity/checksums, APK package/version/signature/ABI checks passed. No live paired PvP test or push was performed. Retest simultaneous Soul Plumber KOs with both roles; confirm the Defender first gets its replacement/result UI while Raider shows PLEASE WAIT, then the Raider resolves and the menus/wait indicator hand off cleanly. Previous artifact deletions were preserved.

## 2026-12-30 Forced switch after authoritative KO; client 0.0.146

The follow-up clarified this was one active Raider Digimon being KO'd, not both sides KO'ing simultaneously. In the Windows log, Defender's turn 3 Soul Plunder commit correctly set the Raider's active member to 0 HP; Raider played the KO message, opened replacement, and sent the slot 0-to-1 switch. The log then showed a repeated commit for turn 3, followed by a turn 4 owned by Raider/member 1, but no accepted turn 4 before the peer entered reconnect grace. The existing Raider logic identified any commit with the last applied turn ID as a duplicate, even when Defender's post-switch snapshot had changed the active member. That left the forced-switch commit wait uncleared.

Raider now compares the contents of the last applied runtime snapshot with a received commit, ignoring only the fresh transport sequence used by retries. An identical snapshot is ACKed without replaying it; a changed snapshot with the same turn ID is applied normally. Applying the updated state clears the forced-switch commit barrier, so the next turn can run after the replacement is synchronized. The initial HP 0 commit and KO path remain authoritative. No server or movement transport changes: battle state/control stays TCP and field movement stays UDP.

Windows 0.0.146 was built in Docker and staged under `import-artifacts/windows/client-0.0.146/dw2003-0.0.146-windows-x86_64/`; direct `dw2003.exe`, launcher, and updater are updated in `import-artifacts/windows/`. Game EXE SHA-256: `ec6d12210bec1c87691f22c80b9ed28146f441ece6dffa888b30394afe06d207`. Package/symbol ZIP SHA-256: `4898d589747c5fea419b89e269c29f71173199bb7d57dfb437b0568c202f3c94` / `5d449588dfd949ed1f29b764fffad72300c0aca11737018a76f49f74b2ec01f3`.

Android ARMv7 and ARM64 .146 APKs are in `import-artifacts/android/`. Both have package ID `com.al4xdev.dw2003`, versionCode 146, and the same signing certificate as .145. SHA-256: `1879e14b871342b403feae3a3a2257259af6f4aedc972a8b75e65f574dff4266` (ARMv7) / `43c34fefae3a360cf3177f5d71186e281a5e770c360a5688c77812939cdaae21` (ARM64). Docker builds, ZIP integrity/checksums, APK package/version/signature/ABI checks passed. Manual two-client retest is still needed for a Soul Plumber KO followed by a forced switch on both role directions; verify both peers show the same active member and HP, the changed same-turn snapshot is applied, and the next command menu/PLEASE WAIT handoff resumes. No server update or push was made; prior artifact deletions remain intact.

## Windows Raider FIELDSTG crash follow-up (2026-12-30)

Symbolicated the latest two Windows .146 minidumps. Both are null indirect calls through Raider-owned field message windows: the first while running the join invitation after returning from a random encounter, and the second while stopping it as PvP setup begins after joining the Defender map. The handle is stale relative to the replaced field heap; it does not persist across the previous process crash/restart.

Added host-heap liveness/callback validation before Raider notice and PLEASE WAIT window stop/run operations, and guarded PLEASE WAIT drawing before reading its fields. Movement protocol and server code are unchanged.

Windows client 0.0.147 was built in Docker and staged under `import-artifacts/windows/client-0.0.147/dw2003-0.0.147-windows-x86_64/`; the direct game EXE, launcher, and updater are updated in `import-artifacts/windows/`. Game EXE SHA-256: `679169e96ca757cfe8d974e1da74f222533ce17d7fe1cb8117605ed0f4379a9d`. Package/symbol ZIP SHA-256: `c099dbb923e874bc45dee93024aa7ed9a2afdc1a747f9ccaba04ddb58a2603ed` / `70e1d2c33b8e8726b7e14c06a55fe7eb9be9273e405069f37b67aab0a2466650`.

Android ARMv7 and ARM64 .147 APKs are in `import-artifacts/android/`. Both use package `com.al4xdev.dw2003`, versionCode 147, and signer fingerprint `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .146 for in-place updates. APK SHA-256: `70ba8c69f347daa4075a130e7089f6ca65678f761724b91732640ae2c45946d0` (ARMv7) / `233711e845d8b926867a25d7c471582c1bd5f489e95cb4233e8b0c78ecad51c2` (ARM64). Both Docker builds completed; Windows package/ZIP checks and Android package/version/ABI/signature checks passed. Manual Windows retest remains pending: flee a random encounter while matchmaking, then transition onto the Defender map and immediately enter PvP to confirm no crash. Movement is UDP; battle control/state remains TCP. No server change or push was made; previous artifacts remain preserved.

## 2026-12-30 Battle multiplayer follow-up — client 0.0.148

Fixed the PvP KO switch retry so the KO handler waits for command phase 4 to be live, emits KO completion once, and enables forced-switch input only after the menu opens. Raider battle end schedules its saved original map directly and preserves a pending return across `MATCH_READY`; position restoration runs in FIELDSTG. Defender loss still routes to `0xE00`; the title prompt accepts Start and all face-button bits, but Annihilated interaction still needs a live manual test.

Moved the Windows-only O debug Bk Kimeramon to temporary player party slot 1; saved party data remains unchanged.

Built Windows and Android ARMv7/ARM64 in Docker. Windows 0.0.148 package is `import-artifacts/windows/client-0.0.148/dw2003-0.0.148-windows-x86_64/`; Android APKs are `import-artifacts/android/dw2003-0.0.148-android-armeabi-v7a.apk` and `dw2003-0.0.148-android-arm64-v8a.apk`. APK package/version/signer checks confirm update compatibility with .147. SHA-256 manifests are beside the artifacts. UDP movement, TCP battle/control, and server/VPS were unchanged. No live gameplay test, push, or VPS deployment; retest KO switch, Raider origin return, Annihilated input, and Kimeramon slot-1 skill in two clients.

## 2026-12-30 PvP KO timing, Windows switch menu, and Raider map return (.149)

Client 0.0.149 keeps predicted lethal reactions from playing as death animations while HP is still above zero. Once the PvP KO event has applied HP 0, both peers play the appropriate death reaction before the KO message and forced-switch/result UI. Windows uses the standard visible member list only while a local PvP forced switch is active. Raider battle results leave through FIELDSTG and use its saved-origin callback to restore the original map and coordinates. The 0xE00 title prompt accepts a held face button so A is not lost across the transition.

Windows 0.0.149 package and launcher/game are in `import-artifacts/windows/`. Android ARMv7 and ARM64 APKs are in `import-artifacts/android/`; package ID is `com.al4xdev.dw2003`, versionCode 149, and signer matches .148 for update installs. SHA-256 manifests are staged beside the artifacts. Docker builds and package/version/ABI/signature checks passed. Live paired PvP validation is still required. Movement remains UDP, battle control remains TCP, and no server/VPS changes were made. Older versioned artifacts were retained.

## 2026-12-30 multiplayer client build 0.0.150

Raider battle results now set the saved original map and position as FIELDSTG's destination before leaving battle. Win, loss, and aborted result use the same path; Raider does not enter Game Over on PvP loss. On Windows, the modded member selector is retained for KO replacement, while the PvP Digivolution list uses the visible engine list that Android already uses. Movement and battle transport were unchanged; no server/VPS update or push.

Builds completed with the project Docker builders: Windows x86_64 and Android `armeabi-v7a` plus `arm64-v8a`. Android package `com.al4xdev.dw2003`, versionCode 150, signer matches .149 for update installation. Windows package, launcher, and APK artifacts are staged in `import-artifacts/`. No live gameplay test was run; manual checks remain for Raider return on both outcomes, KO replacement UI, and Digivolution list on both clients.

## 2026-12-30 Role selector follow-up

The role selector was removed from the Windows and Android launchers. Each game session starts as Defender; in FIELDSTG, L2 changes the role to Raider or back to Defender and displays a short role indicator. Role changes are locked while pairing or a multiplayer match is active. Raider role now blocks field interactions from the start, including before a Defender is found or the Raider confirms joining. L2 was a configurable Wind Dash button, so L2 was removed from Wind Dash and the unused Candy choices; in battle L2 retains its existing Inspect action. No movement transport, server code, or battle protocol change was made.

Windows 0.0.151 built and packaged in Docker. The extracted package is `import-artifacts/windows/client-0.0.151/dw2003-0.0.151-windows-x86_64/`; direct game, launcher, updater, PDBs, client and symbols ZIPs, and `SHA256SUMS-windows-0.0.151.txt` are in `import-artifacts/windows/`. Package hashes are `a9cb788c337b6f35ce04999721dd8a280dda7be8dcdc4e857eec83841bae8c93` (client ZIP) and `7c721fcde14f54230abd8030a4372dbef251225393f03a0ced25d9d52033126e` (symbols ZIP). Docker package checks passed; no gameplay test was run. Android remains at 0.0.150. Manual role toggle and Raider interaction checks remain pending; nothing was pushed.


## Multiplayer role toggle correction

Windows client 0.0.152 moves the in-field role selector from L2 to L1. L2 remains available for field-control bindings and battle Inspect; L1 remains battle Item. The L1 role input is gated off after pairing/session setup, including after a Raider enters the Defender's map, and ignored presses no longer create a misleading role popup. The role-confirmation banner is placed at the bottom and is allowed to complete before matchmaking status replaces it. Windows 0.0.152 was built with Docker and staged in `import-artifacts/windows/client-0.0.152/`; its package hashes are recorded in `multiplayer.md`. Android remains at 0.0.150; no server, UDP movement, or battle transport changes. Manual retest is pending.


## Windows role toggle follow-up (.153)

The active Windows log showed L1 changing the role to Raider and the subsequent matchmaking boot immediately selecting Defender again. The old code updated the environment through SDL but reread it through the game CRT, which did not reflect the change. Client 0.0.153 now keeps the runtime role in memory and starts the transport with that role. The .153 Docker build and checksum/ZIP checks passed. Package and test notes are in `multiplayer.md`; the active .152 process and files were left intact. Manual retest with the .153 launcher is still needed.


## PvP terminal result unlock — Windows 0.0.154

A final PvP result is terminal for turn ownership. The client now removes PLEASE WAIT and releases pad input after the Raider receives the result or the Defender has sent it; ordinary turn/commit/reconnect locks are unchanged. Windows package 0.0.154 was built with Docker and is staged under `import-artifacts/windows/client-0.0.154/`. ZIP checksums are in `import-artifacts/windows/SHA256SUMS-windows-0.0.154.txt`. No Android build, gameplay test, push, or VPS update. Multi-hit damage remains one authoritative snapshot per completed action; per-hit commits need their own reliable, duplicate-safe event path and were not changed here.

The active two-Windows log then showed Defender sending `winner=defender` and Raider receiving it, followed by the Defender's player-Raider lifetime expiring. The disconnect put Raider into reconnect grace despite the final result already being received, so the event queue stayed frozen until the 60-second abort returned it to origin. Source now lets a received/sent final result proceed through transport suspension. Raider also clears its old target proxy/rejoin state and closes the completed visit after restoring its original field map, which lets the Defender's peer-disconnect cleanup remove the ghost. Defender XP and encounter-map flow, damage commits, movement UDP, and server code are unchanged. No build or gameplay retest has been performed for this follow-up yet; the two prior client processes were left untouched.

Windows 0.0.155 was built with Docker and staged in `import-artifacts/windows/client-0.0.155/`. Game and launcher SHA-256: `2ea2211c4830109843cfe03a0697c85bfb12cb1bd1a43c766ecb2bf94696961d` / `771fa964877ba1da0f4406f144eb45d38a420a90efd3b38b62c049699fc0bd27`; client and symbols ZIP: `cf604c464945bc8054a5701bb96d862a3273597fc88b7b5216f76963c970db9b` / `8b8513a0e968a457f511dd564922fa2ac088a19f22a6c40a9b22a295b668204c`. Both ZIPs passed integrity checks. No live gameplay test, Android build, push, or VPS change; the existing clients and artifacts were not overwritten. Retest Raider's immediate origin return and ghost cleanup while confirming Defender winner XP/encounter flow stays intact.

## PvP result route follow-up — Windows 0.0.156

The Raider's local role, contact map, and authoritative winner are retained after the field transport closes until WFIGHTMN consumes the terminal result. Raider win and loss return to the captured original map; only a local Defender defeat follows the Game Over/Annihilated path. Defender victory keeps its encounter-map and XP flow. Windows 0.0.156 was built with Docker and staged in `import-artifacts/windows/`; package hashes and remaining manual checks are recorded in `multiplayer.md`. ZIP and checksum verification passed; no live match, Android build, push, or VPS update was performed.

## PvP result transition follow-up — Windows 0.0.157

The shared Windows log confirmed Defender sent and Raider received `winner=raider`, but lacked the Raider-origin transition log. WFIGHTMN now promotes any queued PvP terminal marker to immediate priority once the active animation completes, so the authoritative winner reaches the saved-role route. A local Defender's PvP loss goes to Annihilated; its A/Start confirmation now opens title map `0xE01`. PvE Game Over is unchanged, and Defender victory remains on the encounter-map/XP route. Windows 0.0.157 was built in Docker and staged under `import-artifacts/windows/`; details/checksums are in `multiplayer.md`. No live match retest, Android build, push, movement protocol, or VPS change.

## PvP result handoff correction — Windows 0.0.158

The 0.0.157 Windows log showed the terminal event was promoted every frame without being consumed. Raider clients now enter the WFIGHTMN result handler directly after receiving the authoritative final result (sent after the KO animation ACK), then use the saved origin route. PvP Defender defeat now cleans multiplayer/ghost state and goes straight to title map `0xE01`, skipping Annihilated. Other battle routes and PvE Game Over remain unchanged. Windows 0.0.158 was built with Docker and staged under `import-artifacts/windows/`; hashes and validation are in `multiplayer.md`. Live retest pending; Android, movement UDP, server, and VPS were not changed.


## PvP Defender defeat handoff follow-up — Windows 0.0.159

The .158 Windows log confirms Raider victory returns to origin. For the losing Defender, the shared log shows `result=2` and `winner=raider` sent successfully, but no WFIGHTMN end-handler or title-transition marker. The title route existed but was unreachable because only the Raider bypassed the stale terminal event. Defender now enters WFIGHTMN's result handler directly after the final result is sent following the KO ACK; the handler clears ghost/multiplayer state and sets title map `0xE01`. This matches the direct-title behavior requested and avoids the interactive Annihilated screen. Single-player defeat remains on the normal `0xE00` Annihilated/Game Over route. Defender victory routing, UDP movement, TCP battle control, and server/VPS code are unchanged.

Windows .159 Docker build hashes and package validation are recorded in `multiplayer.md`; ZIP and checksum checks passed. Old Windows packages/folders/checksums under .158 were deleted from `import-artifacts/windows` (about 604 MB recovered); .158 and the current launcher/game root files were retained before .159 was staged. No .159 live gameplay test, Android build, push, or VPS update has been done. Verify both outcomes in a two-Windows-client session.


## Raider PvP loss route — Windows 0.0.160

After pushing the tested .159 state, the .159 log showed the Raider received the Defender-win result and selected its captured origin map, but the client still reached title. The change is isolated to the local PvP Raider loss branch in WFIGHTMN: after selecting the origin map, it clears only the local vanilla defeat flag to prevent Game Over from replacing the map destination. Raider victory and all Defender result branches are untouched. Single-player Game Over, movement UDP, battle TCP, and server code are unchanged.

Windows .160 was built in Docker and packaged for manual retest. Hashes and validation are in `multiplayer.md`. Manual two-Windows retest passed for all four outcomes: Raider win/loss return to origin, Defender loss goes to title, and Defender victory remains correct.


## Android client 0.0.160 APKs for remote multiplayer testing

Both Android ABIs were built with the Docker Android builder from branch commit `d4483c8`: 32-bit ARMv7 (`armeabi-v7a`) and 64-bit ARM64 (`arm64-v8a`). Both APKs use package ID `com.al4xdev.dw2003`, versionName `0.0.160`, versionCode `160`, and signing certificate SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching the existing .150 APK for in-place update installation.

Artifacts: `import-artifacts/android/dw2003-0.0.160-android-armeabi-v7a.apk` (14 MB, SHA-256 `1dcc176739c0791d36e4c137212eeee4ef195954f3c34e8468ec9694b42c6744`) and `import-artifacts/android/dw2003-0.0.160-android-arm64-v8a.apk` (18 MB, SHA-256 `e6574dddf8b216198c5a3d3c3b5af18c66fdafa286745d181622113f4097c218`). Both APK signatures, package/version metadata, native ABI contents, and the checksum manifest were verified. Live Android multiplayer testing remains pending.


## Android PvP follow-up — 0.0.161

PvP Raider now returns to the original map as Defender after a completed battle; L2 switches to Raider again. PvP PLEASE WAIT and KO forced-switch UI clear stale menu/P4 scene references so the replacement selector can be rebuilt. PvE, movement UDP, battle transport, and server code were not changed. Both Android APKs were built in Docker and staged under `import-artifacts/android/`; metadata/signature/ABI checks passed. Hashes and test status are recorded in `multiplayer.md`. Manual two-client retest remains pending.


## Windows client and launcher 0.0.161

Built and packaged in Docker. The .161 client/symbol ZIPs and versioned package are in `import-artifacts/windows/`; current game, launcher, updater, and PDBs were copied to the Windows artifact root. The same .161 package was rebuilt and restaged after an accidental update trigger. Package validation passed. Hashes and the pending manual multiplayer retest are recorded in `multiplayer.md`.


## PvP Bk Kimeramon crash follow-up — Windows 0.0.162

Pushed the .161 checkpoint to `battle-multiplayer` as `2fec040`. Follow-up review found species 237 is enemy-only, but slot-1 debug injection passed it through player-record lookups for stats and signature attacks. The .162 Windows build now uses the Armageddemon enemy record for the debug type/technique and handles player-record misses safely in battle, counter, and DNA-pair paths. Docker build and package integrity checks passed; test the Windows package with two clients, including Kimeramon as active slot 1, attacking, countering, and opening the team-switch menu. Full diagnosis and package hashes are in `multiplayer.md`. No Android rebuild or live manual retest yet.


## Playable Bk Kimeramon debug record — Windows 0.0.163

The user clarified the debug Kimeramon must be playable on the player side, not merely use enemy-only record handling. Windows .163 adds a temporary player-compatible `RecordsDigimon` lookup for species 237 only while the Windows PvP debug member is active. It uses the existing player-side battle actor/input path, with Kimeramon identity and Armageddemon-baseline battle data. It does not alter the persistent party/save. Docker package build passed; two-client battle testing is pending. .163 is staged locally and has not been pushed; details and hashes are in `multiplayer.md`.


## PvP debug Kimeramon model follow-up — Windows 0.0.164

The .163 name override and temporary player record already identify the debug Digimon as Bk Kimeramon (species/model 237). The player's opening model was still initialized from the saved leader before the PvP debug roster replaced its battle data, leaving Imperialdramon visible. .164 replaces that opening model after roster setup, so the existing black recolor hook now receives the actual Kimeramon model. Built with Docker and staged under `import-artifacts/windows/client-0.0.164/`; client and symbols ZIP SHA-256 values are recorded in `multiplayer.md`. Package integrity/staging checks passed. Live battle confirmation is pending. No APK, server/VPS, or UDP changes; not pushed.


## PvP debug Kimeramon peer display follow-up — Windows 0.0.165

The received Bk Kimeramon roster used the Armageddemon battle baseline on the opponent client, and that fallback record also supplied its name. The black reskin hook only recognized the local Windows debug flag. .165 keeps the Armageddemon battle stats/technique but resolves the remote visible name from Kimeramon's record and applies the Bk label and black recolor from the transmitted debug marker. The local opening model replacement from .164 is included. Docker Windows build and package checks passed; manually confirm both clients render a black Bk Kimeramon. The Android APK follow-up is recorded below. No server/UDP changes; not pushed.


## Android Bk Kimeramon peer update and branch rename — 0.0.165

Rebuilt Android ARMv7 and ARM64 in Docker with package `com.al4xdev.dw2003`, versionName `0.0.165`, and versionCode `165`. Both signatures match the .160 APK, so these install in place. Hashes and APK locations are in `multiplayer.md`. APK metadata, ABI and signer checks passed. Local branch is now `Bk-Kimeramon-Debug`, still tracking `origin/battle-multiplayer`; no commit or push. Manual paired testing remains pending.

## Bk Kimeramon remote visual follow-up — Windows 0.0.166

The two-client screenshot showed remote Bk Kimeramon colored red and obscuring the rotating battle camera. Windows .166 now applies black recolor using the transmitted debug marker on either peer and scales only marked PvP debug Kimeramon to 81.25%, with its placement adjusted to fit the smaller model. Built with Docker and staged under `import-artifacts/windows/client-0.0.166/`; hashes and validation are in `multiplayer.md`. Two-Windows manual confirmation is pending. Android, battle transport, movement UDP, server, and VPS were unchanged; no push.

## Bk Kimeramon size and peer recolor follow-up — Windows 0.0.167

The .166 screenshot retest still showed a large playable Kimeramon and red opponent model. .167 uses side-specific roster marker checks and recognizes fallback model record 382 so the remote copy follows the black recolor path. The marked model is now half-size with matching placement adjustment. Docker build/package checks passed; artifacts and hashes are in `multiplayer.md`. Two-Windows manual retest remains pending. No Android or server/VPS changes; not pushed.

## Bk Kimeramon exact roster-slot visual fix — Windows 0.0.168

The .167 helper still required a model ID alias, which may differ from the roster species on either side. .168 detects the debug marker by exact local/remote party slot, scales its root to 25%, and logs scale/recolor decisions with slot/model IDs for retest. Docker package and checksum checks passed. Artifacts and hashes are in `multiplayer.md`; two-Windows visual confirmation is pending. Not pushed.

## Bk Kimeramon local-only size correction — Windows 0.0.169

Quarter-size scaling now applies only to the locally owned marked roster slot. The opponent-side model stays at default scale, while black recolor remains enabled on both clients. Windows .169 Docker package checks passed; hashes and artifact path are in `multiplayer.md`. Manual two-client retest pending; not pushed.

## Bk Kimeramon persistent recolor and local scale — Windows 0.0.170

The .169 log showed marked local and opponent slots were detected; however, the black model pointer shared normal party recolor state and could be cleared by later model additions. .170 gives the PvP debug model a dedicated recolor pointer, clears it on model removal, and scales only the local copy to 12.5%; opponent size stays default. Docker build/package checks passed. Artifacts and hashes are in `multiplayer.md`. Manual two-client retest pending; not pushed.


## Bk Kimeramon dual-side recolor correction — Windows 0.0.171

The .170 log showed both sides adding a marked model, while the recolor state held only one pointer. .171 keeps separate pointers for local and opponent models and removes the intentional crimson tint from the black palette transform. It logs once per model texture page if direct-color texels bypass CLUT recoloring. Built with Docker and staged at `import-artifacts/windows/client-0.0.171/`; package hash and notes are in `multiplayer.md`. Manual two-client retest pending; no Android, movement, or server change; not pushed.


## Bk Kimeramon local camera framing — Windows 0.0.172

Local debug Kimeramon camera presets now double the eye-to-target distance, zooming out its own close-ups while preserving the camera for the opponent and standard battles. Built in Docker and staged at `import-artifacts/windows/client-0.0.172/`; hashes are in `multiplayer.md`. Manual visual retest pending. No Android or server change; not pushed.

## Bk Kimeramon local framing and name — Windows 0.0.173

The .172 camera change was present in the runtime log but did not give the local Kimeramon enough room. .173 raises the local marked-model camera distance from 2× to 8×. It also fixes the custom battle name glyph bytes so it displays `Bk Kimeramon` exactly. Windows package built with Docker and staged at `import-artifacts/windows/client-0.0.173/`; ZIP hashes and executable hashes are in `multiplayer.md`. Package checks and ZIP integrity passed. Please verify the local camera framing and name with two Windows clients. No Android, opponent-camera, ordinary battle, movement or server change; not pushed.

## Bk Kimeramon uses the replaced playable leader's camera — Windows 0.0.174

The .173 screenshot showed that merely moving the native Kimeramon camera back still framed the opponent Imperialdramon in the foreground. .174 retains the species of the playable leader replaced by the debug Kimeramon and uses that leader's normal player camera data for local Kimeramon shots; the 8× offset was removed. This is limited to the local Windows PvP debug model. Built with Docker and staged at `import-artifacts/windows/client-0.0.174/`; artifact hashes are in `multiplayer.md`. Please compare its shot to the same playable leader without debug Kimeramon. Manual confirmation pending; no push.

## Bk Kimeramon local size match — Windows 0.0.175

After the camera-source change, the local Kimeramon appeared smaller than the opponent copy. .175 restores local marked debug model scale to native `0x1000` and removes its matching height/depth reduction, so both sides use native model dimensions. Built with Docker and staged at `import-artifacts/windows/client-0.0.175/`; hashes are in `multiplayer.md`. Manual two-Windows size/framing check pending. Not pushed.

## PvP debug Bk Kimeramon skills and instant-death immunity — 0.0.177

The Windows O debug Kimeramon now has Mega Heal and Kimera Beam. Mega Heal uses the existing synchronized technique action; Kimera Beam reuses the Armageddemon signature animation under its own label and deals 9999. Both clients identify the temporary Digimon from the PvP roster marker, so the beam damage matches on the attacker and receiver. The marker also grants maximum instant-KO resistance and an explicit immunity check for instant-death rolls. Ordinary battles and saved rosters remain unchanged; no server or movement UDP code changed.

Built Windows .177 and Android ARMv7 .177 with Docker. Windows package and symbols are in `import-artifacts/windows/`, with the unpacked launcher/game under `client-0.0.177/`; Android APK is `import-artifacts/android/dw2003-0.0.177-android-armeabi-v7a.apk`. Android package/version/signer metadata was checked and matches the .165 signer. Manual PvP validation is pending. These changes are not pushed.

## Kimera Beam and forced-switch UI follow-up — 0.0.178–0.0.179

Kimera Beam's hit resolution now bypasses both accuracy/evasion roll paths only for the marked debug Bk Kimeramon signature move. The first KO-menu pass misunderstood the report as a turn-lock issue; the menu was actually created but not drawn. Source review found that the new P4 selector only renders while the shared HUD camera flag is on, and the KO path cuts/rebuilds that scene. .179 uses the original visible windows for both forced roster selection and form selection throughout the local KO forced-switch state. Other battle menus retain the P4 design.

Docker builds completed for Windows .179 and Android ARMv7 32-bit .179. APK package/version/signer verified against .178 for in-place update. Package hashes and artifacts are recorded in `multiplayer.md`. The .179 checkpoint was pushed to `Bk-Kimeramon-Debug`; manual two-client validation is still needed. No server/movement change.

## PvP P4 Digivolution and forced-switch menus — 0.0.180

PvP now routes Digivolution, KO roster replacement, and form selection through the P4 renderer on Windows and Android, even if the optional battle-menu launcher toggle is off. P4 scene entry is requested when each menu initializes after a multiplayer scene cut. Non-PvP behavior still follows the existing toggle. Windows x86_64 and Android ARMv7 32-bit builds were completed with Docker and staged in `import-artifacts/`. APK `com.al4xdev.dw2003` is versionCode 180 and has the same signing certificate as .179; it updates in place. Package/ZIP integrity checks passed. The user confirmed .180 is okay. This .180 update was pushed; no server, battle transport, or movement UDP code changed.

## PvP synchronized 30-second turn timer — Windows 0.0.181

The server now owns a 30-second timer for each authoritative battle turn and broadcasts its countdown to both peers. Windows .181 displays `D:30s` or `R:30s` at the top center between the health-bar areas. Sending a command stops that decision timer while action animation and the regular runtime commit/ACK finish; the following turn receives a fresh 30 seconds. If the deadline expires first, the server sends one timeout event to both clients. They discard a late command, skip without applying an attack, and prioritize the opponent's queued event. Defender runtime commit/ACK synchronization remains in place. A disconnect pauses the remaining turn time while the existing 60-second reconnect grace remains separate.

Docker builds completed for the Windows client/launcher .181 and the self-contained Windows server executable. Client ZIP SHA-256: `cd106b70f8bb9927411de2620f1cb74d79ca81bbab8d30f2bf3d07019072397b`; symbols ZIP: `33184c7453c38dfc1284778a2d89af508129822773c648be81d305c6f2130d7c`; server EXE: `d3d1143b7ea2e9cfaaa4c8f0f229de84ddd2a66c41d92bd14770579d37ff785e`. Client and server artifacts are staged in `import-artifacts/windows/client-0.0.181/` and `multiplayer/server/artifacts/win-x64/`. Server publish and client compile/package checks passed. Manual two-Windows timeout testing remains pending. No Android APK was built and the VPS has not yet been deployed; older Android builds cannot consume the new timeout event yet.

Still pending: investigate the attacking-client crash when its peer force-closes during an attack/commit, across both roles. The Player Raider Inn-cancel rule and one-hour cooldown after a completed Defender battle remain pending Alex's approval; AI Raider is excluded. Decide whether a disconnect-aborted battle counts toward that cooldown before implementing those approved rules.


## PvP aggregate damage commit — Windows 0.0.186

A completed attack/combo reports one aggregate effective HP loss with the existing authoritative runtime snapshot. The receiver applies the snapshot only after server relay, while both clients hold the displayed HP bars through commit/ACK so predicted HP does not appear authoritative early. The current TCP battle relay is unchanged; movement UDP and server code are unchanged.

Built in Docker for Windows x86_64: client 0.0.186. ZIP SHA-256 078b9fed2043405218a8425df5d8e7fded0b790d5581a2d2cd9370121d940cc6; symbols 06ff10983c303f6d5a6074dca5b08cea247603d18265cb8e2940def5890b7916; game EXE 87b46d12c5d21e832a52294d92aaf1398135134d403e83bf6e4bbfc116a90aaa. Files are staged under import-artifacts/windows/client-0.0.186/ and import-artifacts/windows/. Windows package/ZIP checks passed. No Android build or PvP gameplay retest yet.


## Attacker-local HP display timing — Windows 0.0.187

Checkpoint .186 was pushed to Bk-Kimeramon-Debug first (a804153). The new Windows .187 build lets the current action owner show its predicted HP-bar result locally. The other client still holds its display until the authoritative snapshot is received and applied, and the existing ACK gate prevents its next turn from starting early. This is a display-timing change; the Defender-authoritative commit and transport paths stay the same.

Docker built Windows x86_64 client .187. Client ZIP SHA-256 7096792618eb2943a540f5f5ec7d83c5c76e04fbdb5794e512391aac57c77b0c; symbols a3c6c55e45116e1204df1954e97057bb64bb49343403c9bc628f75f86c17dd91; game EXE 34681ca50e2434e574aaf92729b5a18f7b16384c1a7c6aedb7c3b43ffe6dc691. Package checks passed. No Android build or PvP retest has run. This fix is after checkpoint a804153 and has not been pushed.


## PvP healing and damage deltas — Windows 0.0.188

The battle commit now includes signed HP deltas for all six party slots: negative for HP loss and positive for healing. This covers technique and passive healing as well as damage. The non-acting client applies the authoritative runtime snapshot on commit receipt; the existing ACK still prevents its turn from starting before the update. Local action-owner bar timing remains as in .187.

Docker built Windows x86_64 client .188. Client ZIP SHA-256 a808a02158869492e7af00489a797c13165a5a5bea2f641f49ff17e684d3ca17; symbols 65340a603f2f0d185cdc462cd0755dad15d32f42d352524cbd37b56a50d5ffec; game EXE a239d0d688a0bbfb6f3c13b483e803a99bf0da7099e6701f9d66589070cd3117. Windows package and ZIP checks passed. No Android build or multiplayer retest yet; current code is not pushed.


## PvP remaining-HP synchronization — Windows 0.0.189

Kept the current action/commit/ACK order. Battle commits now send active Defender and Raider absolute remaining HP explicitly, validate those values against the included full-party snapshot, and apply them directly. Both clients snap their health bars to the committed state before allowing the next turn. Logs report active remaining HP on send and receive. Built in Docker; Windows package and ZIP checks passed. Client ZIP SHA-256 `1967eaf8c70cfe9294b2ce155839c78363a3f1fdcf7dd1c0f9cec9281074b05b`; symbols ZIP `53f2fbef847a2ed6af87976ee08c8d21b639e9fcd3837046fc1c9aa9e0294acd`. Android ARMv7 .189 was subsequently built and verified as an update; see the Android .189 entry in multiplayer.md. Manual paired retest remains. No server change or push.


Android ARMv7 .189 was built in Docker for the same PvP remaining-HP commit change. APK `import-artifacts/android/dw2003-0.0.189-android-armeabi-v7a.apk`, package `com.al4xdev.dw2003`, versionCode 189; signer matches .185 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates in place. SHA-256 `fb2f87b05b789a44131089d2dfa40206a80d93cbd0167dfd1931a8aa01d48d6d`. ABI/package/version/signature checks passed. ARM64 was not built; manual PvP retest remains.


## Forced-switch wait state and HP-bar animation follow-up

After checkpoint `7432579`, the client now keeps a still-valid local turn visible during a KO forced-switch commit handoff and retains the paused countdown. It hides PLEASE WAIT only if that turn has not already been used; input stays locked until the authoritative switch commit is applied. The server resumes that same turn's remaining time after the commit ACK. Committed HP changes animate over 30 frames; switching active Digimon initializes the new Digimon's bar directly. Docker built Windows client/launcher .190, Android ARMv7 .190, and server win-x64 .190. APK package/version/signature/ABI and Windows ZIP/checksum checks passed. Server EXE is `multiplayer/server/artifacts/win-x64-0.0.190/dw3-multiplayer-server.exe`; it must be deployed with clients .190. ARM64 and manual gameplay retest remain pending.

## PvP forced-switch double PLEASE WAIT — client 0.0.191

The paired-client symptom was that both sides remained on PLEASE WAIT after a KO replacement. Source review found that the server correctly emits a `raid.battle.timer` message with `active=false` both when pausing a timer and when a command consumes it, while a real expired turn is a separate `raid.battle.timeout` message. The client had treated every inactive timer message as an actual timeout. During forced switch this marked the same turn expired on both clients, invalidating the saved owner turn and leaving both command UIs locked.

Client handling now treats inactive `raid.battle.timer` as a pause/stop only. It preserves the remaining seconds and valid owner through forced-switch synchronization, then restores that local action after the runtime commit/ACK barrier completes. The other role remains waiting until the authoritative next turn. The previously requested 30-frame committed HP-bar interpolation and switch-member direct bar initialization remain included. No server source change was needed for this follow-up; the earlier server .190 build still contains the forced-switch timer pause/resume behavior and should be deployed with these clients.

Docker built Windows x86_64 client .191 and Android ARMv7 32-bit .191. Windows client ZIP SHA-256 `affb1e0f6282cef5364d54fe5f7740b78c84a34a43d613643010f3aca6952113`; symbols ZIP `83ef89eb92e206daea0cff906ee675e0f8dc5eecb91138f1924f4cffff2198fd`; game EXE `ef683e9beb2f9ecfee9b79dbc6ec61466c0c55bfc7b610124ecad34d26ad1b9a`. Android APK is `import-artifacts/android/dw2003-0.0.191-android-armeabi-v7a.apk`, package `com.al4xdev.dw2003`, versionCode 191, ABI `armeabi-v7a`, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matching .190 for update-in-place; APK SHA-256 `1bf2f9256e917578b098f1c1637d9fa5ff475c52ce39e6b0edbdc707e97b53de`. Windows ZIP integrity and checksum manifest, APK package/version/signer/ABI checks passed. No two-client gameplay retest yet; specifically confirm the owner gets the action menu after replacement commit/ACK and the other client alone shows PLEASE WAIT. ARM64 was not built. Not pushed.

## Source rollback to PvP checkpoint 0.0.189

Per request, client and server source files were restored exactly to checkpoint `7432579` (PvP .189). The .190/.191 build artifacts and historical notes remain preserved, but those artifacts do not match the restored source. The server rollback was pushed as commit `2bc2155` to `Bk-Kimeramon-Debug`, after server commit `2845585`; server and client source content now match checkpoint `7432579`.

## Client rollback release built from PvP .189 source — version 0.0.192

Built Windows x86_64 and Android ARMv7 32-bit clients from the restored .189 source so .191 installations can update without Android version downgrade. This is a packaging version bump only; the multiplayer client code matches checkpoint `7432579`. Android package `com.al4xdev.dw2003`, versionCode 192, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`; APK SHA-256 `0d2a664431618ec28f320d8ecdc9d768009099864e1c4fb6c8d25e96f64f6b91`. Windows package ZIP SHA-256 `a0974c8fced6a32da0d628bee7294b6428664507a09dfcd4aee955d6afe0a425`; symbols ZIP `1a7357982d754288fe184c8a62ad3564caf28b0ae014c0aecfa129eddaea3fe1`; game EXE `d81769351fda7e70ca7efa13eef6f61596500038d6fd0dfa5f972ce88501ada8`. Windows ZIP/checksum checks and APK package/version/signer/ABI checks passed. ARM64 and paired gameplay retest were not done. Server rollback source is already pushed in `2bc2155`; pull that branch and run the server from the .189 source.


## Rollback .189 client artifacts completed — package 0.0.192

Follow-up to the earlier .192 packaging entry: Android ARM64 (`arm64-v8a`) is now built as well as ARMv7. APKs are staged under `import-artifacts/android/`: `dw2003-0.0.192-android-armeabi-v7a.apk` (SHA-256 `0d2a664431618ec28f320d8ecdc9d768009099864e1c4fb6c8d25e96f64f6b91`) and `dw2003-0.0.192-android-arm64-v8a.apk` (SHA-256 `5d1876aaea61d120efe924cb963896cc358f82524eca6738d763093396f975d8`). Both use package `com.al4xdev.dw2003`, versionCode 192, and signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching the existing update channel. Windows x86_64 `.192` package was already built from the same restored `.189` gameplay source and remains staged under `import-artifacts/windows/`. APK metadata, ABI contents, signature, checksums, and Windows ZIP integrity were checked. Removed older versioned APK files from `import-artifacts/android/` and `dist/`, keeping `.192`. Manual paired gameplay retest remains pending.


## PvP committed HP-bar interpolation — Windows client 0.0.193

The PvP HUD now eases an authoritative HP correction over the existing 30-frame bar animation when the active party slot is unchanged. If the active slot changes, the bar initializes to that replacement's committed HP. A newer commit retargets an in-progress animation from the currently displayed HP. Runtime HP application and commit/ACK timing are unchanged. No server or protocol changes were made.

Docker built Windows x86_64 client/launcher/updater .193 from the current worktree. The game executable reports version `0.0.193`. Package ZIP SHA-256: `b1cda5e4c8656e8cb17ba4db2ed17d2e3c33478dabf8e7926783b55e9a135680`; symbols ZIP: `6851f909305a5f16eff49596970a63b66aa55c99dd4cb10fd7b030da846e207b`; game EXE: `7c7c893dcaa7d3915db8f9b20068e9ef06d8cd04d476a09f96dd0b7b594c4624`; launcher: `91d6f54defcea65d4d8e1577cfa96dea1eac53bb92d0585a13f2483399cfa8ba`. Artifacts are staged under `import-artifacts/windows/`, with the extracted package at `client-0.0.193/dw2003-0.0.193-windows-x86_64/`; previous direct .192 files are preserved in `archive-before-0.0.193/`. Package metadata/import checks, checksums, ZIP integrity, version stamp, and direct/package executable equality passed. Android was not built, manual gameplay testing remains pending, and this change has not been pushed. The server remains at the .189 rollback.


## Android ARMv7 follow-up for HP-bar build 0.0.193

Docker built the Android 32-bit `armeabi-v7a` APK from the same worktree as Windows .193. APK: `import-artifacts/android/dw2003-0.0.193-android-armeabi-v7a.apk`; package `com.al4xdev.dw2003`, versionCode 193, versionName `0.0.193`; signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .192 so it can update in place. APK SHA-256: `523356c09be5c1552caf34611a0cb1a50a6db3624bd8af932d397fdd7893c990`. The APK contains `armeabi-v7a` native libraries. ARM64 was not built for .193; the existing .192 ARM64 APK remains available. Build, package/version/ABI/signer and checksum checks passed. Manual gameplay test remains pending; no server change or push.

## Multiplayer battle .202 PLEASE WAIT follow-up — Windows .203

The fresh .202 trace showed the receiver applying the authoritative runtime snapshot but never reaching the HUD interpolation callback required to send commit ACK. The owner kept retrying the same snapshot, leaving both clients on PLEASE WAIT. .203 now ACKs after the snapshot is applied to battle state; HP-bar lerp continues independently. The KO-message and peer KO-presentation barriers remain, so lethal actions still finish the death presentation before forced switch. Windows .203 package and symbols ZIP validated in Docker; manual paired retest is pending. Server and movement UDP unchanged; Android not rebuilt.

## Android ARMv7 follow-up for PvP ACK build 0.0.204

Docker built the 32-bit `armeabi-v7a` client from the .203 ACK-barrier source. APK: `import-artifacts/android/dw2003-0.0.204-android-armeabi-v7a.apk`, package `com.al4xdev.dw2003`, versionCode 204. Signer SHA-256 matches .193 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`); APK SHA-256 `0fb919ba66aa19410eec3f362d73c86b399b6d10daf7430d9848f3df637601f1`. Build and ABI/signature checks passed. Manual gameplay retest remains pending.

## DigiLab Bk Kimeramon debug-slot behavior

The Windows debug partner is registered on DigiLab load when multiplayer is started; pairing is not required to withdraw it. Its base save record remains the original partner slot. PvP roster capture temporarily exchanges that marked member as species 237, and the multiplayer battle hook selects the Bk Kimeramon model. Offline single-player battles use the underlying partner model, by design. Android has no DigiLab debug-slot registration. The .203 Windows package and .204 32-bit Android APK were pushed to `Bk-Kimeramon-Debug` in commit `8fdd577`.


## PvP Auto Recover and action commit barrier — Windows .214

The .213 retest still showed PLEASE WAIT after Auto Recover. The remaining blocker was the receiver waiting for the HUD interpolation callback before sending the runtime commit ACK. The callback can be absent or delayed for a passive heal even though authoritative HP/status state has already been applied. The ACK now follows successful runtime snapshot application; the HUD keeps its existing interpolation independently. The KO message/presentation mask still delays ACK until the required KO event finishes. Ordinary attacks, techniques (including heal/buff), multi-hit techniques, and gear Auto Recover all use the same completed-action snapshot/ACK path; each multi-hit action commits after the full action animation. Items remain unavailable in PvP. Server code and movement UDP are unchanged.

Docker built Windows x86_64 client/launcher/updater .214 and staged it at `import-artifacts/windows/client-0.0.214/package/`. Client ZIP SHA-256: `5efe5ec9dcdc1f64b5d4bc6e1ba449d062dc35910ac8b130dd0c200c7635244c`; symbols ZIP SHA-256: `3cd2740d3c1cf203600a19c00d1570b83f424d70494cae80194487951ad6eec3`. Package import checks passed. A paired gameplay retest is pending. Android was not built because the release keystore was unavailable; a debug-signed APK cannot update-install over the existing release-signed package.

## Auto Recover and KO synchronization follow-up — Windows .215

Restored the .213 receiver HP-bar/KO barrier for ordinary actions; Auto Recover ACKs only after its matching type-6 regen event completes. Added a fallback to enqueue a missing owner-side KO animation after the receiver applies the commit, and send/retry its presentation ACK independently of the commit-ACK state. The defeated client's forced switch remains gated by that presentation ACK. Windows .215 was built with Docker and staged at `import-artifacts/windows/client-0.0.215/package/`; paired Auto Recover and KO tests remain pending. This follow-up adds no protocol change; the existing client commitId protocol edits in the working tree are included in .215. Server and movement transport code were not changed. Android was not rebuilt and nothing was pushed.

## Auto Recover no-op commit ACK — Windows .216

Windows log `/mnt/c/Users/Nanda/AppData/Roaming/dw2003/logs/game.log` shows battle `2881629454`, turn 1: Auto Recover ran on both peers, then the Defender owner sent a regular commit (`passive=0`) with no HP delta and unchanged active members. The receiver applied that snapshot but waited for the HUD HP callback; because no HP bar needed to move, the callback never released the ACK. The owner retried the same commit until the clients closed. This was an ACK/HUD no-op deadlock, not a server or UDP failure.

The receiver now detects a snapshot whose full-party HP and active members match the turn baseline and releases the HP-bar ACK gate without waiting for a nonexistent lerp. Changed HP and member switches still wait for the HUD; passive type-6 regen still waits for its matching animation event. Windows .216 was built in Docker. Launcher: `import-artifacts/windows/client-0.0.216/package/dw2003-launcher.exe`; game: `import-artifacts/windows/client-0.0.216/package/dw2003.exe`. Client ZIP SHA-256: `e0a88f35d9053555c658c4ddedb44d872662a8609193f3c6a49aca81d9d2d71c`; symbols ZIP SHA-256: `a8958288c8da07adc536423a969e7a0d2395bc0f82ca43034e164d57f41343a0`. Package GUI/import checks and ZIP checks passed. Two-client retest remains pending. Android ARMv7 was built afterward; server and UDP were unchanged. Source and notes were pushed in commit `67c5fd7` on `Bk-Kimeramon-Debug`.

Android ARMv7 (.216) was built in Docker from the same source. APK: `import-artifacts/android/dw2003-0.0.216-android-armeabi-v7a.apk`, package `com.al4xdev.dw2003`, versionCode 216, ABI `armeabi-v7a`, SHA-256 `85d6ae88742f609b879664708c593b9ae5aff618e46b537764d4eb129a50fcb8`. Its signer fingerprint `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches the existing .204 APK, so it can update-install over that build. Two-client Android gameplay retest remains pending; server and movement UDP are unchanged.

## PvP battle-entry disconnect guard — Windows and Android ARMv7 0.0.217

A disconnect before the first authoritative PvP turn no longer leaves the survivor in the 60-second reconnect freeze during the battle-loading transition. The client detects that no turn/command/commit has started, triggers the existing no-winner exit, and returns Raider to origin or Defender to the contact map. Normal reconnect behavior after the first turn remains unchanged. Server and UDP movement were not changed.

Built both clients in Docker. Windows package is at `import-artifacts/windows/client-0.0.217/package/`; client ZIP SHA-256 `1c96689e9cdea767d430db94fcd23e352369627d80b1ccd42499ac0c85235e14`, symbols ZIP `558eeb90821f780e168bd29095dd2398a146db3fd4484fa172b94799f8450453`. Android 32-bit APK is `import-artifacts/android/dw2003-0.0.217-android-armeabi-v7a.apk`, SHA-256 `40ba100f2d23dc28d5ca3f95272ff0ccaa3add2d0f5a0fa208bff2eb232b0c19`; signer matches .216 for in-place update. Package checks passed. Manual paired transition-disconnect retest remains pending. No push or VPS deployment was done.


## PvP first-turn PLEASE WAIT follow-up — Windows and Android ARMv7 0.0.218

Windows received and applied Defender's first runtime commit, but never sent the HUD HP-bar ACK; Android therefore retried the same commit. The HUD completion callback is now tied to the pending commit ID and confirms both displayed sides against that snapshot before ACK. The 5-second recovery log now includes actual versus expected member, HP, and movement state, or reports that no matching callback ran. HP interpolation and turn ordering are preserved; server and UDP code were untouched.

Windows Docker package: `import-artifacts/windows/client-0.0.218/package/` (ZIP SHA-256 `05057285e6dceee4fc1d31414e4e90e4ef438dc6e495cf540f5be3d8727805b2`; symbols ZIP `a822638c4ea755770c2c15e8c8d663897a2c45675f7a45e5e28c6740861188ff`). Android 32-bit APK: `import-artifacts/android/dw2003-0.0.218-android-armeabi-v7a.apk`, SHA-256 `6ec1149f6fa53dae05cfcb34f4699b48d196e0fe0192a3ec56068df554c448a6`; package/version/ABI and signer match the .217 update channel. Manual two-client retest remains pending. No push or VPS change.


## PvP turn-1 PLEASE WAIT follow-up — client 0.0.219

The live Windows log shows the receiver applied Defender's turn-1 authoritative HP (`4738/4881`) but never sent commit ACK; repeated commit retries continued until the 60-second peer grace expired. This is client-side HUD callback/ACK gating; the server remained up and movement UDP is unrelated. The HUD no longer stores a commit ID that can become stale: it reports bars against the active pending commit ID. ACK still waits for both authoritative bars to show the correct active member/HP and finish lerping. Diagnostics now say whether the HUD callback did not run or its bar values still differ.

Docker built Windows .219 and Android ARMv7 .219. Windows package `import-artifacts/windows/client-0.0.219/package/`; client ZIP SHA-256 `48554f9b4e5312e8a011fb8fdfc43596e482bc9865fd3557e953a8e198c56f37`, symbols ZIP `24cde53db31b8fd060949377619003f519d9ace00fd7fc201c464ae4916aaeac`, game `e87ddb68198db9d10540a636d68b17a3023dfb520a978907086e01a114c8378b`, launcher `682ad1dc6273851d0deceaede0e4026836fcd5d9f3ef46cda714eb46188894da`. Android APK `import-artifacts/android/dw2003-0.0.219-android-armeabi-v7a.apk`, versionCode 219, ABI `armeabi-v7a`, signer same as .218, SHA-256 `4ece587f03c79ef3761ba83134ee0902a5a87e64f60f430dd332ee856ba754c4`. Package, checksum, ABI, and signer checks passed. A two-client gameplay retest remains pending. No server build, deploy, or push.

## Current PvP follow-up — client 0.0.220

The .219 Inferno stall and missing initial health bars while waiting had one cause: PLEASE WAIT returned before the battle HUD was created. The HUD handles HP interpolation and receiver commit ACK. Client .220 initializes it before the wait return. This covers the shared action commit path for attacks, techniques, multi-hit actions, and HP-changing effects. Turn ownership, server, protocol, and UDP movement were not changed. Docker builds completed for Windows x86_64 and Android ARMv7; Windows package is `import-artifacts/windows/client-0.0.220/package/`, Android update APK is `import-artifacts/android/dw2003-0.0.220-android-armeabi-v7a.apk` (versionCode 220; same package and signing identity). Paired manual retest remains pending. No server deployment or push.

## Latest PvP retest — Windows .220 still stalled; Windows .221 ready

The .220 Windows logs for battle `1489584736` show the receiver stayed at command phase 0 while the other peer owned turn 1. It applied the Impact Rush snapshot but its HUD callback still did not run; the earlier step-2-only HUD creation could not fix this order. Windows .221 now opens command phase 1 during battle setup after PvP rosters are initialized, ensuring the HUD exists before the first turn/wait. Nanda confirmed that the Windows .221 HUD works. Windows package: `import-artifacts/windows/client-0.0.221/package/`; ZIP SHA-256 `db87e2edd6d3d8536c468ecbfaf060c102d20f1e6c16227a21503499fb8b5ba6`, symbols ZIP `c9713a4f005478467e89c59ea441d65bd58b9b67d016a8081e721d571d1601d0`. Android ARMv7 APK `import-artifacts/android/dw2003-0.0.221-android-armeabi-v7a.apk`, versionCode 221, package `com.al4xdev.dw2003`, signer matches .220, SHA-256 `1c568fd82d4843549ba44dded86de5b03573c60454f3fc86847f78215a5008d4`; APK package/version/ABI/signature checks passed. Android manual retest is pending. No server change, deployment, or push.

## PvP peer KO presentation watchdog — Windows and Android ARMv7 0.0.222

The January 1 Android log showed that the peer applied a KO commit but never completed the enemy-side KO reaction callback or sent its KO presentation ACK. The turn owner then waited until its existing 60-second presentation-ACK timeout and aborted. The log does not point to the server or movement UDP. In PvP, the enemy-side KO script now has a 15-second watchdog: normal animation completion is unchanged; if the script remains alive past the limit, it is ended so the KO message, presentation ACK, and forced-switch flow can continue. A genuinely stalled reaction can have its remaining animation cut short after 15 seconds. No server, protocol, or UDP code changed.

Built from the current `Bk-Kimeramon-Debug` working tree in Docker. Windows x86_64 package: `import-artifacts/windows/client-0.0.222/package/`; client ZIP SHA-256 `987280d9976ca27f772a485aec6aae21edde9a7381266258fb86c1c214fe9dbf`, symbols ZIP `aa993256a9eceeaf684e8495db37c96e6385f264192740ceaf8f4dd2ecd4935b`, game EXE `0728751542178d7d99819b512b359600173cb0324a4287290271f796396061f`. Android 32-bit APK: `import-artifacts/android/dw2003-0.0.222-android-armeabi-v7a.apk`, package `com.al4xdev.dw2003`, versionCode 222, ABI `armeabi-v7a`, signer matches .221 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), APK SHA-256 `b6fcdfd804dbe90d4c7db134d9d8b0484ccbd1180103af20b6ea0ea71c085459`. Windows ZIP checksums, APK signature, package/version/ABI, and staged checksums passed. Paired manual KO/disconnect retest remains pending. No push or VPS deployment.

## Raider field ghost after battle peer disconnect — built in client 0.0.223

Windows `logs/game.log` shows battle `2418120406`: the peer disconnected at turn 9, Defender resolved the result, then after the map transition the client logged `player raider: appeared on map 0x206`. The battle disconnect flag was discarded at battle finish, leaving the field session active; a later field frame could respawn its Red Ghost. The client now invalidates field-proxy pointers without touching FIGHTSTG models, carries a cleanup-pending flag across battle teardown and result transitions, and removes the ghost/stops the old pairing when FIELDSTG owns the live map heap again. A local Raider still follows its saved-origin return. Client-only change; built in 0.0.223. Manual retest remains pending.

## Windows and Android client 0.0.223

Added the PvP-only Bk Imperialdramon PM debug partner through the existing Windows DigiLab debug path. It retains the normal party, uses the black Imperialdramon PM model and battle name, and maps Omega Blade's technique and animation ID 0x66 to Chaos Blade with 9999 debug damage. Included the Raider peer-disconnect field-ghost cleanup: it waits for FIELDSTG before clearing the field proxy and preserves the normal battle model lifetime. No server or UDP movement changes.

Docker build outputs: Windows x86_64 package import-artifacts/windows/client-0.0.223/package/, ZIP SHA-256 218f5f1269ee9d646d5bfd65033ef35a7881f88b6bfffddfcf3b89c0ff5b2fc5, symbols ZIP a512478ed4fc3fa399bb50f874020ce150d40b77ff8d63b1e5602702d0b63fb8, game EXE 33a8ecc3a9b9cd8ac5d17e5f247783d0fa3366678ba996b87bc3c52a28bfbfc7. Android ARMv7 APK import-artifacts/android/dw2003-0.0.223-android-armeabi-v7a.apk, SHA-256 78d60f13b3ab29c9343df11e46ac0f595d2370b8e231aaf87174b6da9919c92e; Android ARM64 APK import-artifacts/android/dw2003-0.0.223-android-arm64-v8a.apk, SHA-256 f3f264eadf84b6e70ad7d47e8bd2008f79f52b11bfe2d03b98107ab23246baf8. Both APKs are package com.al4xdev.dw2003, versionCode 223, signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d, matching .222. ZIP, package metadata, ABI, signer, and checksum checks passed. Manual PvP testing remains pending. No push or VPS deployment.

## Android DigiLab Bk Imperialdramon PM — 0.0.224

Android's PvP DigiLab debug setup now adds only Bk Imperialdramon PM in an unused partner record while multiplayer is active. The partner can be withdrawn without replacing the party. Bk Kimeramon remains Windows-only. Android shares the existing PvP PM battle marker, black model and battle-name handling, and Chaos Blade 9999 debug damage. Windows and server behavior are unchanged.

Docker APKs: import-artifacts/android/dw2003-0.0.224-android-armeabi-v7a.apk (SHA-256 a579242f0d3efcd13a7351c8cadb8b5c07a0d4e3a62325d80d6773c04f5ccf93) and import-artifacts/android/dw2003-0.0.224-android-arm64-v8a.apk (SHA-256 00d27972185be4a6a6b661c8d192812865bf3094cb3f19bb17854c63c206ebf8). Package is com.al4xdev.dw2003, versionCode 224; signer SHA-256 matches .223 for update installation. Package, ABI, signer, and checksum checks passed. Manual Android DigiLab/PvP test pending. No push or VPS deployment.

## PvP camera preset correction for Bk Imperialdramon PM — .224/.225

The debug PM battle setup used camera species 382 unconditionally. It now saves the DigiLab partner's original species before changing the battle species, using the same camera selection as Bk Kimeramon. This avoids selecting the enemy-style camera preset for the playable debug partner. No server, movement, roster, or damage behavior changed.

Docker outputs: Windows x86_64 .224 at import-artifacts/windows/client-0.0.224/package/ (ZIP SHA-256 1e7c79d2c182e552b4dbb92f3956bd862e98851ecb5c62f3a15af7ca65c509db; symbols ZIP 7afa9e6131ed8181cac0c5613a8235e1760e80b5d9885fbee651b92992555226; game EXE 51049cc214e8f036b95e7088a96e7ab12345f3f8e7e2d1a098f6e954b5b175b6). Android ARMv7 .225 at import-artifacts/android/dw2003-0.0.225-android-armeabi-v7a.apk (SHA-256 be82630c0872c93b65cb8b640ce263a25bad4ca923e5fc1c78b2dc3c996663ec; package com.al4xdev.dw2003; versionCode 225; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d, same as .224). Android ARM64 remains .224 without this fix, per the requested 32-bit build scope. Artifact and signature checks passed. Manual camera/PvP retest pending. No push or VPS deployment.

## Android ARM64 follow-up — 0.0.225

Docker built the 64-bit Android APK for the same .225 source as the ARMv7 build. Artifact: `import-artifacts/android/dw2003-0.0.225-android-arm64-v8a.apk`; package `com.al4xdev.dw2003`, versionCode 225, ABI `arm64-v8a`. Its signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches the .224 ARM64 APK, so it updates in place. APK SHA-256: `6ec17224e9a9ff21066d6a615b3e02ae268e9e78f30227996ea97c5f4833e4b3`. Both .225 Android ABI hashes are in `import-artifacts/android/SHA256SUMS-android-0.0.225.txt`. Build, package/version, signer, ABI and archive integrity checks passed. Manual PvP camera retest remains pending; Windows stays .224. No push or server deployment.

## Android ARM64 hardcoded multiplayer endpoint — 0.0.226

The ARM64 Android build now uses `ws://38.47.176.12:7443/ws/raid` directly from the game client, so its multiplayer startup no longer depends on the launcher server field. This is guarded by `__ANDROID__ && __aarch64__`; ARMv7 Android, Windows, and the multiplayer server retain their existing configuration and transport behavior. Docker built `import-artifacts/android/dw2003-0.0.226-android-arm64-v8a.apk`, package `com.al4xdev.dw2003`, versionCode 226, ABI `arm64-v8a`. Its signer matches .225 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`) for update installation. APK SHA-256: `df5e3f84c0bb6d45ed84374a53abdc9f79cc1bb9c634c16136bfcb80928822fd`; checksum manifest: `import-artifacts/android/SHA256SUMS-android-0.0.226.txt`. Build, package/version, signature, ABI, embedded endpoint, and archive integrity checks passed. Device matchmaking retest remains pending. No commit or push.

## Player Raider hunt cancellation on Inn/Submarimon — Windows 0.0.227

The Defender now ends the matched field hunt on entering an Inn or boarding/using Submarimon. It removes the field ghost and stale pose state; the Raider follows the existing field-disconnect cleanup and returns to its saved origin. Submarimon session shutdown is immediate, while actor cleanup waits until FIELDSTG finishes the warp. Defender matchmaking resumes after it returns to a normal field. Battle setup, active battle/result routing, the 60-second reconnect grace, Velvet Room, AI Raider, server, and UDP movement are unchanged.

Docker Windows x86_64 0.0.227 package: `import-artifacts/windows/client-0.0.227/package/`. Client ZIP SHA-256 `4a51b45f57ed7528893d974c5b0fcc7fdefdb53066ba88d968581f07e32fca0f`; symbols ZIP `8b42eaeb4a0cc179bc459677c07cef96b3b1c766a38dc67b0802101ec670b109`; game EXE `61969867163c1c09f6cd0d37bf190dab06fd06efe12dabe9116b237d1247898a`. Android ARMv7 32-bit APK: `import-artifacts/android/dw2003-0.0.227-android-armeabi-v7a.apk`, package `com.al4xdev.dw2003`, versionCode 227, ABI `armeabi-v7a`, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matching .225, APK SHA-256 `43db81d3e92d9d165846f27f2c4b8de013714489403d5b2eeb2a795c36c81fbf`. Package/version/ABI/signature/checksum checks passed. The user reports the Android ARMv7 manual test passed. No server build/deploy or push.


## Android multiplayer endpoint for both ABIs — 0.0.228

Both native Android builds now select `ws://38.47.176.12:7443/ws/raid` in the game client. Android no longer shows or reads a server URL in its launcher; Windows launcher configuration and the server are unchanged. Docker built ARMv7 `import-artifacts/android/dw2003-0.0.228-android-armeabi-v7a.apk` and ARM64 `import-artifacts/android/dw2003-0.0.228-android-arm64-v8a.apk`. Both use package `com.al4xdev.dw2003`, versionCode 228, and signing certificate SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching the previous APKs for update installation. APK SHA-256: ARMv7 `862d2749d6f0a5870436e2759779d6cc3bd00d6c8725145bf9f40f86fdf4c1ff`; ARM64 `ee936280bc930d81b11795b4f3c46510c1c394d19638515b022a8cbfa025eb00`. ABI contents, package/version, signatures, and APK checksums verified. Device matchmaking retest remains pending; no server deployment or push.


## Raider may cancel a pending target offer with L2 — Android 0.0.229

L2 now switches Raider back to Defender while matchmaking and can cancel a server `MATCH_READY` target offer before the Raider accepts with A. Canceling closes that pending socket, clears its provisional Raider origin, and reconnects as Defender. Once the Raider accepts the offer or enters the match, role switching remains locked. The Android launcher still has no server URL setting; both ABIs retain the hardcoded endpoint. No server source/configuration or Windows client change.

Docker built `import-artifacts/android/dw2003-0.0.229-android-armeabi-v7a.apk` and `import-artifacts/android/dw2003-0.0.229-android-arm64-v8a.apk`. Both use package `com.al4xdev.dw2003`, versionCode 229, and signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .228 for update installation. APK SHA-256: ARMv7 `563002e0b31ac52ad521b14a0ebcfaef3dd836d363e2abd2b312b8bd42379378`; ARM64 `92cf5f205f7d48928d20372a78757a1b16dc63b3a3a71b7cccc9ca8a7090ccce`. Both binaries contain the L2 cancel path and hardcoded endpoint; package/version, ABI, signing certificate, and checksums verified. Manual device retest pending; no server deployment or push.


## Windows client uses embedded multiplayer endpoint — 0.0.230

Windows now uses the same baked-in `ws://38.47.176.12:7443/ws/raid` endpoint as both Android ABIs. The Windows launcher no longer exposes a SERVER URL row or passes `DW3_MP_SERVER`; its Defender/Raider role behavior remains unchanged. Windows package built with the Docker builder: `import-artifacts/windows/client-0.0.230/package/dw2003-0.0.230-windows-x86_64/`. Client ZIP SHA-256 `4fb21280ce1c565f8907c8736c8733038d919a24310276ed9b198f4932be3606`; symbols ZIP SHA-256 `6e93cfc93799cc7f0464b04e7ed6341e26b2f36ec282245d0221efbd52ed5dbb`; game EXE SHA-256 `6e85413d252d74563a9140f02265164f40bebc8ba733064ab1b8d783d60ace0b`; launcher SHA-256 `d9ceda7a2e4c95d4d3364bde753b693063e697d5fad990388679e5888bc179c8`. The URL is present in the game EXE and absent from the launcher; the launcher URL row is absent. GUI/manifest/import checks, ZIP integrity, and checksums passed. Manual Windows matchmaking retest pending; no server change, deployment, or push.
