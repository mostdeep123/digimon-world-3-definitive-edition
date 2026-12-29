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

- Windows game: `import-artifacts/multiplayer-prototype/windows/dw2003-multiplayer-prototype.exe`
- Windows launcher: `import-artifacts/multiplayer-prototype/windows/dw2003-launcher-multiplayer-prototype.exe`
- The launcher starts `dw2003.exe` beside itself by default; the current Windows game and launcher are version `0.0.87`. Windows `0.0.86` is preserved under `windows/archive-0.0.86/`; `.85` and earlier builds remain archived.
- Android ARM32 update APK: `import-artifacts/multiplayer-prototype/android/dw2003-0.0.87-android-armeabi-v7a.apk`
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
