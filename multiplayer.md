# Red Ghost multiplayer rules

## PvP HP commit order

- The client that owns the current turn is authoritative for that action. It updates its own HP bars from the completed action, then sends the absolute remaining-HP/runtime snapshot through the server relay.
- The other client applies that snapshot to its battle runtime and queues the HP target for its HUD before acknowledging it. The action owner must not begin its next battle event until that ACK arrives.
- The receiving HP bar may continue its visual interpolation after its authoritative target is applied; the next event stays locked through the authoritative apply-and-ACK handoff.
- Defender still selects and relays turn ownership. It also remains the snapshot source for timeout skips, forced-switch completion, and its standalone passive-regen event. The server remains a relay and movement UDP is unrelated to this transaction.

The 0.0.195 Windows test with Impact Rush showed that the earlier client change still sent every normal attack snapshot from the Defender. That did not make the attacker's local result authoritative. The client now sends normal action commits from the current turn owner; either role can send and ACK the same runtime snapshot. Defender-origin commits remain for timeout skips, forced-switch completion, and its standalone passive-regen event. Server relay code is unchanged. Both clients must use this protocol change together.

The first .196 paired test then stalled on both PLEASE WAIT banners. The Windows log showed the peer receiving and applying turn 1's runtime snapshot, followed by repeated sender retries and duplicate-snapshot handling, but no ACK send. The receiver had gated ACK on the HUD consuming `hp_bar_sync_pending`; the battle event queue was held while that HUD callback did not consume the pending flag. ACK now follows the synchronous runtime snapshot apply and no longer waits for the visual bar callback. The authoritative HP target stays queued for the existing HUD interpolation.

Docker built Windows x86_64 client/launcher/updater 0.0.196. Client ZIP SHA-256: `6ecf63ffd803283bf527cc4b975a803d56ef939e3917a3126ae2d26510089fe7`; symbols ZIP: `8c7c0045c8d0c2dee659e577293dcc6844031fe9c3e140c57a23b4d02679b928`. Artifacts are staged under `import-artifacts/windows/`, with the package at `client-0.0.196/package/`; direct .195 executables are preserved in `archive-before-0.0.196/`. Windows package checks and ZIP CRC checks passed. Android has not been built because the release signing key is unavailable in this environment; a debug-signed APK would not update the installed release APK. No paired gameplay retest or push yet.

## Goal

The multiplayer Raider is the existing Red Ghost encounter with one change: a remote player controls the Red Ghost's field movement instead of the local pursuit AI. Preserve the existing Red Ghost's other behavior and lifecycle.

## Gameplay contract

- Preserve the existing AI Raider cadence, lifetime, safe-area exclusions, encounter trigger, battle setup, and transition handling when AI spawning is allowed. Do not spawn AI Raider on a Raider-role client; on a Defender, despawn it when a player Raider match becomes active and keep it suppressed until that session ends.
- On the target player's game, create a separate player-controlled Red Ghost field actor using the existing actor setup, sprite, movement, and collision behavior. Its controller consumes movement input received from the Raider client. Do not run pathfinding or pursuit AI for this actor. On the Raider client, reuse the local player actor as the visible Red Ghost and keep the field camera focused on that actor.
- Keep the AI Raider as its own actor, state, alert, and lifecycle, separate from the player-controlled Raider. They must not be active together on the same client: AI is allowed offline or on an unpaired Defender, and is suppressed on the Raider client and throughout a matched player-Raider session on the Defender.
- The target player's game is authoritative for the field map, target position, encounter lifecycle, battle state, and transition state. The VPS relays session messages and does not simulate gameplay.
- The Raider client's local player actor becomes the Red Ghost visually and follows the Defender's authoritative Red Ghost map and position, keeping the camera on the controlled ghost. Movement input is sent to the target player's game. The Defender also sends its avatar's map, position, direction, and field actor ID to the Raider as `raid.target` frames so the Defender avatar can be rendered there.
- On the Raider client, render the local ghost from the Defender's authoritative `raid.pose` stream, using a short pose history, bounded extrapolation, and the same smoothing used by the Defender avatar proxy. Input changes facing immediately. The Raider animation follows recent authoritative position changes, so a held direction does not keep the sprite running in place when collision blocks movement. The Raider client's own avatar is tinted red and receives a blue `TARGET FOUND` banner; the Defender retains the red `RED GHOST APPROACH` alert. AI Raider spawning and rendering follow the eligibility rule above.
- The Raider-side Defender proxy follows FIELDSTG walk and idle animation states based on successive `raid.target` positions. When changing maps, discard Raider-side notice pointers from the old heap before creating or running objects in the new map heap. This prevents a stale `TARGET FOUND` notice from being run after a transition.
- When the target enters an unrelated battle or starts a map transition, hide the player-controlled Red Ghost on both clients and stop applying movement input. Keep that multiplayer transport alive while the target is away from the field.
- When the Defender returns to a normal field on a different map, the Raider client follows to that exact internal map and searches for a free nearby tile around the Defender for the player Raider. It then resumes from the authoritative Red Ghost pose near the Defender. This placement applies only to the player Raider; AI remains suppressed for the duration of the matched player-Raider session. `safe` states for Inns and Submarimon suspend the field actors without teleporting the Raider client into those areas; resume only after the Defender returns to a normal field.
- After the target returns to an interactive field, re-create or reveal the player-controlled Red Ghost near the target using the existing rejoin spawn behavior. This is a direct rejoin/teleport; do not pathfind across maps or battles.
- Human Raider contact uses the dedicated PvP battle path after Defender-authoritative same-map contact. Keep it separate from ordinary and AI Raider battles; the upcoming PvP entry point must not call the AI-contact path.
- Keep the session alive during PvP setup and battle. A setup disconnect aborts without a defeat. During an active battle, pause turn progression for 60 seconds and resume the same battle/session if the peer reconnects. On timeout, Raider disconnect returns Defender to the contact map; Defender disconnect restores Raider to its original map and despawns it.
- A matched player-Raider session suppresses the local AI Raider, so both actors cannot race to contact the target. Eligible offline AI encounters keep their existing AI battle handling.
- If the target enters an inn, the Velvet Room, or uses Submarimon, send `raid.state` with phase `safe` and suspend the player-controlled actor. Keep the transport open. Resume the actor and send field state after the target returns to a normal field map.
- Field actors are visible only when both clients report the same internal map ID. On a normal Defender map transition, the Raider client uses the relayed map and avatar pose to follow to that map before resuming actor display. A `safe` Inn/Submarimon phase never triggers that teleport.
- Field-only peer or local transport disconnects keep the existing cleanup and fresh-matchmaking behavior. Active PvP battles use the 60-second resume token and never re-enter the general queue during that grace period.
- The AI Raider and player-controlled Raider keep separate actor state, alert state, movement/controller paths, and cleanup. AI encounters retain their AI enemy roster; PvP battles use each player's own party snapshot. Preserve the existing AI Raider battle BGM (`RAIDER_BATTLE_MUSIC`, `0x60880000`) for PvP.

## Platform behavior

- Keep Windows and Android on their native runtime paths. Windows uses its Windows transport adapter and normal PC game loop. Android uses its Android app/JNI transport adapter and Android game loop. Share only the platform-neutral protocol and gameplay rules.
- Network work must not block either game's frame loop. Deliver transport events to the game thread before touching FIELDSTG actors.
- Do not expose rooms or room codes to players. Players choose to be available as a target (Defender) or search for a target (Raider); the server automatically pairs a searching Raider with an available Defender. A Raider may enter during ordinary field gameplay like the AI Raider.
- The chosen role is sent automatically during the WebSocket handshake. No account, token copying, room code entry, or Windows logon authentication is part of normal gameplay. When a Raider disconnects, that raid ends and the Defender remains available for the next Raider; the Raider must enter matchmaking again. When a Defender disconnects, its current Raider is disconnected too.
- For the prototype, clients may use plain `ws://`; use `wss://` when TLS is configured for tests outside a trusted network.

## Current prototype rules

- There are no rooms, room codes, or manual pairing steps. A Defender makes their game available; a Raider joins matchmaking. The server pairs the first waiting clients with opposite roles.
- The player-controlled Raider is separate from the local AI Raider and uses player input instead of pathfinding. The local AI Raider is absent for Raider-role clients and while a player Raider is matched with a Defender.
- The Defender's game is authoritative for the map, target position, collisions, safe areas, transitions, and encounter lifecycle. The Raider client uses its local player actor as the Red Ghost, follows authoritative pose updates, and sends directional input. The Defender also relays its avatar pose in `raid.target` frames. The server only matches clients and relays frames.
- The current field prototype still uses its AI encounter until the separate PvP battle entry path is connected. The target PvP contract is documented below; do not treat the AI encounter as a networked battle.
- The PvP battle path keeps its WebSocket and resumes the reserved opponent session during the active-battle grace period; the old field-only retry path remains unchanged.
- While a player Raider is matched, the AI Raider cannot initiate a competing encounter or interrupt that transport. Offline AI encounters retain their existing battle cleanup.
- Hide/suspend the player Raider during normal battles, map transitions, Inns, the Velvet Room, and Submarimon. Keep the transport open in safe areas and resume the actor after the Defender returns to a normal field.
- Field-only disconnects retry matchmaking. Active PvP battle disconnects pause for 60 seconds and resume by token; timeout uses the role-specific return map described below.
- In the current prototype build, use `ws://38.47.176.12:7443/ws/raid`. This is unencrypted and intended for the trusted test setup.

## Latest manual-test findings (2026-12-28)

### Report from build 0.0.70 (historical)

- Raider animation and local movement became smooth, but reconciliation could return the Raider toward spawn. The Defender still saw it near that old position.
- The Defender avatar proxy on the Raider client could lag, look like it was walking in place, and get pulled backward.

### Video and Windows log from build 0.0.72 (2026-12-28)

- The 39-second video shows the Defender avatar more aligned than before, but it can jump when the connection is laggy. Raider movement stays animated, while position correction is still too slow.
- The Windows crash report at 01:08:35 was created about five seconds after the video ends. It reports an execute access violation in the D3D12 path on map `0x23A`. The report does not show that the multiplayer correction caused the crash.
- In the crash report's final log samples, input RTT is 60–65 ms, input ACK lag is 4–5, Defender target sample age is 0–51 ms, and Windows is presenting about 60 frames/s. Those samples do not show a severe network or Windows rendering slowdown at that point. They do not measure Android's upload delay or rule out earlier lag spikes.
- The `0.0.72` Raider correction was capped at 240 pixels/s, which makes a large error take too long to close. The Defender proxy used the newest extrapolated target directly; after a stale period, a resumed target could move it in one large step. Network delay can create the stale gap, while direct placement in the client code causes the visible teleport.

### Build 0.0.73 changes

- Raider reconciliation now advances at up to 600 pixels/s on normal frames while retaining a 24-pixel per-update cap. The ACK-aligned correction still preserves local movement after the acknowledged input.
- The Raider client's Defender proxy now holds its last rendered position when target samples are over 300 ms old. When samples resume, it moves toward the new predicted position at up to 720 pixels/s with a 24-pixel per-update cap. Diagnostics now log the raw target, predicted render point, actual proxy point, sample age, and stale status.
- No relay protocol or server change is required. The Windows game and launcher plus Android ARM32 APK `0.0.73` built successfully. The APK keeps package `com.al4xdev.dw2003`, uses versionCode `73`, and has the same debug signing certificate as `0.0.72`, so it updates that test install in place.
- The Windows launcher resolves `dw2003.exe` beside `dw2003-launcher.exe` by default. Keep the two version-matched files together.

### Video and Windows log from build 0.0.73 (2026-12-28 01:20)

- User feedback says the Defender movement shown on the Raider client is substantially better than in earlier builds and only needs polish. Keep the bounded target-pose history, stale-sample hold, and easing from `0.0.73` intact.
- The Raider still animates while appearing to make little forward progress. The Windows Raider log reports input RTT usually 50–70 ms, intermittent spikes up to 173 ms, ACK lag 3–13, and sampled reconciliation errors up to 81 pixels. The Defender proxy samples are fresh in the final log section, and Windows presents about 60 frames/s. Network jitter can worsen the experience, but the continuous client-side position correction is the stronger code-level explanation for movement being canceled.
- The matching Android Defender log was not available, so these Windows samples do not show the authority-side Raider coordinates or collision decisions.
- A Windows D3D12 execute access violation was recorded about three seconds after the video ended. Its stack does not establish a link to multiplayer movement.

### Build 0.0.74 changes

- Input history now stores each input's direction. While current input or the acknowledged input is non-neutral, the Raider client leaves the local position and facing under local control. It resumes ACK-aligned correction after a neutral input is acknowledged by the Defender. Deferred correction diagnostics include both directions and the ACK gap.
- This change targets Raider movement only. The improved Defender proxy movement and interpolation from `0.0.73` are unchanged.
- Windows game and launcher plus Android ARM32 APK `0.0.74` built successfully. The APK keeps package `com.al4xdev.dw2003`, uses versionCode `74`, and has the same signing certificate as `0.0.73`, so it updates that installation without uninstalling.

### Video and Windows log from build 0.0.74 (2026-12-28 01:35)

- The 52-second video still shows the Raider animation running while it makes little net progress. The Defender avatar proxy on the Raider client remains visibly more stable, matching the report that this side is now in a good state and only needs polish.
- The Windows Raider log confirms `.74` is deferring reconciliation while input is active, but the deferred error still grows to `115,-29` pixels; another sample is `94,-20` after local input has gone neutral while the acknowledged input is still `8` (moving). In this run, RTT samples were 50–69 ms; ACK lag was usually 3–6, with a peak of 14. The client presents at about 60 FPS, and Defender proxy sample ages in the run are generally 0–50 ms. This makes sustained network or render slowdown an unlikely explanation for the Raider's little forward progress.
- These logs are from the Windows Raider only. They do not contain the Defender's authoritative Raider coordinates, input lease, or collision result, so they cannot tell whether the authoritative Raider is being blocked or the Raider client's prediction is diverging from the server simulation. The next useful evidence is the Android Defender log from this exact run, especially `Defender Raider authority pos=..., input=..., lease=..., ack=...`.
- A Windows crash report was created about three seconds after the video ends. It reports an execute access violation at address `0x0` on map `0x237` with no useful stack. Its timing is close, but the report does not establish a link to the movement symptom.

### Build 0.0.75 implementation

- The Raider client's local player actor no longer advances its own physical position while the multiplayer match is active. The Defender remains authoritative for movement and collision; the Raider client renders the received Raider pose instead of reconciling a second, different movement simulation.
- Raider poses now use an eight-sample receive-time history, RTT-based lead capped at 120 ms, movement extrapolation capped at 180 ms, a 300 ms stale hold, and the same 720-pixel/s smoothing rate with a 24-pixel update cap as the Defender avatar proxy. Initial spawn and rejoin snap to the fresh authoritative pose; normal updates ease toward it.
- Local input changes Raider facing immediately. The local actor animates only when recent authoritative pose samples show position changes; this avoids playing a run cycle while the authoritative Raider is blocked. `raid.pose` carries `moving` and `step`; the local player's original movement speed is restored when multiplayer control ends.
- The old ACK-gated position correction and per-input predicted-position history were removed. ACKs remain for RTT measurement and diagnostics. The relay forwards the added pose fields unchanged, so no server deployment is required.
- Windows game and launcher plus Android ARM32 APK `0.0.75` built successfully. The APK uses package `com.al4xdev.dw2003`, versionCode `75`, and the same signing certificate as `0.0.74`; it updates the existing installation without uninstalling. The local artifacts are listed in `workspace.md`.
- The `.75` manual result is recorded below. Build `.76` adds an effective `moving` diagnostic based on recent authoritative position changes.

### Video and Windows log from build 0.0.75 (2026-12-28 13:29)

- The 47-second video reports that the Raider no longer gets pulled backward, but it still sometimes animates without making progress.
- The Windows log from the same run reports an input RTT around 66 ms, pose ages of 0–50 ms, and ACK lag mostly 3–13. The rendered and local positions track the received authority coordinates closely. Several samples hold at `788,363` while the authority actor remains in `step=3`; the log records actor state, not confirmed displacement or Android's received input direction.
- This points away from Raider-client smoothing or position rollback as the cause of the remaining visual symptom. A `step=3` state can persist while collision prevents the authoritative position from changing. The matching Android Defender log is not available, so the exact blocked input/collision cause is not proven.

### Build 0.0.76 implementation

- Raider animation now follows recent changes in authoritative pose coordinates. A held direction keeps its facing responsive, but the sprite returns to idle when the authority position has not changed for 180 ms. This removes the visible run-in-place during a confirmed block; it does not pathfind around obstacles.
- Windows game and launcher plus Android ARM32 APK `0.0.76` built successfully. The APK uses package `com.al4xdev.dw2003`, versionCode `76`, and the same signing certificate as `.75`, so it updates the existing installation without uninstalling. The local files are listed in `workspace.md`.
- Manual validation of `.76` is pending. The Defender proxy path and authoritative Raider position behavior remain unchanged.

### Current analysis

- Build `.75` fixed the visible pullback: the Raider client's rendered and local positions follow fresh authority samples, and the supplied run shows no meaningful correction drift. Position still cannot advance when the Defender-authoritative Raider is blocked by collision or receives a direction that does not clear the obstacle.
- Build `.76` addresses the remaining run-in-place appearance by basing animation on observed authority displacement, not only input or actor step. It does not change collision or automatic pursuit; the Raider player still steers around blocked terrain.
- The Defender avatar proxy interpolation remains unchanged. No server code or deployment change is needed.

### Previous field-movement check

The .101 field check used Android as Defender and Windows as Raider. The current manual transport check is different: use two Windows clients from this PC, both connected directly to the VPS, as described in the 2026-12-29 hybrid movement section below.

## Update and restart the Windows VPS server

After `battle-multiplayer` is pushed, bootstrap the VPS checkout once so the update script is available. Run PowerShell as Administrator and keep the source checkout clean; the script refuses to overwrite local changes.

```powershell
$ErrorActionPreference = 'Stop'
$repo = 'C:\DW3Multiplayer\source'
$dirty = git -C $repo status --porcelain
if ($dirty) {
    git -C $repo status --short
    throw 'Inspect local VPS changes before updating.'
}
$fetchSpec = 'refs/heads/battle-multiplayer:refs/remotes/origin/battle-multiplayer'
git -C $repo fetch origin $fetchSpec
if ($LASTEXITCODE -ne 0) { throw 'Fetch failed.' }
$localBranch = git -C $repo branch --list battle-multiplayer
if ($localBranch) {
    git -C $repo switch battle-multiplayer
} else {
    git -C $repo switch --track -c battle-multiplayer origin/battle-multiplayer
}
if ($LASTEXITCODE -ne 0) { throw 'Switch to battle-multiplayer failed.' }
git -C $repo pull --ff-only origin battle-multiplayer
if ($LASTEXITCODE -ne 0) { throw 'Pull failed.' }
```

Run the script. It fetches/pulls the branch, publishes the self-contained server, opens Windows Firewall TCP `7443` and UDP `7444`, backs up the live executable, stops only `dw3-multiplayer-server.exe`, installs the new executable, starts it again in the background, and checks `/healthz`. If publishing fails, the running server stays up. If the new process fails its health check, the script restores and restarts the previous executable. The Windows/Android game clients are not terminated, but their multiplayer connections will drop during the server restart.

```powershell
$script = Join-Path $repo 'multiplayer\server\scripts\update-vps.ps1'
powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -InstallRoot 'C:\DW3Multiplayer'
```

The script saves timestamped executable backups under `C:\DW3Multiplayer\backups` and captures server stdout/stderr under `C:\DW3Multiplayer`. The current implementation targets TCP `7443` and UDP `7444`. Also allow inbound TCP `7443` and UDP `7444` in the VPS provider firewall; the script can only configure Windows Firewall.

Check the server after it restarts:

```powershell
Invoke-RestMethod 'http://127.0.0.1:7443/healthz'
netstat -ano -p udp | findstr ":7444 "
$log = Get-ChildItem 'C:\DW3Multiplayer\server-*.stdout.log' |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1
Get-Content $log.FullName -Tail 50
```

The health response should report `udpPort: 7444`; server stdout should say the movement UDP relay is listening on `0.0.0.0:7444`. `Test-NetConnection` checks TCP only. Afterward, launch the two Windows clients on this PC against `ws://38.47.176.12:7443/ws/raid`; both logs should report `movement UDP relay ready`.

.NET 10 supports Windows Server 2012 R2 x64. This OS also needs Microsoft Visual C++ 2015–2019 Redistributable x64; install it if it is missing or the server reports a runtime DLL error. See [Microsoft's .NET Windows support requirements](https://learn.microsoft.com/en-us/dotnet/core/install/windows#supported-versions).

## First protocol responsibilities

- Defender becomes available and Raider enters matchmaking. The server automatically pairs them; each client sends its selected role in the WebSocket auth frame.
- Raider sends directional field input while the target is in an interactive field.
- Defender sends authoritative map, player position/direction, and lifecycle state so the Raider client can render the proxy and follow battle/transition/rejoin changes.
- Include monotonically increasing frame or sequence numbers. Ignore stale input and stale state updates. Bound message size and validate every field before using it in game state.

## Verification scenarios

1. Windows Defender with Android Raider, then Android Defender with Windows Raider.
2. Raider movement, walls/collision, direction changes, and Red Ghost visibility on both clients.
3. Target enters and leaves a normal battle; the Red Ghost hides and rejoins near the target.
4. Target changes maps, enters/exits an inn or safe area, and uses a vehicle/warp; the existing Red Ghost exclusions and transition behavior remain intact.
5. Disconnect either peer; the target game drops the remote-controlled actor safely without retaining a stale field-heap pointer.
6. Confirm no AI Raider spawns on the Raider-role client, an existing AI Raider despawns when the Defender matches with a player Raider, and offline/unpaired Defender AI spawning resumes with the usual cooldown after the player session ends.

## Latest client-log findings (2026-12-27)

- In the 18:34 paired logs, Android Defender and Windows Raider both matched on map `0x237`; Android created its Red Ghost actor.
- Windows repeatedly logged `player raider: no free field sprite VRAM place on map 0x237`. Raider input was sent only after the local proxy spawned, so this allocation failure also prevented movement input from reaching Defender.
- Raider input now goes out before local proxy creation. Multiplayer actors scan all 20 field sprite places; the original AI Raider keeps its previous four-place scan and spawn/render path. The Raider client also receives `raid.target` frames with Defender avatar map, position, direction, and character actor ID, then creates and updates a local avatar actor on matching maps.
- Player-controlled Raider spawn checks nearby field actors and uses a collision-aware fallback search so it does not spawn on the Defender, AI Raider, or another actor.
- Ordinary random encounters are disabled only while the Raider has an active, matched session with a Defender. They keep running while a Raider is waiting in matchmaking or disconnected; Defender and offline gameplay keep the normal encounter path.
- The Raider client keeps its own player actor as the Red Ghost visual and camera target; the Defender avatar is a separate remote actor driven by `raid.target`. The local player sprite and control are restored when the Raider session ends or its field heap is replaced.
- On normal map transitions, the Raider client follows `raid.state` plus the matching-map `raid.target` pose with `fieldstg_goto_map`, then the player Raider searches for an unoccupied, collision-free nearby tile before resuming from the authoritative Red Ghost pose. AI Raider spawn placement remains independent. `safe` phases clear pending teleports and hide the field actors for Inns/Submarimon.
- The relay already forwards all authenticated `raid.*` frames unchanged, so `raid.target` needs no server code or deployment update.
- Build `0.0.65` was the current Windows and Android test build when this 2026-12-27 analysis was written. Later builds `0.0.70` and `0.0.71` added movement and pose changes; their latest paired-test status is recorded above.

## Latest Raider movement analysis (2026-12-27, logs 21:46)

Logs reviewed:

- Windows Raider: `dw3-logs-20261227-214623.zip`
- Android Defender: `dw3-logs-20261227-214617.zip`

Both identify launcher build `0.0.65`. Windows is configured as Raider with fast-forward `2x`; Android is configured as Defender with fast-forward `8x` (Samsung SM-A022F, Android 11, `armeabi-v7a`). Android's game log shows both clients matched and followed map transitions `0x237` → `0x234` → `0x23A`. On `0x23A`, Android logs show Defender ghost-record coordinates changing across samples, which confirms the Defender was moving locally. Android also logs a peer disconnect and a later matchmaking reconnect on that map.

The logs are consistent with both reported symptoms, but they do not contain enough pose timing to prove the precise cause:

- **Raider snapping back:** Raider movement prediction is active while input is held, then the client reconciles to the most recent authoritative Raider pose after input becomes idle for 7/8 ticks. The pose has no visible input acknowledgement or age in the log. A delayed pose can therefore be treated as current; if either coordinate differs by more than 48, the code assigns that authority position directly instead of easing toward it. This is a plausible path for the Raider to jump back toward an earlier location.
- **Defender appears stopped/late on Raider:** the Raider renders the Defender from the newest `raid.target` pose and projects it two field ticks from the previous pose. There is no timestamped interpolation buffer. With variable delivery timing or different client speeds, the newest packet may already be old, and the fixed projection can run out before the next pose arrives. The current logs only report the first Defender pose, so they cannot measure later update cadence or age.
- **Disconnect/reconnect:** Android records a peer disconnect followed by matchmaking retry while the pair is on map `0x23A`. The line-level logs lack timestamps that let us prove this is the exact Windows crash pair, though both logs are from the same test and map progression.
- **Windows crash:** the Windows crash report is an execute access violation (`-1073741819`), stage 2, file `0x367`, map `0x23A`, with `d3d12core.dll+0x60487` in the stack. This establishes a process crash in a path involving D3D12, but does not identify the exact bad caller. It is a separate crash symptom; the report does not establish that it caused ordinary pose delay or Raider rollback.

Fast-forward differs substantially (`2x` vs `8x`). This is a synchronization risk because multiplayer movement/projection uses field ticks, but the logs do not prove fast-forward was active during the reported movement. The bounded transport queues can also reject a frame when full, but there is no evidence in these logs that either queue filled.

### Initial proposal from 2026-12-27 (historical)

1. Add monotonic sequence/acknowledgement numbers to Raider input and authoritative Raider poses. Reconcile against the acknowledged input sequence, then replay only unacknowledged local inputs. Reject stale or out-of-order poses. This prevents an old authoritative snapshot from overwriting newer predicted movement.
2. Give Defender poses a monotonic sequence and receive-time. Keep a short bounded history and render the Defender at a small interpolation delay between samples, with limited extrapolation only when samples briefly stop. Reset the buffer on map/session changes and never apply poses from a different map.
3. Run multiplayer movement and pose timing from a real-time clock independent of local fast-forward. Keep game simulation speed changes from changing network update cadence or the number of remote prediction ticks.
4. Add diagnostic counters/timing for pose age, sequence gaps, input acknowledgements, reconciliation distance, and queue drops. This would distinguish network delay, stale state, and rendering stalls in the next paired logs.

This was an analysis-only proposal at the time. Later code added input sequence acknowledgements, a bounded target-pose history, and periodic movement diagnostics. Replaying unacknowledged input and running network cadence independently of fast-forward are still open follow-ups.


## 2026-12-28 local Raider prediction follow-up

The 13:51 video and Windows Raider log show fresh authoritative poses while the local Raider pauses. The current `.76` path sets the local avatar speed to zero and follows `raid.pose`, so input is necessarily delayed by the network round trip. The Defender avatar preview is a remote presentation proxy and does not test local movement responsiveness. Keep actor ID 2 for Red Ghost art, but restore native local FIELDSTG input and collision on the Raider client. Associate local predicted positions with input sequence numbers; use acknowledged Defender poses for gradual correction after neutral input so corrections do not cancel a held direction. Keep the Defender actor authoritative for collisions and encounters.


## 2026-12-28 Raider rollback during Defender event

The `.77` Windows Raider log and Android Defender log from the 14:12 test identify the snap-back path. Android's Defender actor stayed at `677,238` while `raid.input` acknowledgements advanced and input leases remained active during the Rush floating-results event. The Raider client kept moving its local prediction; Windows logged local positions as far as `1058,507`, then logged a spawn synchronization back to the Defender's `677,238` pose. The local Raider controller did not honor the relayed non-FIELD phase, so it predicted during a server-side pause. Gate local Raider movement on `multiplayer_remote_phase == FIELD` and log authority phase changes.


## 2026-12-28 same-map Raider rollback follow-up

The 14:25 video and paired logs narrow the pullback to a same-map phase resume. The Windows Raider log records Defender phase `FIELD -> BATTLE -> FIELD`, then immediately logs `Raider spawn synchronized to Defender actor at 560,253`; that synchronization directly assigns the remote position to the local player actor. Android's supplied Defender log is build `.77`, while the Windows phase diagnostics are from `.78`, so this test pair is mixed-version. Raider RTT is about 49–66 ms and pose ages are fresh around the phase transition; ordinary network delay does not explain the explicit snap.

The Raider already uses native local FIELDSTG movement, as the local Defender does. The extra behavior is authority reconciliation: a same-map resume had been treated as a fresh spawn. Keep the local avatar position and discard pre-pause prediction samples when leaving FIELD. Resume without a hard snap on the same map; reserve spawn synchronization for initial match setup and actual map rejoin. This keeps immediate local movement and avoids pulling the actor to the position last shown by the Defender during an event pause.

Build `.79` implements this same-map resume behavior. Manual verification should use matching `.79` Windows Raider and Android Defender builds, then check that the Raider does not jump on returning from a Rush result/event and still snaps correctly after an actual map transition.


## 2026-12-28 Raider correction on input release

The 14:37 video and Windows `.79` log show the remaining rollback after the same-map phase fix. While input is held, correction is deferred until both the current input and acknowledged input are neutral. The log records deferred deltas around `-44,-49` pixels with RTT around 50–86 ms. On release, the `.79` client can apply correction at 600 pixels/second, so accumulated prediction error appears as a pull toward the Defender's position. No new Android Defender ZIP was attached for this run.

`.80` removes the neutral-only gate. It eases error at 30 pixels/second while either side still reports movement, and 120 pixels/second after neutral input, preserving local facing while moving. This lets correction start before release and limits the remaining slide afterward.


## 2026-12-28 Raider return after Defender disconnect

When a match starts, the Raider client saves its local map, position, and direction before following the Defender. If the Defender disconnects, the Raider restores that saved field location, then re-enters ordinary matchmaking. The restore waits for active field transitions/events to finish and does not affect Defender-side disconnect behavior.


## 2026-12-28 disconnect and safe-area review

Build `.81` handles both disconnect directions. A Raider client records its pre-match map/position/direction and restores them after a Defender disconnect or local transport loss. When the Raider disconnects, the Defender receives `match.peer_disconnected`, removes the player Raider actor and notice on the current map, and drops stale heap pointers if a map transition already replaced that heap.

The Defender sends `SAFE` and removes its player Raider actor for any Inn field map (`port_inn_save_screen`), the Velvet Room, and the Submarimon riding form (`key1 == 0x147`). The Raider hides its multiplayer field presentation and does not teleport into those safe areas; the transport remains active and normal-field state resumes the session. These paths have been checked in source; the current `.81` paired runtime behavior still needs manual verification.


## 2026-12-28 shared Raider collision prediction

The paired 14:49 video and `.81` logs show that the Android Defender acknowledged Raider inputs at a normal cadence, while the authoritative actor remained at `388,227` across two samples (`ack=115` and `236`, direction `6`, lease active). Windows local prediction moved to `748,286` against the same authority pose, with an ACK-aligned correction error of `-359,-71` pixels. After input release, a further error of `-202,0` appeared while RTT was about 50–68 ms. This makes movement simulation divergence the primary cause; the gradual `.80` correction only reduced the visible pullback.

The Defender-authoritative Raider already used `fieldstg_multiplayer_raider_move`, which sweeps collision probes in one-pixel increments. The local Raider avatar had continued through the ordinary FIELDSTG collision branch. `.82` routes both active multiplayer Raider actors through the same sweep, preserving local prediction responsiveness while matching the authority collision path. Offline player movement and the AI Raider remain on their existing paths. Build artifacts and APK update-signature verification are recorded in `workspace.md`; manual gameplay validation is pending.


## 2026-12-28 fast-forward during multiplayer

The 15:04:51 video and paired `.82` logs show remaining heavy movement and occasional rough correction. Windows input RTT is about 50–59 ms, ACK lag is usually 3–5 inputs, and authoritative pose ages are mostly 0–34 ms, so this sample does not point to sustained network delay. The Android log includes `pace 480` requests from cutscene/loading logic while Windows remains at the normal pace. Fast-forward during pairing can make the two clients advance different numbers of FIELDSTG ticks and invalidate input leases/prediction.

The runtime locks fast-forward and fast loading when transport matchmaking starts. The lock covers the normal hotkey, Android touch fast-forward, game requests such as cutscene/loading waits, and the CD read-speed multiplier while preserving configured values. Build `.84` kept this lock for the entire transport session, which made later Windows map loads slow. Build `.85` removes both locks as soon as `DW3_MP_CONTROL_MATCH_READY` arrives; `multiplayer_stop()` also unlocks during disconnect cleanup. Thus pairing runs at normal speed and configured speeds resume once the pair is formed.

The 15:21:37 video still shows some Raider pullback, though it is reduced. Android Defender logs show ACK progress while the authoritative Raider remains around `318,398` despite changing inputs and leases. Windows logs show local/render poses separating from authority by up to about 96 px, with RTT around 51–56 ms and ACK-lag spikes. This suggests authority movement can stop while the Raider client continues local collision prediction; ACK backlog makes the resulting correction more visible. The supplied logs do not establish the exact collision or map condition. Keep this movement issue separate from the fixed post-pair loading lock and verify both manually. Build `.85` produced the Windows game/launcher and Android ARM32 APK; versionCode and update-signature details are recorded in `workspace.md`. Manual gameplay verification remains pending.


## 2026-12-28 AI Raider suppression

The AI Raider must not spawn on a client configured as the Raider role. On a Defender, an existing AI Raider is despawned as soon as a player Raider match becomes active; it stays suppressed during safe-area pauses and map transitions while that player session remains connected. When the session ends, eligible Defender/offline AI spawning resumes with its existing cooldown state. The AI and player-controlled Raider never coexist on one client under this rule.

Build `.86` implements this rule in `definitive_raider.c` and produced Windows game/launcher plus Android ARM32 artifacts. The APK versionCode is `86` and its update signature matches `.85`; manual multiplayer verification is pending.


## 2026-12-28 `.86` matchmaking load and pullback follow-up

The Windows `.86` log starts the speed lock at frame `785` and does not receive `MATCH_READY` until frame `6597` (about 97 seconds at the 60 Hz game rate). A map load occurs during that interval with fast-loading held at normal 1x. Android `.86` locks at frame `827`, receives `MATCH_READY` at `835`, and restores its configured 8x before subsequent map changes. The Windows delay was an expected side effect of the `.86` lock covering its unmatched queue, not a platform-specific loading regression. `.87` leaves configured speeds active until `MATCH_READY`.

The Raider still diverges from authority during movement: Windows shows up to about 140 px of X-position difference, with typical RTT around 55–67 ms, ACK-lag spikes to 19–22, and brief RTT spikes to 163–172 ms. Android authority keeps moving in this run. Both logs show automatic cutscene fast-forward resuming after `MATCH_READY` at different times, so the clients can temporarily advance FIELDSTG at different rates. That is a plausible contributor to the remaining correction, alongside local prediction/collision divergence. Build `.87` now keeps automatic fast-forward out of active matched simulation and allows configured fast-loading during the unpaired queue. The ACK reconciliation path remains unmodified until this equal-speed run is tested.

## 2026-12-28 `.87` speed lock and Raider correction

The `.87` lock begins only on `MATCH_READY`, not when transport matchmaking starts. Therefore a client waiting without a partner keeps its configured CD fast-loading speed. Once paired, both clients run fast-forward and fast-loading at normal rates for the active chase/session. The lock is released by peer disconnect, contact battle/session stop, or local transport cleanup.

In the `.86` log, the initial `Raider spawn synchronized` occurs once when the Raider follows the Defender onto map `0x23E`; later movement logs do not show repeated spawn snaps. They instead show ACK reconciliation errors up to `-134,23` with RTT near 62 ms while the local prediction diverges from the moving authority. `.87` removes asynchronous fast-forward during matched play, which should reduce one source of divergence, but does not change the reconciliation algorithm. Manual testing must confirm whether the perceived pullback remains before applying another correction change.

## 2026-12-28 `.87` movement mismatch diagnosis and `.88` fix

The 15:47:55 video and paired `.87` logs show the remaining pullback while RTT is mostly 50–80 ms and ACK gaps are usually 3–5. The late run also has one RTT spike to 155 ms and then the Defender pose stream goes stale during map-follow transitions. The steady-state errors are already large before that network stall, so it does not explain the whole symptom. The first same-map spawn synchronization is a one-time event, not a repeated snap.

The code reveals a concrete movement mismatch: the Raider client predicts with the local player actor, whose FIELDSTG movement can run Wind Dash at five substeps per game frame when dash is unlocked and held. The Defender's separate type-1 Raider actor previously ran one substep, and `raid.input` only carried direction. That creates a direct way for the local Raider to get ahead while Wind Dash is held and then be pulled back by neutral-input reconciliation after release. The `.87` logs did not record dash state, so they cannot prove whether Wind Dash was active in this particular clip. `.88` sends the effective Wind Dash flag with each directional input and applies those same five substeps to the authoritative player Raider. Legacy packets without the optional flag remain ordinary movement. This removes that simulation mismatch instead of making correction slower.

The `.88` reconciliation logs record local and acknowledged Wind Dash state; Android authority logs record whether Wind Dash is active. Manual validation should compare a straight run, a dash run, and a dash release around an obstacle. The flag should agree on both sides, and ACK correction errors should shrink without the local Raider being dragged backward. Fast-forward/loading policy and the Defender proxy are unchanged.

Build `.88` completed for Windows game/launcher and Android ARM32. APK versionCode `88`; the signing certificate matches `.87`, so it updates in place. The user confirmed Wind Dash was off during the supplied `.87` run, so `.88`'s Dash synchronization is superseded before manual testing.

## 2026-12-28 `.89` matched Raider movement reconciliation

Wind Dash was off in the reported `.87` test, so it was not the cause of that clip. `.89` disables Wind Dash for the matched Raider actor on both the Raider and Defender clients; normal offline movement resumes after the session.

The remaining code path is ACK reconciliation. The old method translated the local position delta since an ACK onto the Defender pose without rechecking that path against map collision from the authoritative position. `.89` stores each local input frame's movement delta. When a fresh pose arrives, it starts at the Defender position for that ACK and replays every later unacknowledged delta through FIELDSTG's swept collision routine. It also applies the gradual residual correction through the same collision sweep. If the ACK history is incomplete, it skips that correction until the history is replayable instead of applying an unanchored position change. New logs report the pending input count and whether replay was used. This is the next accuracy step; manual paired testing is still required.

Build `.89` completed for Windows game/launcher and Android ARM32. The APK is versionCode `89`, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` (same as `.88`, in-place update), and APK SHA-256 `8f83852df5e3831d57bb7b6a915555a10631484d9455642dfb9752a480d2b61a`. Manual paired chase validation remains pending.

- The `.89` Android Defender log ACK advanced to `5377` and its Raider authority kept moving. The Windows crash report from the same run shows the Defender proxy render within 0–5 px of its received target, while local Raider position diverged by up to about 148×235 px. Every sampled ACK correction was skipped as `input history unavailable`. `.90` replays only through the latest input already simulated by the local actor, excluding the newest sent input that may not have reached the actor update yet; diagnostics now report sent/predicted sequence and the first missing history sequence. The matching Windows crash report also records an execute access violation at PC 0; its saved text has no resolved caller, so the crash needs separate follow-up.

Build `.90` completed for Windows game/launcher and Android ARM32. The APK is versionCode `90`, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` (same as `.89`, in-place update), and APK SHA-256 `e9d480c51119fe4db7e8c259c1dbb1c915421490d950039b7336890569c93903`. Manual paired chase validation remains pending.

## 2026-12-28 `.91` Raider proxy collision diagnosis

The `.90` pair still diverged with input replay active. In the Windows sample, the Defender proxy was at `(544,676)` and local Raider at `(543,690)`, while Raider authority was `(611,564)`. The local view was within 1×14 px, but authority was 67×112 px away. Defender-side contact requires both axis gaps to be at most 20 px after the chase delay, so the authoritative Android client correctly did not start battle. ACK correction errors remained large (for example `68,-105` and `43,-132`) despite `replay=1`; ordinary RTT was about 50–70 ms.

Root cause: the Raider client creates its interpolated Defender preview as a `key2=1` NPC actor, and FIELDSTG includes `key2=1` actors in its collision-box cache. The Android Defender is the real `key2=0` player actor and is absent from that cache. Raider prediction on Windows can therefore collide with the preview while Android authority does not collide with its local Defender. `.91` excludes only the remote Defender preview during matched Raider movement/replay collision probes; map collision and other NPC collision remain enabled. Build and paired manual verification are pending.

The Android log records speed lock before the pair and later touch-pad fast-forward toggle events, but no actual `fast-forward: on` after the lock; Windows likewise logs fast-forward off at lock. The configured speed lock appears to have prevented those UI requests from changing simulation pace in this run.

Build `.91` completed for Windows game/launcher and Android ARM32. The APK is versionCode `91`, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` (same as `.90`, in-place update), and APK SHA-256 `5ef1812957c2f4a1c51daa407e88de373291f51cb1316fbce81522d32d58e541`. Manual paired collision and contact validation remains pending.

## 2026-12-28 `.91` manual result and `.92` reconciliation

The 16:42:51 video and 16:44:41 Android log show `.91` still dragging during active movement. Windows ACK replay errors reached about 220×145 px while RTT stayed around 49–68 ms and ACK lag was usually 3–6, so relay delay does not explain the main movement error. At rest, Windows local Raider and authority both reached `(506,675)`. The latest Defender proxy pose was `(540,624)`, 34×51 px away; battle requires both axes within 20 px. The final 2–4 seconds had stale pose ages, ACK lag 133–253, and peer disconnect, which can explain a final freeze. The Android authority log continues to ACK through 4786 and ends at `(506,675)`.

This confirms the Raider's live local prediction is what diverges while moving; after correction it settles to the Defender-side Raider authority. The Defender proxy is a separate received stream and becomes stale only during the late disconnect. The `.91` change that excluded the proxy from Raider collision probes was not sufficient. `.92` replaces replay of cached local position deltas with direction-based movement re-simulation from each ACK pose, using FIELDSTG's map movement step and swept collision. Paired gameplay validation remains pending.

Build `.92` completed for Windows game/launcher and Android ARM32. APK versionCode `92`, signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` (same as `.91`, in-place update), APK SHA-256 `b5e6e3a1736494ef1d2e19ffc35d8c184aba0496f99fcf438841c26801d681b1`. Manual paired input-replay validation remains pending.


## 2026-12-28 `.92` manual result and Raider return fix

The 16:59:54 video shows progress, but Raider movement still pulls during correction. In the Windows `.92` run, 79 sampled ACK corrections reached 164 px horizontally and 111 px vertically; RTT was 50–120 ms (mostly 50–80 ms) and ACK lag 3–16. The error is too large to attribute to the relay alone. Switching the relay to UDP would not make the two FIELDSTG movement simulations agree.

The disconnect sequence was a local Raider invasion timeout, not evidence that the Defender disconnected first: Windows logged `invasion lifetime expired; disconnecting` at frame 24075. The Raider had saved its original location on map `0x234`, then followed the Defender through `0x230`, `0x23F`, and `0x23E`. The timeout path ended matchmaking without marking the saved origin for restoration, so the Raider stayed on the followed map. The return request is now shared by peer-disconnect and local lifetime-expiry paths; matchmaking remains blocked until the origin map and position are restored. The separate Windows crash report is an execute access violation at PC 0 and does not identify a cause.

Movement prediction remains open for a separate design change. The next step should keep authoritative pose and local visual prediction distinct so corrections cannot move the controlled actor backward; changing transport alone is not the fix.

Build .93 completed for Windows game/launcher and Android ARM32. APK versionCode 93, signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d (same as .92, in-place update), APK SHA-256 aaa1f84f50e3687d49afc37371d6b7360cbf5a82796e86bd5faef8bf6fa1332d. Test Defender disconnect and local Raider lifetime expiry across a Defender map transition; both must restore the saved origin before matchmaking resumes. Movement correction behavior is not changed in .93.


## 2026-12-28 .94 split authority and Raider visual prediction

The Raider client now keeps its FIELDSTG actor at the latest Defender-authoritative pose. ACKed local directions are replayed only to calculate a separate render/camera position, capped to 8 pixels per axis from the estimated authority pose and eased at 360 pixels/second. This offset affects drawing and camera follow only; local collision, field interactions, and the Defender-side contact/battle check continue to use the authoritative actor. Initial spawn and map rejoin still synchronize at the received pose. If replay history is unavailable, the visual predictor holds its last position rather than moving the FIELDSTG actor.

The new diagnostic records both authority and visual coordinates, their offset, input/ACK direction, pose age, ACK lag, and RTT. Manual paired movement and contact validation remains required. Test continuous movement, releasing input, turns near walls/trees, and contact; confirm the visible offset stays bounded and battle starts from the Defender-authoritative contact.

Build .94 completed for Windows game/launcher and Android ARM32. APK versionCode 94, signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d (same as .93, in-place update), APK SHA-256 ef7daac36da9935dd338c9b8c3e46d865ac1928b61fe3d348cc08e968747e09e. Windows .93 artifacts are archived under windows/archive-0.0.93/; the .93 APK is retained. Paired movement/contact testing remains pending.


## 2026-12-28 .95 authority-bounded Raider visual prediction

The Raider client's FIELDSTG actor and contact checks continue to use the latest Defender-authoritative Raider pose. Review of `.94` found its 8-pixel visual cap was centered on an RTT-extrapolated pose, so the drawn Raider could exceed that offset from the actual gameplay actor. `.95` anchors and clamps the visual position to the latest raw authority pose, including after easing and at draw/camera access. The rendered Raider therefore stays within 8 pixels per axis of the position used by FIELDSTG collision and interactions. The Defender's local actor and its battle contact check are unchanged. The Defender avatar preview on the Raider client remains a separate network-smoothed stream and can still lag; screen contact may differ briefly from the Defender-side authoritative contact. Paired movement and contact validation is still required.

Build .95 completed for Windows game/launcher and Android ARM32. APK versionCode 95, signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d (same as .94, in-place update), APK SHA-256 2fc07689cd16488fdb3de7d1c07366afe1a2acb59500334e10a3326ce8e54705. Windows .94 artifacts are archived under windows/archive-0.0.94/; the .94 APK is retained. Paired movement/contact testing remains pending.


## 2026-12-28 `.95` manual movement result and next tuning

The `17-24-13` video and Android log `dw3-logs-20261228-172654.zip` show the Defender position is now well synchronized and the Raider reaches authoritative contact. In the final Android session, fast-forward is off after matchmaking locks at frame 923, Raider input ACK advances through 6896, and contact starts battle at frame 8677. Earlier disconnects in that combined log belong to prior pairing attempts; the final session stays connected through contact.

Windows `logs/game.log` from the matching chase reports Defender proxy samples aged 0–49 ms with rendered positions about 0–4 px from their target. Raider pose age is 0–66 ms, RTT is usually 53–61 ms (one 122 ms sample), and ACK lag ranges from 4 to 23. The separate Raider render offset repeatedly reaches the `.95` limit of ±8 px per axis. This points to the small visual prediction envelope as the remaining source of the restrained local feel while Defender synchronization and contact are working.

Next tune only the Raider render/camera prediction. Keep the FIELDSTG actor, map collision, Defender-side contact threshold, and battle authority unchanged. Use the collision-safe replay of unacknowledged inputs to set an adaptive visual lead, then blend the render correction through turns and input release. A conservative trial should increase the total visual lead modestly (about 12–16 px) when the Defender is far away and taper it toward zero near fresh Defender contact. This should give the Raider more immediate visual response without moving the position used by gameplay. Do not change movement speed or matchmaking fast-forward policy for this symptom. Paired manual testing should compare the visual offset, ACK lag, RTT, wall turns, input release, and contact timing.

The `crash-20261228-102636.txt` report found in AppData was stale data left from an earlier run and is not evidence of a crash in this video/log session. Exclude it from the `.95` movement diagnosis.


## 2026-12-28 .96 adaptive Raider render lead

The Raider client now lets collision-safe input replay move the rendered Raider up to 16 pixels total ahead of the latest raw Defender-authoritative pose while the Defender is far away. The lead tapers linearly from 16 to 0 pixels as the fresh Defender preview closes from 72 to 24 pixels on the larger axis. If that preview is stale or on another map, the conservative 8-pixel base cap applies. Lead is limited by the combined X/Y offset, so diagonal prediction cannot exceed the configured total. The visual predictor eases toward authority when replay history is unavailable or the lead cap shrinks. The FIELDSTG actor, collision, map transitions, Defender-side contact, and battle authority remain unchanged.

Windows logs now include lead_cap, defender_gap, and replay alongside visual offset, ACK lag, pose age, and RTT. Paired manual testing is required for steady movement, turns, releasing input, approaching contact, and stale Defender samples. Check that input feels lighter while far away, eases back near contact, and battle still starts from the Defender-authoritative positions.

Build .96 completed for Windows game/launcher and Android ARM32. APK versionCode 96, signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d (same as .95, in-place update), APK SHA-256 923f2da67c7303d5eb4381e2ecbdbd2523236d4efa8a5130e5b9de8606997e62. Windows .95 artifacts are archived under windows/archive-0.0.95/; the .95 APK is retained. Paired movement/contact validation is pending.


## 2026-12-28 .97 immediate Raider visual input

The .96 paired run keeps the Defender authoritative Raider moving and reaches contact. Its matching Windows log reports median RTT about 64 ms and median ACK lag 5, with one ACK backlog of 71 and repeated rendered offsets of zero while local input is active. The Raider client now predicts the newest sent input that has not yet been simulated by FIELDSTG, using the same swept collision movement as authority. If ACK replay is unavailable, the render-only position continues to apply the current held direction from its previous visual position, within the existing adaptive 16-pixel envelope. Releasing input or approaching a fresh Defender sample still eases the image toward authority. The actor position, collision, map state, and Defender-side battle/contact logic do not change.

The diagnostic now includes input_tail to show when this local visual movement supplied a step. Manually compare steady movement and turns in open space, near trees, during input release, and near contact. The Android Defender log confirms movement and contact; the Windows Raider game log is needed to evaluate input_tail, replay, ACK lag, and visual offset during the same manual run.

Build .97 completed for Windows game/launcher and Android ARM32. APK versionCode 97, signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d (same as .96, in-place update), APK SHA-256 b60624f1c2accbd3b264288b16b00c559a40e09251e72e55dcd71a70aa8e2bca. Windows .96 artifacts are archived under windows/archive-0.0.96/; the .96 APK is retained. Paired movement/contact validation is pending.


## 2026-12-28 .98 paired map transitions and Android Raider rejoin crash

The Android archive `dw3-logs-20261228-222123.zip` is from build .97 on a Samsung SM-A022F (Android 11, ARMv7). It contains a real SIGSEGV (`status -11`, fault address `0x3a000000`) at map `0x23F`. The last messages show the client requested a Raider rejoin to Defender map `0x237`, then still selected the local player actor on old map `0x23F` immediately before the crash. The native report has no ARM registers or symbolized stack, so this sequence identifies the risky rejoin path but does not prove the exact faulting instruction.

The Raider client now restores the old actor's control before requesting a map change and stays out of the old-map actor update while the rejoin is pending. The transition-loading boost is scoped to the paired `TRANSITION` phase and Raider map rejoin: CD data reads use 4x while that transition is active, then return to normal on the field phase/map arrival or a 15-second timeout. Fast-forward remains locked at normal game pace for the entire matched session, so player inputs and cutscene requests cannot change chase speed. The Windows Defender still uses the existing authoritative contact and battle path.

In the Windows log, the later Defender disconnect was followed by the intended AI Raider fallback, AI contact, and battle-menu creation. The `.152110` Windows report was produced when Nanda force-closed the app during that AI test; it is not counted as a game crash. A separate `.151927` Windows D3D12 access-violation report is from another field session and is not yet correlated to the Android rejoin crash. The Android rejoin change and transition timing still need manual validation on both clients.

Build .98 completed for Windows game/launcher and Android ARM32. APK versionCode 98; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .97, so it updates in place without uninstalling. APK SHA-256 7796f100ab0cc42138fc12e70751738d01134710b4112ef24213cdebff7972a5. Windows Raider EXE SHA-256 52c29118cadd5047fb1c617035d547db0938f2c71b1e8a4b3c717dffc6717e38. Windows .97 artifacts are retained under `windows/archive-0.0.97/`. Test map transitions during pursuit, confirm normal movement pace and disabled fast-forward controls, and repeat Android Raider rejoin/disconnect/contact.

## Raider client interaction lock

While paired as Raider, the local player is only a proxy in the Defender's field. Its NPC talk, field spots/items, map-event triggers (including local exits and warps), field menu, and port-provided NPC screens are disabled. D-pad movement and server-directed map rejoin remain available; the Defender's own interactions are unchanged. The lock remains active through disconnect/timeout return and is released only after the original map and position have been restored. Build .99 completed for Windows and Android ARM32; paired manual validation is still pending.


## 2026-12-28 .99 Raider client interaction lock

While the local client is paired as Raider, NPC talk, field spots/items, map-event triggers, local exits/warps, field menu, and port-provided NPC screens are blocked. D-pad movement remains available; map changes are driven by the Defender's server-authoritative state. The lock remains through disconnect/timeout recovery and is released only after restoring the saved original map and position. Defender-side interactions are unchanged.

Build .99 completed for Windows game/launcher and Android ARM32. APK versionCode 99; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .98 for in-place installation without uninstalling. APK SHA-256 eceb183e112d153d29dbfa45ef5e3e283b6aefd212a96757c5a02d9459eda25e; Windows Raider EXE SHA-256 a3e7d5d68f9014dc9a17d8a4d465aad05af35f293fbf44aec1124a66a270bf43. Windows .98 files are preserved under `windows/archive-0.0.98/`. Paired manual testing of NPCs, field items, map triggers, menu access, movement, and disconnect return is pending.

## 2026-12-28 Android .98 log review before battle checkpoint

The `dw3-logs-20261228-225112.zip` export contains a crash report, but that report identifies build .97 (`7064675`) and the old-map Raider rejoin path: it requests map `0x237` while FIELDSTG is still on `0x23F`, then faults. The archive `system.txt` identifies launcher .98, and later .98 game sessions continue through map transitions and reach Raider contact/battle without a new crash report. Treat the bundled SIGSEGV as a stale .97 report, not a crash from the video-two .98 run.

The Android log also records several peer disconnects before the last successful pairing. The client returns to matchmaking and the last session reaches contact; this log alone does not identify whether the earlier disconnects came from the server, the network, or the remote client. Keep connection stability on the next manual-test checklist. The .99 interaction-lock checkpoint is ready for the next multiplayer battle work.


## 2026-12-28 Raider local movement authority split

The 23-11-10 video and Android 23:17:01 archive contain .98 and .99 sessions; Android is the Defender. The sustained chase in the .98 section shows authority movement through map transitions and mostly 50–90 ms RTT, with occasional higher samples. In the later .99 section, the peer disconnects and subsequent attempts repeatedly report matched with raider followed almost immediately by peer disconnected. The Android log proves matchmaking succeeds before those drops, but cannot identify whether the Windows peer, relay, or network closes the session.

The Raider client previously overwrote its local player actor with each received Defender pose. A separate render-only predictor was capped at 16 pixels, leaving the controlled actor, its collision position, and its drawn position out of step. It also replayed input through an extra collision simulation. This explains the held/walk-in-place feel and can make the field sprite appear outside its local hitbox even while the Defender's authoritative actor keeps moving.

The source change removes that per-frame authority overwrite and the render-only replay. The Raider client's normal FIELDSTG actor now advances from local input and map collision; drawing and camera follow that exact actor position. The Defender still receives directional input and moves its own authoritative Raider actor using the existing FIELDSTG movement/collision path. Spawn and map rejoin still align once to authority; Defender-side contact and battle checks remain authoritative. New logs compare local and authority coordinates, ACK lag, RTT, and pose freshness. This deliberately allows temporary local/Defender position error rather than pulling the Raider back on every pose.

The color change is not identified by this Android archive: its recolor: Ghost battle enemy, red message describes the battle model, and field actor spawn logs use sprite file 0x01870070. A matching Windows log and the precise video timestamp are needed to distinguish a field sprite/palette issue from another actor being visible during transitions. The rapid post-match disconnect also needs the Windows log from the same run.

Windows .100 game and launcher builds completed. The game is import-artifacts/multiplayer-prototype/windows/dw2003-multiplayer-prototype.exe (SHA-256 a3e185a22f0efca7598b7469d001b0472ab9036f7616de021f8a16d99963abf6); launcher SHA-256 6fbd3a360f30f662d21c6a8c75cac9c84bc4ec3cdd2015f0ed68ce5ebbfb6199. Windows .99 files are preserved under windows/archive-0.0.99/. Android ARMv7 APK .100 is at import-artifacts/multiplayer-prototype/android/dw2003-0.0.100-android-armeabi-v7a.apk (versionCode 100, SHA-256 b58d71fe78d13a723919adafc756f043e8582a8d35cde017828f06812719396f). Its signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .99, so it installs as an update without uninstalling. No paired manual test has been run.

## 2026-12-28 Raider contact sync correction (.100 test, .101 checkpoint)

The two 23:40 and 23:43 videos and the paired Windows/Android logs are the same session. Both clients reached map 0x23C and initially synchronized at 1195,1014. During the chase, the Windows Raider's local position differed from the Defender authority by roughly 400–788 pixels while RTT stayed around 55–61 ms, pose age was fresh, and ACK lag was usually 3–7. Android confirms the authority actor continued moving and acknowledged inputs. Build .100's local-only movement therefore drifted away from the Raider position used on the Defender. Contact is checked on the Defender against the authority actor (within 20 pixels on both axes), which explains why visual closeness did not start battle and why the Defender saw the Raider elsewhere.

For .101, restore authority reconciliation for local Raider gameplay and collision, retaining the bounded, smoothed render prediction and input replay used before .100. That keeps contact aligned with the Defender authority while the Raider client draws a responsive predicted position. The user confirms Windows was force-closed; do not count this session as a game crash. Validate movement smoothness, mutual visibility, contact battle, and map rejoin in the next paired manual run.

Windows game/launcher and Android ARMv7 .101 builds completed. APK versionCode 101; signer SHA-256 f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d matches .100 for in-place update without uninstalling. APK SHA-256 255cb7d0ef8a4b7c49008cee19baa307e12bb5fd8f524092430e04940c71967c; Windows Raider EXE SHA-256 d7d3f7844fbf72cafa44e66fb6883eabce87f96bbfd26447af9c6784bfa828bc. Windows .100 files are preserved under windows/archive-0.0.100/.


## 2026-12-28 .101 video review

The 23:54:56 recording shows noticeably steadier Raider movement through the field chase and across map changes. In the sampled sequence there is no obvious large pullback or extended walk-in-place, and the Raider remains visually close to the Defender. The clip is one viewpoint and does not show a clear battle start, so exact cross-client hitbox/contact alignment still needs confirmation from a paired contact test. The user reports the build is much better and approved pushing this checkpoint.

## 2026-12-29 battle-multiplayer transport foundation

The `battle-multiplayer` branch starts from `.101` (`3778934`, `Checkpoint Raider authority sync .101`). The first implementation slice adds protocol v2 recognition for battle messages, adds Android/Windows resume-token auth framing, and lets the relay reserve an active v2 pairing for a 60-second reconnect window. The current live VPS has not been updated. A v2 game client requires the v2 server source to be deployed before it can authenticate.

This branch contains the v2 transport foundation and client disconnect hooks. The client stores its match token, pauses FIGHTSTG turns and input during the active-battle grace, reconnects to the same v2 pairing, and routes timeout aborts by role. PvP contact, party exchange, READY, and synchronized turn handling are not yet connected, so the branch is not yet a playable multiplayer battle. The architecture below remains the implementation contract.

### Gameplay contract

- A matched human Raider and Defender start this battle only when the Defender's authoritative field simulation detects their Raider and Defender actors making contact on the same map. The Raider client's local picture does not independently start a battle.
- Each player uses their own active Digimon party. The party owner is the source of truth: the Raider's party shown in battle must match the Raider's local party, and the Defender's party shown must match the Defender's local party. The remote client receives a read-only battle snapshot; it never writes the other player's party into its save. This does not require both players to choose identical species or lineups.
- Each action is turn-based. Only the owner of the Digimon whose turn is active may submit its command; the other player waits. Use the existing battle speed/event queue as the initial turn-order rule, so one player's Digimon may have consecutive actions if the normal queue schedules them. Strict Raider/Defender alternation would be a separate gameplay change.
- Keep offline battles and the existing AI Red Ghost encounter on their current single-player setup and result paths. A human Raider contact uses a new multiplayer battle entry point; it must not call the AI-contact path that disarms the peer session and creates an AI enemy roster. Use the existing AI Raider BGM (`RAIDER_BATTLE_MUSIC`, `0x60880000`) without changing it.

### Proposed flow and responsibilities

1. **Contact and offer:** The Defender remains authoritative for map, collision, and contact. On contact it creates a unique battle ID, locks field movement/interactions on both clients, and sends a battle offer. Repeated contact frames must not create duplicate battles.
2. **Party snapshots and readiness:** Both clients send compact snapshots of their own battle party (species/identity, level, battle stats, current HP/MP, moves, and battle-relevant statuses). Validate the battle ID, party bounds, and values. Each client shows its local party plus the other player's snapshot. Start only after both snapshots are accepted and both peers send READY. A timeout, mismatch, or disconnect aborts setup cleanly; it is not a defeat.
3. **Battle setup:** Add an explicit battle context such as `SINGLE_PLAYER`, `AI_RAIDER`, and `MULTIPLAYER_PVP`, plus a side-owner mapping for Raider and Defender. Reuse the existing battle scene, UI, animations, and combat primitives where practical, but route multiplayer initialization and teardown through their own functions. Do not let multiplayer context change the single-player or AI Raider branches.
4. **Turn input and resolution:** Keep the Defender as battle coordinator because its field simulation authorized contact. Both clients render the same battle and wait on the same active turn. The active owner sends a command tagged with battle ID, turn ID, sequence number, and party slot. The Defender validates ownership and turn order, resolves the action and random results once using the existing battle rules, then relays an authoritative action result and updated battle state. The Raider applies that commit for display and cannot resolve the same action a second time. Reject duplicate, stale, out-of-turn, or foreign-party commands.
5. **Completion, disconnect grace, and cleanup:** A disconnect during an active PvP battle pauses turn progression and preserves the last committed battle state for 60 seconds. Reconnect only to that same battle/session; never put either player back into general matchmaking during the grace window. If the Raider does not reconnect within 60 seconds, abort without declaring a winner and return the Defender to the exact field map saved when authoritative contact started the battle. If the Defender does not reconnect within 60 seconds, abort without Game Over and restore the Raider to its saved original map/position, despawning the Raider from the Defender's field. A reconnect within the window resumes from the committed turn. Normal combat defeat still follows its role-specific outcome. The Raider's local save may persist only its own party changes through the normal local save path; decide experience, items, and rewards before implementation. Never persist the remote party snapshot.

### Protocol boundary

- Keep the VPS as a matchmaking and message relay; it does not simulate turns or decide battle outcomes.
- Add typed battle messages under the existing `raid.*` relay namespace (for example `raid.battle.offer`, `raid.battle.roster`, `raid.battle.ready`, `raid.battle.command`, `raid.battle.commit`, `raid.battle.result`, and `raid.battle.abort`). Include battle/turn IDs and monotonic sequence numbers so clients can reject stale or replayed messages.
- Client protocol v2 validates offer, roster, READY, and battle message envelopes. The v2 relay separates v1/v2 queues and reserves active battles for 60 seconds; client runtime hooks use the per-match token to resume the same opponent and preserve local in-memory battle state. Deploy the v2 server before connecting v2 game clients. The PvP entry and turn code still needs to emit and consume the complete battle payloads.
- The VPS remains a relay and does not simulate combat. The v2 server reserves an active battle pairing for 60 seconds after a socket drop and authenticates reconnects to that same pairing; field-only sessions keep their existing disconnect behavior. Deploy this server before testing.
- Deliver network events to the game thread before touching battle state. Keep socket work out of the game frame loop, consistent with the existing Windows and Android transport architecture.

### Implementation order and acceptance checks

1. Add multiplayer battle context and side ownership without changing single-player or AI Raider setup/results.
2. Add authoritative contact offer, idempotent field lock, party snapshot exchange, READY gate, timeout, and abort recovery.
3. Adapt the existing turn scheduler so only the owning client can issue a command for its active Digimon; add coordinator resolution and replicated commits.
4. Wire PvP completion into the disconnect hooks. On grace expiry, Raider disconnect returns Defender to the saved contact map; Defender disconnect returns Raider to its saved original map and despawns it. Neither disconnect is a combat defeat.
5. Connect the PvP contact/READY/turn flow to `def_multiplayer_battle_begin()` and `def_multiplayer_battle_mark_active()`, then validate offline single-player and AI Raider battles remain unchanged. Test contact, party mirroring, turn ownership, reconnect before 60 seconds, and both timeout routes on Windows and Android.

The current `.101` video supports the improved field movement checkpoint but does not prove mutual contact alignment or show a confirmed battle start. Verify contact from both viewpoints and logs before using PvP battle tests to diagnose battle behavior.


## 2026-12-29 battle disconnect runtime slice

The client stores the per-match resume token, retries the same v2 pairing after local transport loss, and preserves in-memory battle state when the relay reports `match.peer_disconnected`. `WFIGHTMN` pauses turn processing and pad input during the 60-second grace, resumes without reinitializing the battle on `match.resumed`, and enters result-0 cleanup directly after expiry, even if a command menu was open. Raider-side timeout requests restoration to the original map/position; Defender-side timeout routes to the contact map captured by the PvP entry. Setup disconnects use result-0 cleanup without a grace window. Existing AI Raider and offline battles do not opt into these hooks.

The new PvP contact/READY/turn implementation must call `def_multiplayer_battle_begin()` with the authoritative contact map and call `def_multiplayer_battle_mark_active()` after both peers are READY and the first turn is authorized. Until that entry point emits battle frames, this disconnect slice is not end-to-end testable and the old AI contact battle remains unchanged. The v2 server changes must be deployed before clients can resume tokens. No build or paired runtime validation has been run for this slice.


## 2026-12-29 PvP turn envelope and outcome isolation

The v2 client protocol now has strict `raid.battle.turn` and `raid.battle.command` builders/parsers. Turn frames carry the turn ID, owner role, and acting party slot. Command frames carry the turn ID, sender role, acting slot, menu command, arguments, and team technique; fields are range-checked before use. Runtime menu submission, Defender turn validation, authoritative commit payloads, and synchronized action resolution remain unconnected, so this protocol increment does not make battle PvP playable.

The battle cleanup path now distinguishes an active PvP context from the AI Raider encounter. On result-0 setup abort or 60-second disconnect expiry, a Raider returns to its saved original map and a Defender returns to the contact map. A normal PvP Raider defeat returns to its origin without Game Over; a Defender defeat keeps the game's Game Over route. The AI Raider result route and its BGM constant `0x60880000` are unchanged. Manual paired validation is still required after contact, turn, commit, and battle entry are fully connected. No build or paired runtime validation was run for this slice.


## 2026-12-29 remaining battle work and hybrid movement transport

The next paired manual check uses **two Windows clients launched on this PC, both connected directly to the VPS**. This is not a loopback-server test. Keep the clients on the same protocol/build; use separate portable settings directories so their Defender/Raider roles do not overwrite one shared `settings.json`.

### Movement transport

Only high-frequency field movement frames use UDP: `raid.input`, `raid.pose`, and `raid.target`. Authentication, matchmaking, match state, reconnect, battle messages, and results stay on WebSocket/TCP. A client binds the UDP socket with the unguessable resume token issued by the paired WebSocket session. The server relays datagrams only between those paired v2 clients and only for those three movement message types.

Until the UDP bind is acknowledged, and again if its heartbeat ACKs go stale, the client sends/receives movement through the existing TCP relay. Input and pose frame/sequence checks remain in the current parser and game path. UDP is a transport change; it does not change FIELDSTG movement, collision, pairing, or battle authority.

### VPS and client rollout

The server defaults the movement relay to UDP port `7444`; set `DW3_MP_UDP_PORT` to override it. Keep the existing WebSocket TCP port `7443` open and also allow inbound UDP `7444` in both Windows Firewall and the VPS provider firewall. Deploy the server with its UDP relay before installing the matching Windows client build. Check `/healthz` for `udpPort: 7444`; it reports the configured listener port, while the server log confirms the UDP socket actually bound. The current server Release build succeeded with zero warnings/errors, and the Windows game executable is `build/port-win/dw2003.exe`.

For the manual run, launch one Windows client as Defender and the other as Raider from this PC, and point both at the VPS WebSocket URL. Confirm both logs report `movement UDP relay ready`. Then compare movement, mutual Raider visibility, contact/battle start, and map transitions. If either log reports the initial five-second TCP fallback or later `movement UDP acknowledgement lost`, capture both logs and check the UDP firewall/listener before interpreting movement quality. The user performs the gameplay test after the VPS is updated; this checkout does not deploy to the VPS.

### Remaining battle work

Continue battle implementation and validation separately from transport checks: verify that both clients use the same battle roster, take turns from server-ordered commands, preserve the existing AI Raider BGM selection, and apply the agreed role-specific win/loss and disconnect return rules. Movement transport does not make PvP battle ready by itself.


## 2026-12-29 Raider `TARGET FOUND` join notice

The Raider client opened its blue `TARGET FOUND` `MessageWindow` as soon as the local avatar was assigned the Red Ghost role, before the initial map and authoritative spawn synchronization necessarily finished. Its generic 200/240-frame timer ran during that join. The pointer must be discarded when FIELDSTG replaces the map heap; retaining it caused the old-map notice crash fixed in build .64. The banner could therefore disappear while the pairing was still active.

The shared game code now keeps the join notice alive while the matched Raider waits for `multiplayer_remote_spawn_sync_pending` to clear. It recreates the notice on the current map heap after transitions, pauses the short toast timer during synchronization, and resumes the existing timer after the first fresh authoritative pose aligns the spawn. Windows and Android use the same implementation. The Windows game (`dw2003.exe`), launcher (`dw2003-launcher.exe`), updater, mods, symbols, and versioned package ZIP are placed directly under `import-artifacts/multiplayer-prototype/windows/`. Normal-package ARMv7/ARM64 Android APKs were rebuilt; APK application ID and signer match .101 for in-place update. Paired gameplay validation remains pending.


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

## 2026-12-29 VPS UDP relay host shutdown on peer disconnect

The VPS log shows `UdpMovementRelay.ExecuteAsync()` failing while sending a TCP movement fallback through `RaidPeer.SendTextAsync()`. A peer can close its WebSocket response after `TryRouteUdp()` checks `Socket.State` but before `SendAsync()` writes. Kestrel then reports a canceled send with an inner `ObjectDisposedException`; because the exception escaped the hosted relay, the configured `BackgroundServiceExceptionBehavior=StopHost` shut down the entire server. Once that happened, new clients could not connect until the VPS process was restarted. This can explain connection failures after the crash, though it does not by itself establish why the earlier matchmaking attempt began disconnecting.

`UdpMovementRelay` now catches cancellation caused by a disconnected WebSocket and expected WebSocket/disposal exceptions around only the TCP movement fallback. It drops that movement frame and keeps the UDP listener alive. Host shutdown cancellation still exits the loop normally. Rebuild and redeploy the server before the next connection test; no VPS deployment or server build has been run for this fix yet.

## 2026-12-29 Field reconnect loop with current .107 clients

The Android .107 log shows successful `match.ready` and Raider actor creation repeatedly followed by transport closure. VPS Kestrel logs show successful WebSocket upgrades (HTTP 101), so these sessions were accepted before they ended. Source review found a lifecycle mismatch: when a Raider disconnected, the server requeued the existing Defender WebSocket, while the shipped Defender client handles `match.peer_disconnected` by stopping that socket and reconnecting. The extra peer event plus socket shutdown can run duplicate stop/retry handling against a socket the server still considers reusable.

For non-battle field disconnects, the server now closes the remaining peer's old WebSocket without sending the additional `match.peer_disconnected` frame and without reusing that Defender socket. Both shipped clients already reconnect after a transport close. Active battle disconnects retain the existing `match.peer_disconnected` 60-second grace path. The server logs which role left and which peer it closed. No client source or .107 artifact changed. The server still needs to be built and deployed, then tested with existing .107 clients.

## 2026-12-29 Windows WinHTTP idle timeout and server heartbeat

The newer VPS request durations repeatedly measured about 9.8–9.9 seconds before the application-aborted WebSocket ended. The current Windows client calls `WinHttpSetTimeouts(session, 5000, 5000, 10000, 10000)`, while the server previously sent WebSocket keep-alives every 20 seconds. This timing strongly points to the Windows receive-idle timeout expiring before the server heartbeat; the short paired Android connection then ends when the server closes its counterpart. The server now sends a WebSocket ping after 4 seconds idle and waits 5 seconds for its pong, keeping the heartbeat within the existing Windows .107 timeout. Android .107 already answers server ping frames. No client build or source change is needed. Validate that Windows WebSocket lifetimes no longer cluster at ~10 seconds and that repeated pairings settle.

## 2026-12-29 Inn exit state retry and client build 0.0.108

Intermittent pairing after the Defender leaves an Inn matched a lost initial `raid.state`: `multiplayer_send_state()` marked a map/phase as sent before checking whether the WebSocket transport queue accepted it. A transient enqueue failure then suppressed that state until another map or phase transition. It now records the state only after a successful enqueue, so it retries on later field frames. The `raid.state` control message stays on WebSocket/TCP; `raid.input`, `raid.pose`, and `raid.target` remain on UDP.

Windows WinHTTP receive timeout is infinite for the long-lived control WebSocket. The server sends a small text heartbeat every 3 seconds, which existing .107 parsers ignore; this prevents idle field sockets from cycling while movement is carried over UDP.

Windows and Android client build 0.0.108 completed. Android application ID remains `com.al4xdev.dw2003`, versionCode is 108, and both ARMv7 and ARM64 signer SHA-256 values match .107 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), allowing in-place updates. Windows package and direct files are under `import-artifacts/windows/`; Android APKs are under `import-artifacts/android/`. Pairing immediately after Inn exit still needs manual validation.

## 2026-12-29 Raider explicit entry prompt

`match.ready` now opens a persistent bottom notice on the Raider client. It shows `CONNECTING TO TARGET` until the Defender reports a normal `FIELD` map, then asks for the mapped confirm button (`A` on the Xbox layout) to enter. While the Defender is in an Inn, Submarimon, or another unavailable phase, the notice says `TARGET BUSY - WAIT` and does not accept the button.

On confirmation, the Raider sends `raid.join` over TCP. The Defender activates its Player Raider only after receiving that message. Defender map/phase state remains TCP; the high-frequency `raid.input`, `raid.pose`, and `raid.target` traffic stays on UDP. The server already relays `raid.*` messages, so this change does not require a server update. Both players need matching updated clients; the new Defender waits for `raid.join`.

Windows game and launcher build 0.0.109 completed and passed the package's GUI subsystem, manifest, and import checks. Windows package SHA-256: `dab446baf1d7104872fed2bf525bc83cd74e43cdef3549c9acb2486db48c42f2`; symbols package SHA-256: `0d4fd34c7e1e0334d05c43ada97b369701129185e971e1e31389f5db7ac07536`; game executable SHA-256: `3932c05a260bc4fb5141d4291f89a09f169cf067e9aa19851f6dd4c9c80291df`. Files are in `import-artifacts/windows/`; the previous direct Windows files are preserved under `archive-before-0.0.109/`.

Android ARMv7/ARM64 0.0.109 APKs built successfully with application ID `com.al4xdev.dw2003` and versionCode 109. The local `.dumps/android-home/.android/debug.keystore` fingerprint matches both 0.0.108 APKs (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so the new APKs can update them in place. ARMv7 SHA-256: `4cd0fc7b4952f31a621fedf20401279d5a3029f1c4059deb7f20221ccc6e58c8`; ARM64 SHA-256: `3b2ed4872823eb36f0457b4980c98587e9a5c85972a4350cb8ca873128a29686`. APKs are in `import-artifacts/android/`; paired gameplay validation remains required.

## 2026-12-29 Contact-battle reconnect and client build 0.0.111

The current field-contact path closes the multiplayer transport before entering the existing AI-handled battle. The PvP battle entry/turn hooks are not wired yet, so a stale server `BattleActive` flag was not the cause of this reconnect failure. The Android socket bridge could let an old connect/read worker finish after the new session started; that old worker could clear the new session's running flag or interfere with its socket/queue. Each Android transport generation now owns its own queues and socket, and an old worker cannot publish a disconnect into the new session. Windows now keeps a stopping worker handle until it exits and retries startup instead of treating a still-running old worker as a live new connection. The server and UDP movement protocol are unchanged.

Windows and Android 0.0.111 builds are staged under `import-artifacts/windows/` and `import-artifacts/android/`. Windows package and symbols SHA-256: `87b37c15662c2d8d4829f5a927a6561426875d4635dd226545705984c6f5bc29` and `de082757c32037a5c9f9f841bc117b99f7feb57bc2c035fbd6301865c3aaba99`; Windows game EXE SHA-256: `b634fbc1e9469b36f18956e8ef541881ee1b999f7704ea27086c9dd1accd8124`. Android APKs use package ID `com.al4xdev.dw2003`, versionCode 111, and signing certificate SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .109 for in-place updates. ARMv7 and ARM64 APK SHA-256: `41a2dd9ed452bd13a1587761db95260892625cb557032da0849c5334aef68339` and `65900a757b101f566b0221f2435aff5812e526d569dfe18bb6051ab9c1f5173e`. The .110 artifacts were an earlier diagnosis candidate and are superseded; use .111 for this reconnect test. Manual validation: complete a Player Raider contact battle, let both clients return to field, then confirm fresh matchmaking and the Raider's `PRESS A TO ENTER WORLD` prompt. Test Windows-to-Windows and Android-to-Windows reconnects. Movement packet format and transport routing remain unchanged: field movement stays UDP; matchmaking and state stay TCP. No server redeploy is needed for this client fix.

## 2026-12-29 Raider invite notice crash after random encounter; client build 0.0.112

The newest Windows crash report was symbolized with its matching .111 PDB. It shows an access violation reading `0xffffffffffffffff` in `heap_stop_object()` (`src/main/heap.c:424`), called by `def_player_raider_frame()` while it updates the Raider join notice. Immediately before the crash, the player ran from a Rare Target encounter; the game returned to FIELDSTG/WSTAG465 and the next field frame crashed. A random battle replaces the field heap even if the map ID stays the same. The pending `TARGET BUSY`/join notice pointer was only invalidated on map-ID change, so the notice refresh could pass a freed pointer to `heap_stop_object()`.

`def_raider_battle_prepare()` now drops the map-owned Raider notice pointer and its UI state before any normal battle heap transition, without dereferencing it. A pending invite rebuilds its notice when the field resumes. This shared native path applies to Windows and Android; it does not change networking or movement. The available Android log archive is older: it reports launcher 0.0.107 and does not contain this random-encounter crash sequence. Android uses the same fixed native code, but the exact Android scenario still needs a fresh .112 test log if it recurs.

Built Windows and Android client 0.0.112. Windows package/symbols SHA-256: `f8aa5236025947ef7b0cc6da9b8dafd74e3751033d51066321b7ec3deff4e8aa` and `91617161ae74126e01e9e3b4ace30bebf11904e1c121f03460210dea0d80216f`; game EXE SHA-256: `20ecba7f3959a30019dfbd75409839f2aabebcceb47edfe0cee9345c7b4cb9fd`. Android package ID is `com.al4xdev.dw2003`, versionCode 112, and both APK signatures match .111 for in-place updates. ARMv7 and ARM64 SHA-256: `16bb47c0377a04edf86e667fb32351a16bce30dc31ba8da71134e88c6cd6d0ee` and `195318688196ec7def26ef127db562c6dc0d5a41d28d61b3a4ba0754caecfc6c`. A first local .112 candidate was kept before rebuilding; distribute the final .112 package hashes listed above. Test .112 by entering a normal random encounter while a Raider invite is pending, running from it, and checking that the field and invite return without crashing. No server redeploy is needed.

## 2026-12-29 Raider visual prediction under network jitter

The Windows client log showed RTT spikes up to 528 ms and ACK backlog up to 26 inputs. Raider rendering previously allowed at most 16 px of local prediction, which could make movement look held until Defender authority caught up. The Raider visual lead now scales from pending ACK frames and half the measured RTT, with a 64 px upper bound. It still uses FIELDSTG collision prediction; a fresh Defender target sample tapers the lead to zero within 24 px and reaches the full cap at 72 px. If the target sample is stale, the prediction cap is halved and limited to 32 px. Actor position, collision, and battle contact remain Defender-authoritative. UDP/TCP routing and packet formats are unchanged.

Build and manually compare Raider movement at low latency and under jitter. Confirm that animation stays responsive, the Raider does not visually pass through obstacles, and battle starts only when the authoritative actors make contact. Two Windows clients write into the same `game.log`, so isolate their logs or add instance IDs before using position samples to prove a collision stall. The adaptive prediction change does not diagnose or fix rare WebSocket pairing failures; collect the matching VPS `RaidWebSocket`/`UdpMovementRelay` log for those.

Built Windows and Android client 0.0.113. Windows package SHA-256: `3f20e7139037abd2245468865e6ddc50899467acd0a3d3d5ca4a158a45aaf236`; symbols package: `1cd16e32a83e7db8e320d70f665776d18826cf12cd30716f8f6734aa2e710507`; game EXE: `b5f9aa6dd5622d4c6adc0e964b63c557e8def317f6107b02af7dc056d072c329`. The previous direct Windows executables and PDBs are preserved in `import-artifacts/windows/archive-before-0.0.113/`. Android package ID is `com.al4xdev.dw2003`, versionCode 113, and both signatures match .112 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). ARMv7 APK SHA-256: `6d0ec03d91c8021918b1cacc7d500094fabdbdc4d9d55639b0383028b10947eb`; ARM64: `53c97733df7fca57fe8898f0ced56cd24fc9bcf0aaf13fa777baf31ddd177fdd`. Automated package/version/signature checks passed; paired gameplay validation remains pending.

## 2026-12-29 Pause disabled while matched

On `match.ready` and `match.resumed`, the client disables the SDL pause hotkey action (normally P) and the FIELDSTG Start-button path that opens the in-game menu. This applies to both Raider and Defender on Windows and Android. The original hotkey binding is restored when the matched session ends; pause remains available outside multiplayer. No server or movement protocol change is involved. Manually verify Start and P do nothing during a match, then verify both work again after disconnect/session end.

Built Windows and Android client 0.0.114. Windows package SHA-256: `ddb0e46475bd14620b602cbaf7939d0d4dcd97d88ec34f61866a196792b8a1be`; symbols package: `43957009f8e9bbda3c7ca5c2ee41b618595df3f6837ca2b179e5f2bc76b78c7d`; game EXE: `4c2535bd239463f5093047e14eb37081b08a14f640cbf85caada970b9aae9ae0`. Windows .113 direct executables and PDBs are saved under `import-artifacts/windows/archive-before-0.0.114/`. Android package `com.al4xdev.dw2003`, versionCode 114, signer matches .113 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). ARMv7 SHA-256: `4ab0e8c0eacf87531a6b6d426df667ec1b88d2baddcc87d1085f99805fdb6c3c`; ARM64: `b61529ac4205233c46fb4cf0f127533379a7baeab9d92159a00a64319aacb08c`. Build and package checks passed; manual pause and multiplayer gameplay checks remain pending.

## 2026-12-29 Raider diagonal collision slide; client build 0.0.115

The Android Raider log and the local Windows Defender log are the same session. On the Defender, the authoritative Raider remained at `(662,854)` across 12 diagnostics while input direction 9 continued arriving, the input lease stayed active at 3–8 ticks, and ACK advanced from 2216 to 3027. The Raider later moved to `(623,844)` and contact started. Android received fresh poses at the same fixed position. The Windows FIGHTSTG crash report at the end was confirmed by the user as a force close and is unrelated to movement.

The player Raider movement helper swept the entire diagonal vector and restored the actor to the last safe position if any collision probe blocked it. That rejected the whole diagonal at corners even when one axis had a clear path, leaving the Raider walking in place. It now tests the remaining X and Y movement separately, chooses the axis with more collision-free travel, and alternates the choice on ties. Every candidate still passes the normal FIELDSTG collision probes; this does not let the Raider cross walls or map obstacles. Cardinal blocked movement retains its existing behavior. The shared PC_PORT path covers Windows authority and Android Raider prediction.

Built Windows and Android 0.0.115 for manual low-latency and jitter testing. Windows package SHA-256: `fef63f4d94034dab08fcf8c3e20d95406a46840213189d05f30f7401352b7f12`; symbols package: `377b88979c6c20484218bc4a177d56c9bb01f529f122b88e279ef1c0c10b031a`; game EXE: `0d60fc4fc147736c530f4913378ca80f2e907531df8d166c7103a796a1a503ff`. Previous direct Windows executables and PDBs are archived in `import-artifacts/windows/archive-before-0.0.115/`. Android package ID `com.al4xdev.dw2003`, versionCode 115; signer matches .114 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). ARMv7 APK SHA-256: `41d83ef182bf40acd924b81ae353dd3cfa8e65b0455aa86895ca8e5f0f99cd2f`; ARM64 APK: `60b7d7d3b075c423a6af8386c36a3ff90050eefe262d795dee9c5bdda9d4b139`. Package checks passed; collision-slide gameplay validation remains pending.

## 2026-12-29 PvP contact offer and party READY handshake

The Defender's authoritative same-map contact check now starts a PvP setup offer instead of closing the field socket and entering the AI Raider encounter. The Defender sends `raid.battle.offer` over the existing WebSocket/TCP session. Both clients pause field input and Raider proxy movement during setup, capture their own current party as read-only roster snapshots, exchange `raid.battle.roster`, validate the peer role/battle ID/sequence, and send `raid.battle.ready` after both rosters arrive. Snapshot data includes species, level, current/max HP and MP, stats, elemental resists, penalties, and the base-form signature technique. Remote roster data is held in memory and never written to either save. The server remains a relay; no server or UDP movement changes are required.

After both READY messages, the field lock is released and the session stays connected. Contact is suppressed until the actors separate, preventing repeated offers. A 10-second setup timeout also releases the field instead of leaving either player stuck. This checkpoint deliberately stops before FIGHTSTG entry: it proves contact, offer, roster exchange, and READY only; battle display, turns, state commits, result persistence, and the active-battle 60-second reconnect path remain for the next phase. The public roster-copy hook is available for that integration. Windows native target `cmake --build build/port-win --target dw2003` compiles successfully. No client package build or paired gameplay verification has been run yet.

## 2026-12-29 PvP battle turn and result integration; Windows debug slot 3

The READY gate now enters the existing FIGHTSTG scene with each owner's roster mirrored in memory. The normal FIGHTSTG event queue chooses turn order. The acting client submits a role/turn/party-slot command over the existing WebSocket/TCP session; the Defender runs the action once and sends a runtime commit, and the Raider applies that commit before continuing. Supported commands are attack, technique, digivolve, party switch, and team technique. Escape is blocked for this encounter; item, Blast, and other unsupported commands currently fall back to attack. The existing 60-second active-battle disconnect/resume handling remains in use. Battle results keep the role rules: a losing Defender gets Game Over; either Raider result returns the Raider to its original map, without carrying the battle into that map. Movement packets remain UDP and the server remains a relay.

Windows-only debug: press O before contact to arm Bk Kimeramon for the local player's third battle-party slot. It requires a full three-member local party, replaces only that member in the temporary battle snapshot, and uses the existing species-237 model with the black recolor and `Bk Kimeramon` display name. Its level 50, HP 4200, MP 1200, scale-16 stats, and signature technique use the Armageddemon (record 382) AI Raider baseline. The original third party member's saved species, HP/MP, and battle EXP participation are left unchanged. Android has no O shortcut; it can display the Windows player's transmitted Kimeramon as the remote opponent.

Windows and SDL native targets compiled. Windows 0.0.116 is staged in `import-artifacts/windows/`; game SHA-256 is `23f2e927489a9ec8ae8dd35d2e15ac975b19db69c4ea5b8b38a4d1a8b5f9a647`, package ZIP SHA-256 is `52ef46a9598d05a0cff62626c4dcb32e897f90bbd4385f255bf7bdd9fc928cb1`, and the previous direct .115 files are preserved in `archive-before-0.0.116/`. Android ARMv7/ARM64 APKs are also staged there under `import-artifacts/android/`; both use package `com.al4xdev.dw2003`, versionCode 116, and signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .115 for in-place updates. APK SHA-256: ARMv7 `6f4d0fdc9ab3a742dc347d12ad5cee71b4499705c4535759cb7d8d6f6d22eab6`; ARM64 `efccf6368a8b990c1cbd5b49c861dcdfc04a8b3f7e6eaeab4cdb5400ee6bc4c9`. The Windows package checks passed and Android package metadata/signatures were verified. No paired battle test has run yet.

For manual testing, use Windows `import-artifacts/windows/dw2003-launcher.exe` with the 0.0.116 build and install either matching APK over .115. The VPS does not need a new build or port change if it is already running the v2 relay: battle frames use the existing TCP WebSocket on port 7443; movement remains on UDP 7444. Test both player roles, turn/commit sync, party switching, Windows O debug slot 3, win/loss return routes, and a disconnect/reconnect. Item, Blast, and unsupported actions currently resolve as basic attacks.

## 2026-12-29 PvP contact handshake delayed under TCP movement fallback

Android archive `dw3-logs-20261229-200802.zip` received the Defender's offer and roster for three contact IDs. It sent its own roster and READY only for the third ID (`2533367271`); shortly afterward Android logged `local transport disconnected` and returned the Raider to origin. The paired Windows log shows repeated 10-second setup timeouts and rearming, so these attempts did not reach FIGHTSTG. VPS `101` WebSocket entries indicate accepted, long-lived sessions; the existing server log did not show individual relayed battle frames.

During this session UDP repeatedly fell back to TCP. TCP fallback movement and battle control shared one bounded client send queue, allowing movement to crowd out setup frames during congestion. Windows and Android now put TCP-fallback movement in a bounded drop-oldest queue and prioritize control frames. UDP remains the primary movement path; matchmaking and battle messages remain TCP. The Raider also ignores a different offer while its current offer/roster handshake is active, so a retry cannot erase the in-progress battle ID and roster state. Setup logs report local TCP queue rejection; server logs report whether offer/roster/READY was relayed or lacked a matched target, and Android logs why an offer was ignored.

Windows and Android client changes were built as 0.0.117. Windows package SHA-256: `d6483b3532b8c6034ed8a9a8d6dfce6f5ea49ff3396e603f3e6bc0ae5361efd2`; symbols: `4554448fb3a5f65c77fa9d37849efd701e4a072331d74e3e3bcdd45f975cf974`. Windows game, launcher, and updater are staged in `import-artifacts/windows/`. Android APKs are staged in `import-artifacts/android/`, package `com.al4xdev.dw2003`, versionCode 117. ARMv7 SHA-256: `810bb56c4d1efe6cfad62ea882a9133fbba3d5b397eb395654ffacbf6e82f18c`; ARM64: `f802b75e6777f94c66726d5568a9e2105d7b5ca0562b766ee48a4ae302b51d78`. Both APK signatures match 0.0.116 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so they install as updates.

Windows packaging checks and Android package/version/signature checks completed. No paired gameplay validation has run yet. The client queue-priority change keeps UDP as the primary movement transport and routes battle/control messages over TCP. Server relay diagnostic logging is source-only; no server build or deployment was done. Battle item command 3 still maps to a basic attack; synchronized item effects remain unimplemented.

## 2026-12-29 PvP battle crash, opponent model, and turn-wait indicator; client build 0.0.118

The Windows crash dump from battle `388193049` was symbolized with its matching 0.0.117 PDB. It faulted in `fightstg_rules_get_enemy_stats()` while reading a missing enemy record. The multiplayer lookup matched only the species captured in the opening roster, so a runtime form change could miss its roster member. The lookup now resolves the active remote FIGHTSTG slot first, then the original roster species; an unrecognized runtime form uses that member's synchronized stats and a valid fallback record. Enemy stat filling also has a null guard as a final crash fallback.

Source review found that PvP setup created opponent model slot `0x10` from the temporary bootstrap encounter before applying the received roster. PvP now initializes the roster first and creates the slot from the current remote combatant. At the Raider's event boundary, a received commit also reconciles the model slot to the remote member/form and marks it visible. The logs do not record rendered visibility, so paired gameplay still needs to confirm this resolves the reported invisible opponent.

When the peer owns the turn, before the first turn owner is known, during a reconnect pause, or while the Raider awaits a commit, the client shows `PLEASE WAIT` and locks local battle input. Input is restored when local ownership resumes. The existing FIGHTSTG delay queue still chooses the next side/member using current speed stats and modifiers/buffs on the Defender; its TCP turn frame communicates the chosen owner. This is not fixed Raider/Defender alternation, so faster or buffed Digimon can act sooner or more often. Field movement remains UDP. No VPS/server update or protocol change is needed.

Windows package and symbols are staged under `import-artifacts/windows/` (package SHA-256 `34e7bb89083cac03b273ad54eb6ec9c73cb5cdf840d56ea15275ec6687ff67ec`; symbols `af80165136125f12e3903bd52774da99ab606fcba0262dd0931c046d389a66bc`). Direct game, launcher, and updater are also updated there; previous direct 0.0.117 files are preserved in `archive-before-0.0.118/`. Android ARMv7/ARM64 APKs are in `import-artifacts/android/`, package `com.al4xdev.dw2003`, versionCode 118. Both signer SHA-256 values match 0.0.117 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so they update in place. APK SHA-256: ARMv7 `c726b84e55ad41277e9fa85454370e30853c84b73ac30b5f28ebfaad94756f74`; ARM64 `754b32330d0b3c5aae364fa45fa4b71a7a2f6c907e2813f29728e7478a84cc9f`. The Windows package and both Android ABI builds completed; metadata, ABI, and signer checks passed. No paired gameplay test has run. Manually verify both roles, opponent visibility through form/party changes, the wait indicator/input lock, buffed-speed turn order, and the Windows crash path.

## 2026-12-29 Responsive PvP wait indicator; client 0.0.119

`PLEASE WAIT` now anchors to the active game layer's visible rectangle and stays 12 logical pixels from its lower and right edges. The panel width follows the measured text width and clamps to the available view, so viewport changes do not push it past the screen. Other Raider notices keep their existing placement. Battle turn ownership/input locking and the UDP movement/TCP battle split are unchanged.

Windows 0.0.119 package/symbol SHA-256: `1d39e8bc3bb174007ebd8f94c366cfbf3e2007eccca0e79b65628e55bc416cd8` / `1dbd326bb4d9b8975c1a5d372a3174cf4ba7f027391960d6bc6dcd1eb9dadc7d`. Direct Windows files are in `import-artifacts/windows/`; previous direct .118 files are preserved in `archive-before-0.0.119/`. Android package `com.al4xdev.dw2003`, versionCode 119; both APK signer fingerprints match .118 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). ARMv7 SHA-256: `c9f5d9978bac67e5921082dcee886931e5ffd39505eb36e9931af989b872f048`; ARM64: `8b1e1eab7a9ae7a7d1da93e0d37cd9eff93c5721af5424be1f9cc129c6825466`. Windows package and Android metadata, ABI, and signer checks passed. Manually check the margin on both a narrow and a standard game viewport; no paired gameplay test was run.

## PvP opponent camera black-screen fix; client 0.0.120

The battle camera rotates between the local and opponent Digimon. FIGHTSTG expects an enemy-side camera record (type B), but a remote player's Digimon can have only a player-side record (type A). Reading the type A target array as type B uses the wrong offsets, which points the camera away from the arena and makes that camera shot black while the local Digimon shot still appears.

The PvP camera path now checks the opponent model record type. It keeps the player's actual opponent model and uses valid type B camera data from model 382 only when the opponent has no type B camera record. Both close-up presets and the default battle camera use this resolution. This changes only camera target data; the opponent model, battle actions, server protocol, and UDP movement remain unchanged. Windows and Android native builds completed. Paired in-game camera validation is still pending.

Windows 0.0.120 package and symbols are in `import-artifacts/windows/`: SHA-256 `190ba861251debe0ecc7a5576fde3077665cf0c36d5f4c61bc99149d8aefb2fb` and `089fddeffa68693a240ed7d32188429e844d431c34fac040dfb4b2d9eb362713`. The direct game executable SHA-256 is `5c8b020fd1c844a6af1884ad29b52fcf3fb12504489d4474470d72861ae33213`; prior direct files are preserved in `archive-before-0.0.120/`. Android APKs are in `import-artifacts/android/`, package `com.al4xdev.dw2003`, versionCode 120. Both ARMv7 and ARM64 APK signatures match 0.0.119 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`) for in-place updates. APK SHA-256: ARMv7 `233a349e129f6174b663ff36ba00a20ce752d7c6b7a20c3332af33d4cb2e3c52`; ARM64 `f5b2990d1b48c66e07ad33e7814da32e83e0f86633b2c3a25bd4024dd236bf04`. Package, ABI, version, signature, and ZIP integrity checks passed. Manual paired battle testing remains pending.

## PvP action barrier and commit acknowledgement; client 0.0.121

The report of a Raider hit and a Defender Mega Heal overlapping came from advancing the next FIGHTSTG event before the other client had applied the prior action's runtime commit. After every action, the Defender now sends the resulting state and waits for the Raider's `raid.battle.commit.ack`. The Raider sends that acknowledgement only after applying the committed HP/MP, statuses, forms, and active party members. Both clients show `PLEASE WAIT` and lock all battle input while the current action is being committed or the next turn is not ready. The Defender cannot dequeue the next action before the acknowledgement, so a heal or attack cannot run on top of an unseen result.

Turn order still comes from the existing FIGHTSTG speed queue, including stats and buffs. The barrier applies after each action without forcing role alternation, so a side can still receive consecutive 2–3 turns when the queue selects it. The server already relays `raid.*` messages; no server/VPS update or UDP movement change is needed. Both clients must be updated together because older clients do not send commit acknowledgements.

Windows 0.0.121 package/symbol SHA-256: `3b3e29317addf6f1708177e796cbcdacf0b90b59494321bf012655e863df48ce` / `e274861e8658604ed99ac3b021d3398d56a7efd4470d638dd128bda1a25b487b`. Direct game EXE SHA-256: `4a66396883994c17e201a9a706216a51cc157eff70ee75f0ad657f15c10f2a87`; prior direct Windows files are preserved in `archive-before-0.0.121/`. Android APKs are in `import-artifacts/android/`, package `com.al4xdev.dw2003`, versionCode 121. Both signer fingerprints match 0.0.120 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`). ARMv7 SHA-256: `504a7dff0d5b12b1a8b128020e5bff79f4fcc05e0bd64c1618341b63a7691c29`; ARM64: `49ddfca9e1be27a430bc88cc259b3514ef77cd103f73a7f83c0f7d3e111a829d`. Windows and Android client builds and package/version/ABI/signature/checksum checks passed. Manual two-client gameplay validation remains pending; exercise Raider hit → commit on Defender, Defender Mega Heal → commit on Raider, and consecutive turns from speed buffs.

## PvP action UI and PLEASE WAIT are mutually exclusive; client 0.0.122

The screenshot showed that a TECH menu could remain open at the same time as `PLEASE WAIT`; Windows reported the same behavior. Input locking alone did not close the currently active menu. On every PvP client, when the local turn is not available the battle command controller now ends the command, TECH/ITEM, and other submenu child objects, cuts the sheet/INFO presentation, and resets the command UI. It opens a fresh action menu only after the local turn becomes available. The player therefore waits with only `PLEASE WAIT` visible, then gets the action menu with the wait notice removed. Turn ownership still follows the game's speed/stat/buff calculation and the commit-ACK barrier, including consecutive turns. This is shared native UI logic for Windows and Android; it does not change the server, TCP battle flow, or UDP movement.

Windows game EXE SHA-256: `24d0fac20e50de894b3a1277117f13a2c740cef581936aa9b1a82e34f6432a5c`; package ZIP: `09c09068dbdf68cb1b4cfd6874c6d300529caf03b4019b6c55e52367bb456cb3`; symbols ZIP: `62852d65c561f5189369f1bb7dd09cfedab93b604d85fda43f96cdb611b37614`. Android `com.al4xdev.dw2003` versionCode 122 ARMv7 and ARM64 APK hashes are `f0c3d0c1d4a33d9e8e49e5b3dd08b3d495b16a6792cfd2b6aea5aec4048b8a71` and `d1d4dd4100de0928bc06c2a840a8c9bf2ee019019fceb575d6cd22cd29ac8007`; both are signed with the same certificate as 0.0.121 and update it in place. Direct Windows files from the previous version are kept under `import-artifacts/windows/archive-before-0.0.122/`. Builds and package/signature/integrity checks passed. Manual paired validation remains: verify no menu overlaps `PLEASE WAIT` on both Windows and Android, then verify the action menu returns when the local turn arrives. No VPS update is required.


## Single-side PLEASE WAIT indicator during PvP actions; client 0.0.123

The Android log for battle `1104141003` shows the Defender received `commit ACK turn=1`. The user clarified that both clients were already locked with `PLEASE WAIT` before force-closing Windows; therefore the later Windows crash/close report does not explain the original double-wait symptom. The previous wait UI was tied to the broad input-lock state, which is also active on the player whose action is resolving, so both sides could display the label during a connected action. The later Android `peer reconnect grace=60 seconds` is a separate event after the force close. Repeated UDP fallback records concern movement; battle control is TCP.

Separate input lock from the wait label. During a connected action/commit, only the client waiting for the opponent's turn displays `PLEASE WAIT`; the acting client sees its attack/technique animation without a duplicate wait label. Once the commit is applied and the authoritative turn queue assigns the local role, that client's command menu returns. The 0.0.122 menu cleanup prevents the banner and action menu from overlapping. Both clients may still show the label before the first turn or during reconnect suspension. Version 0.0.123 contains this UI change, but its normal connected-turn behavior still needs paired manual validation. The later force-close/reconnect event is separate; no speed, server, or UDP movement behavior changed.

Windows game EXE SHA-256: `1b767ac211a06c5df348f02833202fbb2dc6a135cc123f3c125fa38d03b0452e`; package ZIP: `8243f040402d6cdd8d21fee1d14f51f3f09006916802be10e5c893890340b8da`; symbols ZIP: `75ae3c9575b829f29adae170092316829eb15bdd373d9e8253071507ef80be9e`. Android `com.al4xdev.dw2003` versionCode 123 ARMv7/ARM64 APK hashes: `a1983892156b3528ba9fd5d3a1be3ffd71dc8660ae6699d95114e5d23e0bdfa0` and `af83c84fd48e4c157654d3610924dd0ebb0c48b5b9981018559269cdeef552c1`; both match the previous release's signing certificate and install in place. Paired manual validation remains pending for both role directions. No VPS update is required.

## 2026-12-29 PvP authoritative turn receipt fix; client 0.0.124

Android log `dw3-logs-20261229-230524.zip` and the Windows log both contain battle `1649462025`. The Android Defender selected `turn=1 owner=defender`, sent a Defender command and its commit, and then received a Raider command for the same turn. Windows had received the authoritative Defender TURN, but kept its initial Raider owner until its local event queue consumed the pending turn. In that gap it left the Raider command menu open and sent a second command for `turn=1`. After this mismatch both clients waited and the log showed no next turn before the user force-closed Windows.

On TURN receipt the Raider now updates the authoritative owner immediately, locks input while the event remains pending, and only allows command submission after that event is consumed. Incoming commands are also checked against the current turn owner, so a client cannot inject an action for the opponent's turn. The Defender's existing FIGHTSTG speed queue still controls ownership and may assign multiple consecutive turns to one player. The remote player's `PLEASE WAIT` remains visible while those actions and their commits are applied; it clears only after a later TURN assigns that client ownership, when its command menu can open.

The commit/ACK barrier remains in place for each action, keeping the remote animation and state application ahead of the next menu. This changes client turn handling only: field movement remains UDP, battle control remains TCP, and no VPS update is needed.

Windows game EXE/PDB SHA-256: `bab4564aa6513dfef11a429dc3e1d00ebffc0b96e3dd70cc08d81cc08a12cae9` / `1bb679c312078de45f0926cb5edf215127b44e0a194811e654c3430814f51706`. Windows package/symbol ZIP SHA-256: `797991720cefa8f3ab510bfecd047ba2d3c650b053e795d01ffb5a2d433ba03a` / `110d034aaba4d969584ef5310d6a587d735e2c45f209c8160530c8896d1e796c`.

Android `com.al4xdev.dw2003` versionCode 124 ARMv7/ARM64 APK SHA-256: `11a5d68fc22226dcfb258925c23875623689b6100a4ec81633e7a5bd1225fa6c` / `0033a78c844d89831985c06f34e30643c45fed88dae7e69bd7c6ebb19294a408`. Both APKs use the same signing certificate as 0.0.123 and install in place. Windows and both Android ABI builds completed. APK package/version/signature, Windows ZIP integrity, and embedded EXE/PDB hashes were verified. Paired gameplay validation remains pending; test both role directions and consecutive turns caused by speed/buffs. Superseded 0.0.123 packages were removed, and no VPS update is required.

## 2026-12-29 PvP full action animation and barrier wait; client 0.0.125

The newest Android ZIP and Windows log contain battle `551962126`. Android was the Defender and selected turn 1, then sent Inferno (`command=4`, skill `arg=144`) and runtime commit sequence 6. The Android settings had `mods.battle_animations.enabled=true`; its log explicitly says the 131-word multi-hit script was cut and only target reaction 2 played. This is the configured animation-skip mod, not evidence of a frame-timing fault. During this session the Defender's own wait banner was hidden while it owned the action, leaving its command area blank after its menu closed.

Windows Raider received the Defender turn, Inferno command, and runtime commit. The supplied Windows log contains no `applied runtime commit` or `sent commit ACK` for that action; Android likewise has no received ACK before `battle paused; peer reconnect grace=60 seconds`. This establishes that the commit barrier did not finish in the captured logs, but it does not prove the animation skip caused the missing ACK. The user clarified that Windows crash reports in these sessions are manual force closes; do not treat them as spontaneous crashes or as the cause of the earlier wait symptom.

Client 0.0.125 bypasses the animation-skip mod during PvP, preserving full attack/technique animations on both peers while retaining the setting for offline battles. The active player sees the full animation without an overlapping wait banner; after the action reaches the commit/ACK barrier, that client shows `PLEASE WAIT` instead of a blank command area. The opponent's wait remains until turn ownership changes. Movement stays UDP, battle control stays TCP, and no server change is indicated.

Windows and both Android ABI builds completed. Android `com.al4xdev.dw2003`, versionCode 125, uses the same signer as .124 and updates in place. APK SHA-256 ARMv7/ARM64: `b90fc85f509430d6eaad8d4e14e42f7d48a6b5f778b5ab0bc48c5c15710d22ce` / `6d497f24ef56d63859842f3d5a3ac6e77a46e7a8f75fe86d245874250113bd3e`. Windows game EXE/PDB: `ef69df0600e6c98fc22c435e7cc6b660822782296fd92d6106585df9467b7eb7` / `a6bd8f3e10a7087b9efad17bb76eb2bf8ca2ba366f122a1a70339f36119eccc8`; package/symbol ZIP: `dc10e52c030a9c31a038be245e54c58d2555b291826288b845a3d196b7e70446` / `63df516408630f61775b033cff6d73d48e8f3cc43becb6fbc44f26ef44791df2`. APK package/version/signature/ABI, Windows ZIP contents, embedded EXE/PDB hashes, and manifests passed checks. Paired manual gameplay validation remains pending. Superseded .124 APKs and Windows packages were removed. No VPS update is required.

## 2026-12-29 PvP first-turn event handoff; client 0.0.126

The active Windows Raider log for battle `2621354564` shows the client stayed running and received the Android Defender's TURN, COMMAND, and runtime COMMIT frames. It never logged `accepted turn`, commit application, or a commit ACK; this session was not a force close or a server disconnect. The Raider had already consumed its provisional first party-turn event and left the command-menu handler waiting for local input. The multiplayer event gate then returned without resetting WFIGHTMN's scheduler step, so the stale party event could be revisited while the queued authoritative turn was never consumed. This left the Raider without Inferno's animation and left both sides at the commit/wait barrier.

Client 0.0.126 closes that provisional command phase and yields the party-turn handler back to the event scheduler while PvP ownership is pending. When the TCP TURN frame arrives, the scheduler consumes the next normal FIGHTSTG speed event and maps it to the authoritative role/member; the Raider then receives the command, plays the action animation, applies the runtime commit, and sends its ACK. Turn order and consecutive turns still come from the normal speed/stat/buff queue. The commit barrier remains. No movement code, UDP traffic, server protocol, or VPS deployment changed.

Windows package/symbol ZIP SHA-256: `31802dd0544c26e9f83aa9654bdd1b56f0e77d860b304b3374cbf65a28db5a83` / `190e59dd605739fc7dbc57d557b26f785388cf6a613ab9e6c01c1568dd483dab`. Both APKs are `com.al4xdev.dw2003`, versionCode 126, and use the same signing certificate as 0.0.125. ARMv7 SHA-256: `0afb37840da445bad1c41e7d832e2395cc495afa11fcbf6848f13ff5cfd10190`; ARM64: `d8f4c7d46fa25ed691d12b0e6a13a608b867978092d969926651c3935bf8f847`. Windows package integrity, Android version/package/ABI/signature, and `git diff --check` passed. Windows 0.0.126 is staged as a separate package; the direct `dw2003.exe` remains 0.0.125 while the user's current Windows client is open. Paired gameplay verification is still needed for Defender Inferno and both role directions. No VPS update is required.

## 2026-12-30 Retest build identification

The next Windows session produced battle `3752344116` and repeated the receive-without-accept/commit-ACK pattern. A live process query showed PID 39952 was running `import-artifacts/windows/dw2003.exe`, ProductVersion `0.0.125`, SHA-256 `ef69df0600e6c98fc22c435e7cc6b660822782296fd92d6106585df9467b7eb7`. Therefore this report does not yet validate or disprove the 0.0.126 scheduler handoff fix. The running client was left open. The 0.0.126 package is extracted separately under `import-artifacts/windows/client-0.0.126/dw2003-0.0.126-windows-x86_64/`; its EXE reports ProductVersion `0.0.126`. No additional code change is justified until paired testing uses the 0.0.126 Windows launcher/game and matching 0.0.126 Android APK.

## 2026-12-30 PvP knockout forced-switch handoff; client 0.0.127

The Defender's active Digimon could enter the mandatory switch menu after a knockout and stay there, while the other client had neither a wait indicator nor its next action menu. The forced-switch path bypassed the ordinary turn command exchange: the KO'd side was still treated as waiting for turn ownership, and the peer independently selected its first living member. This could leave the two FIGHTSTG event queues on different active members/forms.

When a local member is knocked out, its mandatory replacement menu now stays interactive regardless of normal turn ownership. The selected party slot and form are sent over the existing TCP battle channel as a forced-switch command. The peer shows `PLEASE WAIT` and holds the knockout event until that choice arrives, then plays the entrance for the selected form. After the entrance, Defender sends the normal authoritative runtime commit; it includes current slot/form and each member's HP/MP/status/modifiers. Raider applies the snapshot and ACKs before the next event/turn can proceed. Ordinary speed/stat/buff turn selection is unchanged. HP bars read the committed member HP and active slot. The current protocol does not maintain a separate cumulative `total damage dealt` counter; the synchronized result is the actual HP change.

This is client-only. Movement remains UDP, battle traffic remains TCP, and no VPS/server update is needed. Manual paired gameplay validation is still pending; test a KO and replacement in both role directions, and confirm the peer waits through the replacement entrance before its next command appears.

Windows 0.0.127 package/symbol ZIP SHA-256: `53b1a649eb4bdeee8d34ffe2391e72595538ab462738fa219747afe666fd0c51` / `203e7382ea23658c69d511a7b3661a99572b22ff66c4854d779bae62a65f2d03`. The package is extracted under `import-artifacts/windows/client-0.0.127/dw2003-0.0.127-windows-x86_64/`; the direct Windows executable and currently running client were left untouched.

Android APKs are `com.al4xdev.dw2003`, versionCode 127, and use the same signing certificate as 0.0.126, so they update in place. ARMv7 SHA-256: `730b707844f7020d7b81c6946bc5fbc0a30cdd9076aa6a18dd497ca213995bfd`; ARM64: `fd8eb9ef4f173b49dcdc8155508a1f7c2000dec2ab92f127711f6696ab024d7e`. Both ABI builds completed in Docker; Gradle reported `BUILD SUCCESSFUL` with compiler warnings. Windows package, Android package/version/ABI/signature, and artifact SHA-256 checks passed. No tests or live two-client play were run.

## 2026-12-30 PvP instant-KO forced-switch recovery; client 0.0.128

The forced-switch protocol in 0.0.127 waited for the receiver's local FIGHTSTG KO event before it could consume the selected replacement. A Paladin Mode instant-death result can diverge between clients' local prediction/RNG, leaving the packet pending with both clients locked at `PLEASE WAIT`. The receiver now accepts the authoritative fallen party slot even when its predicted current slot differs. At the next main-thread event boundary it checks for the corresponding remote KO event; if none exists, it marks that remote member at 0 HP and queues the KO event so the incoming replacement selection is consumed and animated. The mandatory switch also clears any stale queued normal action. A turn-ID rejection now logs both received and local IDs for the next retest.

The existing Defender runtime commit sends each party member's HP/MP, status bitfield, modifiers, and stored paralysis/sleep/confusion power values, then the Raider applies and ACKs that state. Poison power and ailment event timers/queue entries are not fully serialized, so ailment timing can still diverge; the forced switch no longer relies on the clients independently reproducing the KO event. Manual test the Paladin Mode instant death with Defender and Raider as the KO target, and confirm the chosen replacement, entrance, HP bar, and next command handoff.

This change is client-only. Field movement remains UDP; battle commands and runtime commits remain TCP. No VPS/server update is needed. Windows game EXE/PDB SHA-256: `2fa2bec345f4b0fbc0bfefe2aba348be6e9ebd9e559965b75814fdbc4e5127d8` / `6857b21ed0a1bfc9a354a551688cd9cfb2245979f9659a545609d41f01408f79`. Windows package/symbol ZIP SHA-256: `19b8c78a8e9a35d8c3db273a89076d8eceb8c2ff433d3a97a220f9810d039068` / `4b6c55d00d2b7cc6bcc0d0eb16fc45509974a88d2c2069a0edcb0fb189e042e7`.

Android `com.al4xdev.dw2003`, versionCode 128, same signer as 0.0.127: ARMv7/ARM64 SHA-256 `f7b3b226aeb03d0f20ac0fe12f4695177b42e02104bf023c86f4aa0e8b4bef36` / `a01209bfc2916890071804deaab4ed793ebdea38c6d463bb712aaa08a6a8dd0c`. Docker builds completed for both ABIs. Package/version/ABI/signer, ZIP integrity, manifest checks, and `git diff --check` passed; Android compilation printed existing project warnings. Live two-client gameplay has not yet been verified, and the running direct Windows client was not replaced.

## 2026-12-30 PvP authoritative HP/KO reconciliation; Windows client 0.0.129

The Soul Plunder report showed one peer treating a Digimon as defeated while the other still showed it alive. The Raider received Defender runtime commits but only applied a commit after its own local event queue marked the turn dirty. If local RNG/event prediction differed, the commit could remain pending while Raider kept its predicted HP and KO event. Raider now blocks event progression for every received Defender commit, applies the full party snapshot before the next event, discards predicted KO events that conflict with committed active-member/HP state, and queues any missing authoritative KO event when the committed active member is at 0 HP. This also feeds the existing forced-replacement flow, so KO and survival follow the same committed state on both peers.

The runtime commit includes each party member's HP/MP, active slots/forms, status bits, modifiers, and stored paralysis/sleep/confusion powers. Ailment event timers and queues are still not serialized, so exact ailment timing may diverge; this fix makes HP and KO outcomes authoritative. Field movement remains UDP, battle actions/commits remain TCP, and no server/VPS update is needed.

Windows 0.0.129 package/symbol ZIP SHA-256: `72d4579cb8ce200de6d82617a5b815b85217ab995b6b49dbf04d78dd50b63621` / `55461934803b8a4d273becbf58bf575e3d9857c3cbe65cefa1b02f11063450b3`. Both Windows test clients should use `import-artifacts/windows/client-0.0.129/dw2003-0.0.129-windows-x86_64/dw2003-launcher.exe`. Package integrity/checksum checks passed. Android remains at 0.0.128; no 0.0.129 APK was staged for this Windows-first test. Existing running clients and direct Windows files were not replaced. Manual paired validation remains: use Soul Plunder/Paladin Mode to cause an instant KO and verify both HP displays, KO/replacement flow, PLEASE WAIT/menu transition, and battle result. No two-client gameplay test has yet been run.

## 2026-12-30 Multiplayer exit/disconnect entity cleanup; client/server 0.0.130

Cross-check found a field cleanup gap: when the client received `transport.disconnected`, it stopped multiplayer but left the Raider-side Defender proxy pointer and sprite in the current FIELDSTG heap. PvP disconnects followed the existing 60-second resume grace and froze the battle while leaving the remote fighter visible. Field disconnect cleanup now removes the local player-controlled Raider and notice when they belong to the current heap, removes the remote Defender proxy, restores the local avatar's original controls, and clears stale pose/input histories. PvP disconnect removes the opponent model in slot `0x10` and forgets stale field-heap pointers without dereferencing them. A successful reconnect recreates the model from retained battle state; otherwise the existing grace timeout ends the battle. The peer's closed WebSocket is disposed and the server unbinds both UDP endpoints during the grace period.

Windows and Android transports now send `raid.heartbeat` every 3 seconds, with heartbeat frames filtered out before they can fill gameplay queues. The server ends its receive loop if outbound heartbeats fail and disconnects a silent session after a 12-second receive deadline. Android explicitly stops transport workers on Activity teardown and after the in-process game exits; force-stopped processes are detected by the server's heartbeat deadline. The 60-second reconnect grace remains unchanged.

Windows .130 package and symbol ZIP SHA-256: `31ab15a55bd2b581a626ce3386e41120bb46a47ebfe2501ed902a30c1823e63a` / `aeb74701acf6f5ab6340a31783e9df2b775327ce2975b398eb09e41ec4a57d0e`. Launcher path: `import-artifacts/windows/client-0.0.130/dw2003-0.0.130-windows-x86_64/dw2003-launcher.exe`. Windows native build/package checks succeeded. The .NET 10 server build succeeded in Docker with 0 warnings/errors. Android source was updated but no APK was built/staged in this iteration; Android remains 0.0.128 as requested for Windows-first testing. The new server timeout must not be deployed until clients on Android are also updated to .130, since .128 does not send text heartbeats. No VPS deployment or push was made. Manual two-client test remains: force-close each role in the field and during PvP, check proxy/model removal and clean matchmaking, then reconnect within 60 seconds and confirm the battle model returns.

## 2026-12-30 PvP forced-switch commit barrier; Windows client 0.0.131

The Windows session log shows Soul Plunder causing a KO, the Defender sending a forced replacement, and both clients entering `PLEASE WAIT`. The Raider received and applied the Defender's runtime commit, then queued the authoritative KO event. The next turn was assigned to the Raider. The code path re-armed `waiting_for_forced_switch_commit` when Raider consumed the queued replacement, even though the replacement commit had already cleared that wait. No second commit follows the entrance animation, leaving Raider blocked while Defender waits for Raider's turn. The later reconnect-grace lines follow the Windows force-close noted by the user and are not the cause of this handoff bug.

The Raider now starts waiting for the Defender commit as soon as it receives a forced-switch packet, before processing the KO event. Applying the commit clears the wait; consuming the switch no longer arms a second commit wait. Normal KOs and instant-death KOs use the same forced-replacement path. This is client-only: battle traffic stays TCP, field movement stays UDP, and no server/VPS update is needed.

Windows 0.0.131 was built in Docker and staged at `import-artifacts/windows/client-0.0.131/dw2003-0.0.131-windows-x86_64/`. Launcher: `import-artifacts/windows/client-0.0.131/dw2003-0.0.131-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `4903800e17bb113e3ac113df6553c42a3cc1e900c9aed78e4cde26d2c2ca9f01` / `9ece9a690d280b244c6b00a8003b5c9d4acf67fab8bcdbeac8e03db64cffcde9`; game EXE SHA-256: `dc3eb598a18da7ad67d086ecca3e851dd179a34a181281f7a646b9ce4df482a2`. Package and ZIP integrity checks passed. No Android .131 APK was built or staged; Android remains .128 as requested for Windows-first manual testing. Retest both role directions with a normal KO and Soul Plunder, confirm the replacement entrance finishes, then the active side gets the command menu and the other side remains waiting.

## 2026-12-30 PvP final knockout handoff and roster result; Windows client 0.0.132

The latest two-client Windows log shows the second Soul Plunder was sent by Defender (turn 6, sequence 19) and received by Raider. Defender then sent the runtime HP commit (sequence 20); Raider applied it, queued the authoritative KO for its active member, and the commit ACK exchange completed. The stall happened after the final KO message, before either client completed the exhausted-roster result flow. This log does not show a lost Soul Plunder packet or a transport disconnect causing the initial stall.

KO resolution previously unlocked input only when the local side's active Digimon was KO'd. The winning Defender's local event is a KO on its remote opponent, so PLEASE WAIT could still mask the input needed to finish the KO message and reach the result branch. KO resolution now temporarily unlocks message/switch/result input when either active battle side is KO'd. Once no living reserve remains, WFIGHTMN records side 0 as the loser or side 1 as the winner. The Defender publishes that resolved result immediately; Raider logs and applies the received winner result. New logs identify roster exhaustion and result resolution/send/receipt. KO and result animations still use the normal event flow.

This is client-only. Battle commands, commits, and results stay on TCP; field movement stays on UDP. No VPS update is needed. Windows 0.0.132 was built in Docker and staged at `import-artifacts/windows/client-0.0.132/dw2003-0.0.132-windows-x86_64/`. Package/symbol ZIP SHA-256: `9ec35a4d553c8a9a6577cccf8aee4f0dbffac22c61943b538cb3bc15530cc245` / `3f253b30f8c97cf82f162db553a7b09fc4460e44781c5399a83c08c66cac6983`; game EXE SHA-256: `1cdc489d552172a165d83919170aab37c75cc5688eae7091cf1dd3821714645f`. ZIP integrity and package executable checks passed. Android remains at .128; no Android package was built. No `dw2003` or launcher process was running when checked, and no client was stopped or replaced. Paired manual verification remains: repeat Soul Plunder until one side's full roster is KO'd, confirm both clients leave PLEASE WAIT, show the matching winner/loser flow, and return to field.

## 2026-12-30 PvP DV Plug Last Stand and terminal-result authority; Windows client 0.0.133

The .132 paired log identifies the 1 HP survivor as `last-stand DV Plug`: it restored the local Digimon in Rookie form, with 1 HP/MP and a full Blast gauge. That effect consumed local inventory and changed local party state, but had no PvP frame or Defender runtime commit for the revive. The peers could therefore resolve opposite roster outcomes. The log also shows Raider locally resolving a predicted exhausted roster and returning before a Defender `battle.result` was received.

While the multiplayer PvP battle engine is active, DV Plug Last Stand is now skipped on both roles. This deliberately avoids a one-client-only revive until the effect has a dedicated synchronized event; single-player battles retain the passive. PvP terminal flow is also authority-gated: Defender resolves/publishes the result, Raider waits with `PLEASE WAIT` and uses the received winner before ending or returning to its origin. No Raider-side predicted roster state can end the PvP battle by itself.

Cross-check of PvP command handling: attack, techniques, forms, member switches, and team techniques use the TCP command/commit path; unsupported item, escape, Blast, and other commands are mapped to a basic attack instead of executing locally. Runtime commits continue to carry HP/MP, active forms, status bits, modifiers, and related member state. Status-effect timers and the full FIGHTSTG event queue are still locally scheduled and are not serialized; this build does not claim identical timer timing. No server change is required; movement remains UDP.

Windows 0.0.133 was built in Docker and staged at `import-artifacts/windows/client-0.0.133/dw2003-0.0.133-windows-x86_64/`. Package/symbol ZIP SHA-256: `065ec48caf76ced6bd49b45030a8f69fa4165c3e2c882f0bdea7f32bdcde3134` / `f12bc55c8967c66ce8f99fec19866008d68238fe6fffb0f4536a8e74858855e7`; game EXE SHA-256: `044e5f6a18f79c7ceb3d9d559146e6edfca00e7e6d2780d053d702577dea0f0e`. ZIP integrity checks passed. Android remains .128; no Android build was made. Paired gameplay verification is pending: exhaust either roster with DV Plug present and confirm no local 1 HP revive occurs, Defender result reaches Raider, and single-player DV Plug Last Stand still works.

## 2026-12-30 PvP item lock and KO regen guard; Windows client 0.0.134

PvP item actions are now disabled in both command-menu paths, and the selected item entry is unavailable. If an older peer still submits an item command, the Defender converts it to a safe basic attack before resolving it, so no inventory is consumed and no one-sided item effect runs. Single-player item use is unchanged. PvP passive regen also checks authoritative HP before resuming and again before applying a heal; a pending regen event cannot revive a member already committed at 0 HP. Soul Plunder's hit/instant-KO chance remains governed by its existing stats and resistance; successful KO state continues through the authoritative HP/KO commit path.

Windows 0.0.134 was built in Docker and staged at `import-artifacts/windows/client-0.0.134/dw2003-0.0.134-windows-x86_64/`. Launcher: `import-artifacts/windows/client-0.0.134/dw2003-0.0.134-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `606693bff9f5feea5b41abaadfd5b1bb9821ffcf482609a37419cab2405fed7f` / `08f7712ac4aacd55d60b5693a44240be4dd2dee5a5e03ab51049ba46b097e8de`; game EXE SHA-256: `63d0c1dbc632f274652fc587913f7ef655c14aacc10ce123447311c1908f259a`. Windows package executable checks and both ZIP integrity checks passed. Android remains .128; no APK was built. No server or movement transport change was included. Manual PvP checks remain: confirm item menu cannot be opened/used on either role, old item commands do not consume inventory, and Soul Plunder KO is not undone by regen. No paired gameplay test was run during this build.

## 2026-12-30 Defender PvP defeat title prompt; Windows client 0.0.135

A Defender that loses a PvP battle transitions to map `0xE00`, which enters the title root and the `stdwtitl_menu_update` Start prompt. The .135 change added confirm for one mapped face bit, but some layouts report A through another face bit; .142 broadens the actual title prompt to all face buttons. The .140 `stdwtitl_picture_update` change applies to a separate picture-screen path (map IDs with low byte 13), not the normal `0xE00` title root.

Windows 0.0.135 was built in Docker and staged at `import-artifacts/windows/client-0.0.135/dw2003-0.0.135-windows-x86_64/`. Launcher: `import-artifacts/windows/client-0.0.135/dw2003-0.0.135-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `3e42eb6d803009ecfa7af22c56ee042a27a2d294934ada3ff545bfcf914c6668` / `1c700b2b25344a1a224cbc71bb56a0a9013cc74c2f64626e36aef75d12f70db0`; game EXE SHA-256: `35f36dc5d99192fe252873f3127138d58048de4c3abf62c8acfd86470f55b923`. Package executable checks and ZIP integrity passed. No gameplay test was run. Android was not rebuilt.

## 2026-12-30 Hard Mode Bk Kimeramon debug slot; Windows client 0.0.136

The O-key Windows PvP debug party injection now supports Hard Mode's two-member saved roster. When armed with at least two real party members, it appends Bk Kimeramon into the third temporary battle slot and sends a three-member battle roster. The saved two-member roster is not expanded or overwritten; result/EXP processing skips the injected slot. With a normal three-member roster, it still replaces only the temporary battle slot 3. Windows 0.0.136 was built in Docker at `import-artifacts/windows/client-0.0.136/dw2003-0.0.136-windows-x86_64/`; use its `dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `48f0605de927a9bcd264c12a1959bde4a05d5579e3b6c3887225e8fad36a7d33` / `7f3637d9057a93c3a99087650dba3ac3570450ba8b653e3d5eedd455cdefaaee`; game EXE SHA-256: `c5b91e9aa82e91842544f62781af36e11a97a9395a37b14065a8a0c4a71281b8`. Package checks and ZIP integrity passed. No gameplay test was run; verify O before field contact and confirm the two saved Digimon remain intact after battle. This .136 change is local and has not been pushed.

## 2026-12-30 PvP passive gear synchronization and animation barrier; client 0.0.137

The battle roster now carries each member's six equipment IDs. Both peers apply the same gear bonuses and proc values to their local simulation, and PvP random rolls plus event-delay/tie ordering are deterministic. This synchronizes gear-based counter chance/damage and passive regeneration setup. The roster fields are additive to protocol v2, so the relay server and VPS do not need an update; both players need client .137 for matching equipment behavior.

Counter is part of the current attack event's nested action animation. The existing action commit/ACK barrier is reached only after that action handler, including its counter animation, finishes, so the next event or turn stays blocked until the peer has completed the action and acknowledged its resulting state. Auto-heal regeneration uses separate FIGHTSTG events: both clients finish the regen handler/animation first; Defender then sends the updated runtime snapshot and waits for Raider's ACK, while Raider waits for that snapshot after its own regen animation. This prevents the following action/turn from opening while either passive animation is still running. PvE behavior is unchanged. Movement remains UDP; PvP battle commands and commits remain TCP.

The Windows O-key Bk Kimeramon debug action now replaces temporary party slot 2 instead of adding a third member. With Hard Mode's two saved Digimon it works without changing roster size; the saved party and its records are untouched. Windows .137 is staged under `import-artifacts/windows/client-0.0.137/dw2003-0.0.137-windows-x86_64/`; launcher: `dw2003-launcher.exe`. Windows package/symbol ZIP SHA-256: `e781c99aca6ac63a9e9f872ee7839094479115cece6c6f490a98901932bd10d3` / `c4ca9a756d4d8faf9d4c7ab94c9ac69c3081ec1af0e7139f6180fdf3b2adfe52`.

Android APKs are `com.al4xdev.dw2003`, versionCode 137 (`0.0.137`), signed with the same certificate as .128 and install as updates. ARMv7 SHA-256: `ffd14e519e268e61d2e8729b92de83944ebbe8397721e3ef04e36ad6cca8a95b`; ARM64: `98152fc99f3886d2d644db806de2db548103215c3ee06584b8aafeb6850677f3`. APKs and Windows packages were built in Docker; Android package/version/ABI/signature, SHA-256 files, and Windows ZIP integrity checks passed. No paired gameplay test was run, so manually test counter and auto-heal in both role directions and verify PLEASE WAIT remains until each passive animation finishes. This build is local and has not been pushed; no server/VPS deployment is required.

## 2026-12-30 PvP passive event commit ordering and Raider gear procs; Windows client 0.0.138

Follow-up to the .137 passive gear check: the Defender could send/apply the HP snapshot before the peer had finished its matching Recover Crest (type-6) animation. Commit frames now identify the passive event's role, party slot, serial, and exact heal amount. Raider waits for that matching animation, applies the authoritative runtime snapshot afterward, then ACKs; Defender already waits for the ACK before opening the next event/turn. A zero heal is represented too, so a KO/full-HP cancellation still converges on the authoritative state without fabricating HP. This keeps the HP bar and command handoff behind the same animation barrier.

PvP now also runs player equipment procs for the simulated Raider side, including multi-hit, status/drain/KO/critical procs. Counter Crest is evaluated alongside a weapon proc in PvP instead of being suppressed by the first proc found. The existing shared random-roll path and resulting runtime commits determine the same counter chance, damage, and HP on each client. Gear-based stats and MP-cost effects continue to come from the exchanged equipment IDs. Single-player proc precedence remains unchanged. No relay/server or movement transport change: battle remains TCP and movement remains UDP.

Windows .138 was built in Docker and staged at `import-artifacts/windows/client-0.0.138/dw2003-0.0.138-windows-x86_64/`. Launcher: `import-artifacts/windows/client-0.0.138/dw2003-0.0.138-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `38ea45588cfdd6ec1b6a8f5b87edfd0709012884cb1ac171a176c62245d813d6` / `f680f337d50f871baa9e3a8f3d4a5e87e0879f454c4a769fefcb365aba2eaf17`; game EXE: `c9d4cec843d7127dc32ab64e837067147088c036bc14639d9f1089bbfae7738c`. Package checks and both ZIP integrity checks passed. Android source contains the shared logic changes, but no Android build was run by request; APKs remain .137. Use two .138 Windows clients for the first manual check. For cross-platform manual checks, build and install the matching Android client later so both peers understand the passive event commit metadata. No paired gameplay test, push, or VPS deployment was done.

## 2026-12-30 Recover Crest event ownership and roster handshake; Windows client 0.0.139

The Windows `game.log` is cumulative. Its latest launch markers show `0.0.137` and `0.9.7-64-gb76f5ad-dirty`, not the packaged .138 build. In the latest failed setup, Raider slot 2 sent Bk Kimeramon (species 237 plus the explicit debug marker); the peer rejected that roster and both sides waited out the 10-second setup timeout. The next contact used the normal roster and both READY messages led directly to battle start. This accounts for the visible delay in that log. The known Bk debug marker is now accepted as that exact temporary member; genuinely unsupported rosters send a setup abort instead of waiting through the timeout. Successful/canceled setup logs now include elapsed milliseconds.

The same Windows session's runtime commits report `passive=0`; it therefore does not demonstrate the .138 Recover Crest commit path. In PvP the Defender now exclusively schedules equipment regen; Raider waits for the authoritative role/member/context/serial/heal amount and runs that specific event. Gear regen and technique regen contexts are tracked separately, and Raider removes a forced gear event's local recurrence so the next tick also waits for the Defender. The peer applies the committed runtime snapshot and ACKs only after the event animation finishes. Battle remains TCP, movement UDP, and no relay/server update is required.

Windows .139 was built in Docker and staged at `import-artifacts/windows/client-0.0.139/dw2003-0.0.139-windows-x86_64/`. Launcher: `import-artifacts/windows/client-0.0.139/dw2003-0.0.139-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `4af460d6e9cee93d61c9b69ed8b99b29793f0f67fea4b5cfc12d736a67b7ca39` / `bed747e996952b9e59ff92fdf3f5ef135524e1c3b322b0cb85a98e9ff12cff35`; game EXE SHA-256: `e3ea5c8d09ac8cd1f84a8abaafd8ff35005653dffd1043f8cf600061f231867c`. Package checks and both ZIP integrity checks passed. Android was not built as requested; APKs remain .137. Use two .139 Windows clients for the next paired check. No gameplay test, push, or VPS deployment was done.

## 2026-12-30 Annihilated screen confirm input; Windows client 0.0.140

The .140 change added Start/confirm handling to `stdwtitl_picture_update`. Source review for .142 clarified that this picture handler is selected for title-map IDs whose low byte is 13 (for example `0xE0D`); map `0xE00` enters the regular title root and its `stdwtitl_menu_update` “Press Start” prompt. The earlier description that the `0xE00` screen itself used the picture handler was inaccurate. The title menu had confirm support from .135, but still only checked one face-button mapping; .142 broadens that actual prompt. PvP result routing remains in `wfightmn_battle_end`, which sends a defeated Defender to `0xE00` and calls `def_multiplayer_battle_finish()` to release the multiplayer input lock.

Windows .140 was built in Docker and staged at `import-artifacts/windows/client-0.0.140/dw2003-0.0.140-windows-x86_64/`. Launcher: `import-artifacts/windows/client-0.0.140/dw2003-0.0.140-windows-x86_64/dw2003-launcher.exe`. Package/symbol ZIP SHA-256: `03175e59407cd98a0664c9c585318372511b8b469c4228c6cd6b4fcfcd1a5686` / `4c682300f56977bead8303bae1684df21389789296b20c2a1a9d2efb240316ae`; game EXE SHA-256: `c40859d79fe7c53a88fefe4356b0e2bb53d7c82b7599c69646725ae5ecbc94c7`. ZIP integrity and package executable/version checks passed. No gameplay test was run; Android remains .137 and was not rebuilt. No server/VPS or UDP movement change. Retest a Defender PvP loss, press A on the Annihilated image, and confirm it reaches the title screen.

## 2026-12-30 Annihilated screen confirm; Android ARMv7 client 0.0.141

Built the shared Start/confirm input changes for Android 32-bit (`armeabi-v7a`) only. The previous note incorrectly assigned the `0xE00` title flow to the picture handler: `0xE00` enters the title root and `stdwtitl_menu_update`; the separate picture handler is for a map whose low byte is 13. In .141 the actual title prompt still accepted only one face-button mapping, so A could remain ineffective on layouts using another face bit. APK package ID is `com.al4xdev.dw2003`, versionCode 141, versionName `0.0.141`. Its signer SHA-256 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`) matches .137. APK: `import-artifacts/android/dw2003-0.0.141-android-armeabi-v7a.apk`; SHA-256 `70d16f155179065bca520724495169f3db87f80ee9cb9ebacbeca68953a96ada`. Docker build and package/version/ABI/signature checks passed. No gameplay test or server/VPS change.

## 2026-12-30 PvP HP display commit gate and Game Over confirm follow-up

The Defender/raider title transition is handled by `wfightmn_battle_end`: a Defender loss sets map `0xE00`, then `def_multiplayer_battle_finish()` unlocks the battle input callbacks. `0xE00` enters the title root, where the actual “Press Start” prompt is `stdwtitl_menu_update`; it now accepts Start or any face-button bit (12–15). The separate picture handler also accepts those buttons for picture screens. This addresses layouts where A is not reported through logical face bit 13.

The Defender remains the authority for the HP snapshot. The Raider still simulates the action locally for animation; that prediction could move its visible HP bars/numeric HP before the Defender's post-action commit arrived, then jump to the committed value (including a passive heal). Raider HUD HP bars and the numeric HP readout are now held at the previous committed value from turn-event start until `multiplayer_battle_apply_commit()` applies the snapshot. This is presentation-only; combat simulation, event timing, and commit/ACK order are unchanged. Per-hit damage values are computed on both clients using the exchanged party/equipment data and the deterministic PvP random path; the commit supplies the final HP/status state. No separate damage-result payload was added. Verify Inferno's per-hit numbers match between clients and the Raider bar moves only after the action/passive commit.

Android ARMv7 (`armeabi-v7a`) 0.0.142 was built in Docker and staged at `import-artifacts/android/dw2003-0.0.142-android-armeabi-v7a.apk`. Package ID `com.al4xdev.dw2003`, versionCode 142, versionName `0.0.142`; signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches .141, so it installs as an update. APK SHA-256: `5f8fe0ce288df32f11f25ca5d5353bfb40e550f6c68b6eaf1fb69ccf105ba666`. Build, APK signature, package/version, and ARMv7 library checks passed. ARM64 was not rebuilt. Windows .142 is built and recorded below. No paired gameplay test, push, or server/VPS change; movement remains UDP and battle state remains TCP. Existing artifact deletions were preserved.

## 2026-12-30 Windows client 0.0.142

Built in Docker with `.ci-cd/windows/package_windows.sh --version 0.0.142 --jobs 8`. The package script verified the game, launcher, and updater as GUI executables with manifests and no non-Windows runtime imports. Both ZIPs passed integrity checks and their staged SHA-256 file verifies. Game EXE SHA-256: `0110954ad768cb03516119ac635497d6fde86b453f793b7260a3fbe3136bec07`. Package ZIP: `import-artifacts/windows/dw2003-0.0.142-windows-x86_64.zip`, SHA-256 `b24b6da84b39ea2d5872a75b9be5ef2b2e7951ad0825373f151db597a46fd12b`; symbols ZIP: `import-artifacts/windows/dw2003-0.0.142-windows-x86_64-symbols.zip`, SHA-256 `d1287e0da49281b24f5ef7323fb8d979ae072a11adb01220d59238aa1cf1a6ad`. Extracted client folder: `import-artifacts/windows/client-0.0.142/dw2003-0.0.142-windows-x86_64/`; use `dw2003-launcher.exe` there. Windows package/game version strings are 0.0.142. No Wine or paired gameplay test, push, or server/VPS change was performed. Existing direct Windows executables and prior artifact deletions were left untouched.

## 2026-12-30 PvP ailment event synchronization; Windows and Android 0.0.143

PvP runtime commits already carried the ailment flags (including paralysis, shown as Frozen), but omitted the FIGHTSTG timers and poison tick power. Commits now include the queued state for poison, paralysis/Frozen, confusion, sleep, and both seal effects. Raider reconciles those events at the existing event boundary before ACK, so each peer uses the Defender's ailment state and remaining timer. A received commit is allowed to apply and send its ACK before a disconnect pause freezes the event loop; the Raider retries the last applied ACK after reconnect. The PLEASE WAIT banner remains expected while the other role owns the turn or the action/commit barrier is still running; it should clear when the authoritative action is applied and turn ownership returns.

Both peers need the new client protocol for matching ailment timers. Windows 0.0.143 was built in Docker and staged at `import-artifacts/windows/client-0.0.143/dw2003-0.0.143-windows-x86_64/`; launch with `dw2003-launcher.exe`. Game EXE SHA-256: `8de72c1ade39ec5c61440edcf03008f65757fe02842aece5df78c5e2fdd76804`. Package/symbol ZIP SHA-256: `c619bf7a74850f70703436ba15ccea0b024bb2c2a248142cb5108a1e0f53f954` / `1af7ad00992732fb3739978b0071fdaaf157110d8feabbac8453b112fa932074`.

Android ARMv7 and ARM64 APKs were built in Docker as `import-artifacts/android/dw2003-0.0.143-android-armeabi-v7a.apk` and `dw2003-0.0.143-android-arm64-v8a.apk`. Both use package `com.al4xdev.dw2003`, versionCode 143, and the same signing certificate as .142, so they install as updates. SHA-256: `bc459a72c171922c29502e5f43a8133fbef3067ab3015790cd2030817eb2d3ed` (ARMv7) / `29d772a32b16bfca5847f00d64af68984cfa7e1d61ec70734ab73d7e208c33c3` (ARM64). Package/version, signer, ABI library, and Windows package checks passed. No paired gameplay test was run; verify Frozen/paralysis, poison ticks, confusion, sleep, cure/expiry, and that PLEASE WAIT clears on both clients after each committed action. Movement remains UDP and battle control/state remains TCP; no server/VPS change or push was made. Previous artifact deletions were preserved.

## 2026-12-30 Soul Plunder KO and commit delivery recovery; client 0.0.144

The Windows log for the Soul Plunder case showed the Defender send a runtime commit with the Raider at 0 HP. The Raider received and applied that snapshot, queued an authoritative KO event, and sent its commit ACK, but did not run the KO handler. `def_multiplayer_battle_before_event()` had been holding every event behind the commit ACK, including the KO message event (`0x14`); this left the Raider's event queue unable to display the KO or continue into forced replacement/defeat handling. The Raider allows the next authoritative KO message through while the ACK barrier is active, then releases the ACK after that message closes so the Defender can proceed to replacement or result; additional KO events remain queued for normal event processing after that handoff. A repeated commit for a turn already applied is treated as a duplicate and gets an ACK without applying HP/status/KO state again.

Defender runtime commits are retried every two seconds while awaiting the Raider's ACK, and failed local TCP queue attempts are retried. Retries continue through reconnect; the Defender starts one 60-second deadline when the commit first needs delivery and aborts without a winner if the matching ACK still has not arrived. The Raider retries a commit ACK that cannot be placed in its TCP send queue, also for up to 60 seconds. On timeout both clients enter the existing result-0 cleanup: the Raider returns to its saved origin map and the Defender returns to the battle contact map. Movement remains UDP; battle commits, ACKs, and aborts remain TCP. The server was not changed.

Windows 0.0.144 was built in Docker. The self-contained package is `import-artifacts/windows/client-0.0.144/dw2003-0.0.144-windows-x86_64/`; the current direct `dw2003.exe`, `dw2003-launcher.exe`, and updater are also in `import-artifacts/windows/`. Game EXE SHA-256: `9f85e5d06ff10a3a1e37d7e961b674886f95e9523820268203df4838192698c8`. Package/symbol ZIP SHA-256: `2a4572f0e441d266eb510888eb9ca57fbda14f2418f8820a05e57ef6fbd3a2ae` / `8e26fe76e00f778c44300d2bc37949a3d9d724b34f5f1d84dd6fd190b5ca1dbb`.

Android ARMv7 and ARM64 were built in Docker as `import-artifacts/android/dw2003-0.0.144-android-armeabi-v7a.apk` and `dw2003-0.0.144-android-arm64-v8a.apk`. Both have package ID `com.al4xdev.dw2003`, versionCode 144, and the same signing certificate as .143, so they install as updates. APK SHA-256: `84d3a8952c76047c08b309d6e46a9cee95bd9427d1017c286fe4bae80cb6bb60` (ARMv7) / `14452782749254be8fec01fe81a59ca4b6acd6365768b7630d2b27b7024be5ba` (ARM64). Docker builds, package/version/signature/ABI checks, and Windows package validation passed. Manual PvP testing remains: confirm Soul Plunder instant KO displays and resolves on both peers, then interrupt TCP during a commit, resume before 60 seconds and confirm play continues; separately leave it disconnected until timeout and confirm each player returns to the correct map. No server update or push was made; previous artifact deletions remain intact.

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

## 2026-12-30 Windows FIELDSTG null-callback crashes

The two newest Windows .146 minidumps share an access violation at `pc=0`. Symbolicating the return addresses in their exception-thread stacks shows stale or invalid Raider-owned `MessageWindow` handles being dispatched after field-heap transitions. Crash `071042` faulted in `heap_run_object` while `player_raider_invite_update` ran the field invitation window after fleeing a random encounter. Crash `071150` faulted in `heap_stop_object` while PvP setup stopped that window after the Raider entered the Defender map. This is not an object surviving across process restart; the bad handle belongs to a replaced FIELDSTG heap in the new session.

The host object layer now exposes a safe live-heap check. Raider-owned UI windows validate both the allocator block and their expected update callback before stop/run dispatch; stale handles are cleared and logged. The PLEASE WAIT drawing path also checks liveness before reading window fields. Movement protocol and server code are unchanged.

Windows client 0.0.147 was built in Docker and staged under `import-artifacts/windows/client-0.0.147/dw2003-0.0.147-windows-x86_64/`; the direct game EXE, launcher, and updater are updated in `import-artifacts/windows/`. Game EXE SHA-256: `679169e96ca757cfe8d974e1da74f222533ce17d7fe1cb8117605ed0f4379a9d`. Package/symbol ZIP SHA-256: `c099dbb923e874bc45dee93024aa7ed9a2afdc1a747f9ccaba04ddb58a2603ed` / `70e1d2c33b8e8726b7e14c06a55fe7eb9be9273e405069f37b67aab0a2466650`.

Android ARMv7 and ARM64 .147 APKs are in `import-artifacts/android/`. Both use package `com.al4xdev.dw2003`, versionCode 147, and signer fingerprint `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .146 for in-place updates. APK SHA-256: `70ba8c69f347daa4075a130e7089f6ca65678f761724b91732640ae2c45946d0` (ARMv7) / `233711e845d8b926867a25d7c471582c1bd5f489e95cb4233e8b0c78ecad51c2` (ARM64). Both Docker builds completed; Windows package/ZIP checks and Android package/version/ABI/signature checks passed. Manual Windows retest remains pending: flee a random encounter while matchmaking, then transition onto the Defender map and immediately enter PvP to confirm no crash. No server change or push was made; previous artifacts remain preserved.

## 2026-12-30 PvP KO switch, Raider return, and Kimeramon slot; client 0.0.148

The KO switch path now checks that the FIGHTSTG command object is live and has entered switch phase 4 before it advances the KO handler. If the menu is not ready, it keeps the KO handler open and retries; the KO completion ACK is emitted once, and the local forced-switch state is marked only after the menu opens. `fightstg_command_is_open()` now handles a missing command object safely.

When a player Raider battle ends in a win, loss, or abort, the client schedules the saved original map directly; the FIELDSTG callback restores the saved coordinates. A pending origin return is preserved if a new `MATCH_READY` arrives before the return finishes. If no origin was captured, the caller retains its existing current-map fallback.

The Windows-only O debug Kimeramon replaces temporary player party slot 1 (the first slot). It does not alter the save roster. This moves the debug Digimon away from the previously used second slot whose skill path crashed. Defender defeat still routes through `0xE00`; source review confirms the title prompt accepts Start and all face-button bits. The Annihilated interaction has not been verified in a live battle yet.

Movement remains UDP and battle commands/commits remain TCP. There are no server/VPS or UDP changes.

Windows 0.0.148 was built with Docker and staged under `import-artifacts/windows/client-0.0.148/dw2003-0.0.148-windows-x86_64/`; the current `dw2003.exe`, launcher, and updater are in `import-artifacts/windows/`. Game EXE SHA-256: `322c1efadce6b8ff0b889737dbf5b0602e6063e7741102c361b80669279750e8`. Package/symbol ZIP SHA-256: `60ce74a4ce0796b32ee7ed597610e9a1f56195a2b69952c4b48bf6a0a8241068` / `ad93d938fbaca5542611e5bca6c31ad7f603c0aa7b75f9a03b3ba6fb6a1ab712`.

Android ARMv7 and ARM64 APKs were built with Docker and staged in `import-artifacts/android/`. Both use package ID `com.al4xdev.dw2003`, versionCode 148, and signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .147 for in-place updates. APK SHA-256: `dcafeabfc5521946bfa9b928e58dffcbd8a108aecd05b3c786fc69e34257260a` (ARMv7) / `7091db96c2d8a308d250fedf93753f4b7d950e14df0886076561029e18d7c602` (ARM64). Windows packaging and Android package/version/ABI/signer checks passed.

Manual two-client validation remains: (1) KO a Digimon with a living bench on both role directions and confirm the owner gets the switch menu while the peer waits; (2) defeat the player Raider and confirm it returns to its original map and coordinates; (3) lose as Defender, press A/confirm on the Annihilated screen and confirm it returns to the title; (4) toggle O before contact in Windows and use Bk Kimeramon from slot 1, including the skill that crashed from slot 2. No live gameplay test, push, or VPS deployment was done; .147 artifacts remain available.

## 2026-12-30 PvP KO ordering, forced switch, and Raider return; client 0.0.149

Follow-up to the 0.0.148 report. PvP lethal attack and poison reactions now stay on the regular hit reaction while the affected member still has HP. The KO event plays the death reaction only after the runtime has applied HP 0, then shows the KO message and continues to the synchronized replacement or result flow. Non-PvP knockout handling is unchanged.

On Windows, the local PvP forced-switch member selector uses the standard visible member list when the custom battle menu is enabled. This branch is gated by the active local forced-switch state. Raider battle results now transition through the current FIELDSTG map so the existing callback can load the saved origin map and restore coordinates and direction. The 0xE00 title prompt also accepts a held face button so a confirm held through the battle-to-title transition is not lost.

No movement, UDP, TCP protocol, or server/VPS code changed. Field movement remains UDP and battle state/control remains TCP.

Windows 0.0.149 was built in Docker. The client package is `import-artifacts/windows/dw2003-0.0.149-windows-x86_64.zip`, symbols are `import-artifacts/windows/dw2003-0.0.149-windows-x86_64-symbols.zip`, and the extracted launcher/game are under `import-artifacts/windows/client-0.0.149/`. Direct `dw2003.exe`, launcher, and updater are refreshed under `import-artifacts/windows/`. Package and symbols SHA-256: `1803eb0b93a73083841013810c57bb2ca1f0737aa9d1e98d5f7e11e6d4377bbd` / `0778ee8ab62bd5e6854d4428e85fb1ced7434dd889bbbab97f85596028621231`. Direct game EXE SHA-256: `099c5e6d85bd67fd354689432bae0fcbfbb4c4061e9d8f6abebb91e1e6f706a9`.

Android ARMv7 and ARM64 APKs were built in Docker and staged under `import-artifacts/android/`. Both use package `com.al4xdev.dw2003`, versionName `0.0.149`, versionCode 149, and signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching 0.0.148 for in-place updates. APK SHA-256: `17cc357b9215487a747275dbd4c887f28af6dcd7a8dcafdaf02f6c847c48f43e` (ARMv7) / `a8bfe7c9ff0ab82590704d26a588d4ac63f35274f6e17447042987f908180be8` (ARM64).

Windows package validation, ZIP integrity, Android build, package/version/ABI/signature checks, and `git diff --check` passed. Live two-client gameplay was not run. Retest KO animations and switch window, Raider win/loss origin return, and the Defender Annihilated A prompt. Previous versioned artifacts and existing artifact deletions were preserved. No push or VPS deployment was done.

## 2026-12-30 PvP Raider return and Windows battle-list visibility — client 0.0.150

The PvP result path now writes the Raider's saved original map, fixed-point position, and facing into the game-state return fields before the field transition. Raider win, loss, and aborted PvP result all use this same return route; Raider loss remains out of Game Over. This avoids depending on `field_map` retaining the pre-pairing map after traveling through the Defender's world. The FIELDSTG callback still verifies the exact saved position after the destination map loads.

Windows now keeps the modded P4 member selector enabled for a local PvP forced switch after KO. The Windows PvP Digivolution list uses the engine's existing list path, matching the list that is visible on Android; the Windows P4 Digivolution renderer remains enabled for non-PvP battles. No movement, UDP, battle TCP protocol, or server/VPS behavior changed.

Windows client 0.0.150 was built in Docker. Package: `import-artifacts/windows/client-0.0.150/dw2003-0.0.150-windows-x86_64/`; direct game, launcher, and updater are in `import-artifacts/windows/`. Package and symbols ZIP checksums are recorded in `import-artifacts/windows/SHA256SUMS-windows-0.0.150.txt`.

Android ARMv7 and ARM64 0.0.150 APKs are staged in `import-artifacts/android/`. Both use package `com.al4xdev.dw2003`, versionCode 150, and signing certificate SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching .149 for in-place updates. APK checksums are in `import-artifacts/android/SHA256SUMS-android-0.0.150.txt`. Docker builds and Windows packaging completed; no live multiplayer test was run. Manually verify Raider win and loss both return to the original map without Game Over, then check the modded KO replacement menu and Digivolution list on Windows and Android. Existing artifact deletions were preserved.

## 2026-12-30 In-field multiplayer role selection

The launcher no longer selects or disables the player role; it starts in Defender mode and keeps the server URL setting. L2 toggles between Defender and Raider during normal FIELDSTG play and shows a temporary role label. Switching is locked while pairing, a matched field session, or a PvP battle is active. L2 remains available to the battle menu as Inspect outside FIELDSTG.

L2 was also available as a Wind Dash binding in the field controls. It is now reserved for role switching, so it has been removed from Wind Dash and the placeholder Candy binding choices. When the selected role is Raider, the field interaction gate blocks NPCs, map scripts, exits, and field menus immediately, including before a target is paired or the player confirms a join offer. This change is client-side and does not alter the UDP movement or TCP battle protocols. Manual verification is still needed on Windows and Android, including switching both directions before pairing and confirming Raider field interactions stay disabled.

Windows client 0.0.151 was built and packaged with the Docker Windows builder. The package is `import-artifacts/windows/client-0.0.151/dw2003-0.0.151-windows-x86_64/`; the game, launcher, updater, PDBs, ZIPs, and SHA256 manifest are staged in `import-artifacts/windows/`. Package ZIP hashes: `a9cb788c337b6f35ce04999721dd8a280dda7be8dcdc4e857eec83841bae8c93` (client) and `7c721fcde14f54230abd8030a4372dbef251225393f03a0ced25d9d52033126e` (symbols). The first compile exposed Windows' lack of `setenv`; runtime role updates now use SDL's `SDL_setenv_unsafe`, which builds against the SDL3 Windows API. The Windows package checks passed; no gameplay test was run. Android remains at 0.0.150 and manual role/interaction checks are pending on both platforms.


## 2026-12-30 In-field role toggle correction; Windows client 0.0.152

The role switch is now bound to L1. L2 remains available for field-control bindings and keeps its battle Inspect action; L1 remains the battle Item action. L1 role switching is accepted only before pairing/session setup. Once a Raider has joined the Defender world, the input is ignored without opening a notice or changing the active role. A role-selection notice now uses the bottom status banner and stays visible until its timer expires, instead of being replaced immediately by the matchmaking status. Raider field interactions remain blocked. No movement/UDP protocol, battle protocol, or server changes.

Windows 0.0.152 was built with the Docker Windows builder and staged under `import-artifacts/windows/client-0.0.152/dw2003-0.0.152-windows-x86_64/`; the direct client, launcher, updater, PDBs, ZIPs, and checksum file are in `import-artifacts/windows/`. Client ZIP SHA-256: `6f911681d37a00ae36d441d19c34d3bc8694ddbf2abbe5bec34a3fb2e6e57cda`; symbols ZIP: `7a109bd0cc4511ec3c5ff6e901fe9a2b3423532284323587d3c0622ca23e15b6`; direct `dw2003.exe`: `3c8e919765cc51acf9d319f050652620f2a12eb3a301165ea47cdff0c1df57b6`. Docker package validation, executable metadata/import checks, ZIP integrity, and staged SHA-256 checks passed. No gameplay test was run. Android remains at 0.0.150. Manual Windows checks: toggle with L1 before pairing, verify its banner stays visible at the bottom, confirm L2 does not toggle roles, and confirm L1 is ignored after a Raider enters the Defender map. Nothing was pushed or deployed to the VPS.


## 2026-12-30 Windows L1 role reset found in active log; client 0.0.153

The active Windows `logs/game.log` showed repeated pairs: `switched field role to raider` immediately followed by `matchmaking as defender`. L1 was being detected, but the .152 role toggle wrote `DW3_MP_ROLE` through SDL and then `multiplayer_boot()` reread it through the game's CRT `getenv`, which still returned the launcher's `defender` value. That reset the role and produced the brief banner without starting Raider matchmaking.

The game now uses its in-memory role as the single runtime source of truth. Startup still defaults to Defender; toggling L1 updates the role, stops the previous transport, and reconnects with the selected role directly. Raider AI suppression uses the same runtime role. L1 remains gated once pairing or a Raider session begins, including after entry into the Defender's map; field role presses there do not create a notice. L2 remains a field-control choice and battle Inspect.

Windows client 0.0.153 was built with Docker and staged at `import-artifacts/windows/client-0.0.153/dw2003-0.0.153-windows-x86_64/`. Client ZIP SHA-256: `ae07a31b179bf978cfffe56a7d7f856f18fedeb04d2d849bcd4f8c4e7464b8e0`; symbols ZIP: `bff78b8013b56670c152472b9ea2be2f367ef3c2d415b12aff78db41a616fea1`; packaged game EXE: `3923a90cba650ff6ce07437e9953758687880abf55d36b2862c6f58d3e587ba4`. Docker package validation, executable metadata/import checks, ZIP integrity, and staged SHA-256 checks passed. The currently open .152 process was left running and its files were not overwritten. No gameplay retest was run; use the .153 launcher in the versioned folder to verify L1 changes matchmaking to Raider, L2 does not change role, and L1 has no effect after joining the Defender map. Android remains .150; no server, UDP movement, or battle protocol change and no push.


## 2026-12-30 PvP final-result input unlock; Windows client 0.0.154

The active Windows session received the authoritative Raider-win result but then showed PLEASE WAIT again on both roles. `waiting_for_next_turn` remains set after the final action because there is no next turn. The shared battle wait predicates now end input lock and hide PLEASE WAIT only after the Raider receives the result or the Defender successfully sends it. Ordinary turns, commit/ACK barriers, reconnect suspension, movement UDP, battle TCP, and server behavior are unchanged.

Windows 0.0.154 was built with the Docker Windows builder and staged at `import-artifacts/windows/client-0.0.154/dw2003-0.0.154-windows-x86_64/`. Client ZIP SHA-256: `c219f9927563eed6d9bb1b4ff31c81ad5e00837edbced3d83b63406417bb01c1`; symbols ZIP: `514f5a09b773cbee8bb3c47f514105ee8ed8b6f3a73ded06711c9bf017463613`; game EXE: `b8b1a7a7de4644f69f2bdac516120ce8621366bdfa25f453816a70bd2471538a`. Package executable checks and ZIP integrity passed. No live gameplay test, Android build, push, or VPS change was made; the running clients and previous artifacts remain untouched.

The x3/x5 damage path is unchanged: the current commit carries the authoritative whole-action snapshot after the attack finishes. Per-hit delivery needs sequence-numbered per-hit authoritative HP events and duplicate-safe application, while retaining the final runtime snapshot as reconciliation. Splitting the display alone would risk applying damage twice or showing a value the authoritative simulation later corrects.

## 2026-12-30 Raider result delayed by reconnect grace

The active two-client log shows Defender publishing `winner=defender` at turn 16 and Raider receiving it. Later the Defender's player-Raider lifetime expired and closed the field session. Raider then entered `suspended=1` reconnect grace even though its final result was already authoritative, leaving the battle event queue frozen until the 60-second timeout; only then did the no-winner abort path return it to origin. This explains the one-minute delay and is client-side result-flow behavior, not a missing result packet.

When either client has a committed terminal result, battle-frame processing now clears the reconnect suspension and continues the existing result event. After Raider restores its original map and position, it clears the old field proxy/rejoin state and closes that completed visit, allowing the Defender's normal peer-disconnect cleanup to remove the ghost and resume matchmaking. Defender's winner XP/encounter-map route, per-hit damage, UDP movement, and server code are unchanged. Windows paired retest is still needed; currently running clients were not replaced.

Windows 0.0.155 was built with the Docker Windows builder and staged at `import-artifacts/windows/client-0.0.155/dw2003-0.0.155-windows-x86_64/`. Client ZIP SHA-256: `cf604c464945bc8054a5701bb96d862a3273597fc88b7b5216f76963c970db9b`; symbols ZIP: `8b8513a0e968a457f511dd564922fa2ac088a19f22a6c40a9b22a295b668204c`; game EXE: `2ea2211c4830109843cfe03a0697c85bfb12cb1bd1a43c766ecb2bf94696961d`; launcher EXE: `771fa964877ba1da0f4406f144eb45d38a420a90efd3b38b62c049699fc0bd27`. Package and symbols ZIP integrity passed. No Android build, live gameplay test, push, or server update. Manually test a Defender win and loss: Raider should leave battle immediately after the authoritative result, return to its saved origin, and stop showing the old Defender ghost; Defender's existing winner XP and encounter-map flow must remain the same.

## 2026-12-30 PvP defeat routing correction — Windows 0.0.156

The final PvP route now snapshots the local role and contact map when FIGHTSTG starts, and keeps that snapshot after the field transport stops. The Raider also retains the received authoritative winner while WFIGHTMN drains the KO/result events. This prevents a Raider who loses from being mistaken for a normal defeated Defender and sent to Game Over/Annihilated: Raider win or loss returns to the Raider's captured origin. A local Defender who loses still follows the game's Game Over route. Defender victory continues to the encounter map and existing XP/results flow. No movement UDP, battle protocol, or server/VPS code changed.

Windows 0.0.156 was built with the Docker Windows builder. The extracted package is `import-artifacts/windows/client-0.0.156/dw2003-0.0.156-windows-x86_64/`; direct game, launcher, updater, and PDB files are in `import-artifacts/windows/`. Client ZIP SHA-256: `2a3f0760ba4f9c1987197c3cf4557f987bcb13f11dd5a27fc130bdb70a48ff90`; symbols ZIP: `aad32e3a457c4acf260d6d0e2988c4545be1af88cbb6e73c70b9a9e413af3ab4`; game executable: `e9ba156e516af4bbfe8047bf14aee6b2edbe6fefb9c8d6cc4c66569b5f4f0e69`. The Docker package completed, both ZIP integrity and SHA manifest checks passed, and the executable contains the new result-route logging. Live PvP gameplay was not run; manually verify Raider defeat returns to origin and only Defender defeat reaches Annihilated, while Defender victory still returns to the encounter map. No Android build, push, or VPS update.

## 2026-12-30 Windows log follow-up: PvP result event and Defender title return — 0.0.157

The two local Windows clients write to the same `%AppData%\dw2003\logs\game.log`, so their entries are interleaved. In the newest battle (`battle=1443603081`), Defender resolved and sent `winner=raider` (`result=2`, sequence 27), and the Raider received that result. The trace then kept processing battle/menu activity but had no Raider-origin route entry. The WFIGHTMN code had been leaving an already queued result event at its old delay, so receiving the authoritative result did not promote that event. Raider now deduplicates queued end markers and sets the authoritative result event to the front after the currently running animation. This keeps the final KO animation and then guarantees the Raider reaches the existing origin-return branch.

For PvP only, Defender loss now explicitly selects `0xE00` and arms a title-confirm flag after the game-over map change/reset. A face-button or Start confirmation on that Annihilated screen consumes the flag and goes directly to title map `0xE01`. Ordinary PvE Game Over input and routes are unchanged. Defender victory remains on its encounter-map/XP route. No movement UDP or battle protocol/server change.

Windows 0.0.157 was built with Docker and staged under `import-artifacts/windows/client-0.0.157/`; direct game, launcher, updater, and PDBs were updated in `import-artifacts/windows/`. Client ZIP SHA-256: `684d2754442f9e5119a060cacdca157692313b0b92b25384d5ac7aae758b67f7`; symbols ZIP: `ba4b064d9eaeceec3a0f2e9a70b1193d9627136a459231d492a8395e0bb1425e`; game EXE: `5f086276ebd7f20b7510344cba280dcdac3ad95e726d20fb0f75e5c29cd049c4`. Docker package, executable metadata/import validation, ZIP integrity, staged SHA manifest, binary/source copy comparisons, and `git diff --check` passed. No live gameplay retest was run, so manually verify: Raider victory returns to its saved map; Defender loss enters Annihilated and A/Start opens title map; Defender victory still returns to the encounter map. Android build, push, and VPS changes were not done. Windows log source checked: `C:\Users\Nanda\AppData\Roaming\dw2003\logs\game.log`.

## 2026-12-30 Follow-up after 0.0.157 retest — Windows 0.0.158

The shared Windows log confirms why 0.0.157 did not fix Raider victory: it emitted `promoted authoritative battle-end event result=1 old_delay=0` continuously, but never reached `battle result will load Raider origin`. The FIGHTSTG event queue was retaining the result marker instead of consuming it. The Raider now enters WFIGHTMN's result handler directly when it receives the authoritative final result. The server sends that result after the Defender resolves the final KO and the Raider ACKs the KO message, so the final KO animation has completed before this handoff. The existing win/loss routing then restores the Raider's saved map and position.

A local Defender's PvP loss now goes straight to title map `0xE01`, skipping the stuck Annihilated screen. The transition clears ghost and Raider multiplayer state first. Defender victory and normal PvE Game Over routing remain unchanged; UDP movement, battle protocol, and server code are untouched.

Windows 0.0.158 was built with Docker and staged at `import-artifacts/windows/client-0.0.158/`; direct game, launcher, updater, and PDBs are in `import-artifacts/windows/`. Client ZIP SHA-256: `582d25380c98227a4e3a8ac9ab73959e4928ef335016562e83a2e7904abca158`; symbols ZIP: `1ce6343d00cc74c66e9074bb855ada53814bc77fd68594c6b832a3dfa8d2f537`; game EXE: `db3f19b593c998e7fbeb703b4c6fc5b6118c168e62c111233b52a850de0e62b6`. Docker package checks, executable metadata/import validation, ZIP integrity, checksum manifest, root/package binary equality, and `git diff --check` passed. No live game retest has been done. Confirm Raider victory returns to its captured origin and Defender defeat goes directly to title; also confirm Defender victory still returns to the encounter map. No Android build, push, or VPS update.


## PvP final result handoff and Defender defeat — Windows 0.0.158–0.0.159

The .158 retest confirms Raider victory returns the Raider to the saved origin. The shared Windows log also shows the Defender resolving and sending `winner=raider`, but no Defender result-handler entry or title transition. The .158 code selected title map `0xE01` for Defender loss, but the Defender could remain in the stale WFIGHTMN result event. In .159, once the Defender has sent the final result after the KO ACK, it directly enters the existing battle-end handler. That handler clears ghost/multiplayer state and routes a losing PvP Defender to `0xE01`. Ordinary single-player defeat still routes through `0xE00` (Annihilated/Game Over). Defender victory keeps its current route.

Windows 0.0.159 was built with Docker. Client ZIP SHA-256: `5e00b6bd5a3da331c95dd1e93f3aa9fa9f07a0034bd47dae0d1ae14c2fa16272`; symbols ZIP: `33a1269f82c1f638cd1e773097e7e24d4fa9c00ee91b8f35284ae7d3b935a473`; game EXE: `bfce960ee8de323e62296000ac298fccb57604c7cab488478d356948b922a524`; launcher EXE: `3bc6f08bc2e5016dd51a73edf6e254e4383ba403ab1f4bace56d721eec1f6f7d`. ZIP integrity, SHA manifest, executable/package equality, and the expected result-handler strings were checked. No live .159 gameplay test, Android build, push, or VPS update has been done. Movement remains UDP and battle control remains TCP.

Windows artifacts below .158 were removed from the working `import-artifacts/windows/` folder to free about 604 MB; .158 and current root launcher/game files were retained, then updated with .159. Manually verify Raider return, Defender-loss title transition, and unchanged Defender-victory route with two Windows clients.


## PvP Raider defeat return follow-up — Windows 0.0.160

The .159 paired log showed the losing Raider receives `winner=defender` and enters the Raider result branch, which sets the saved-origin map. The title transition was occurring after that route. The fix is limited to the local PvP Raider `result=2` branch: after selecting the saved-origin map, clear the local vanilla defeat flag so the ordinary Game Over flow cannot overwrite that destination. Raider victory, both Defender outcomes, single-player defeat, movement UDP, and battle TCP are unchanged.

Windows 0.0.160 was built with Docker. Client ZIP SHA-256: `5f20c8c124ec628f3eee30fae84f25f6400134f782bef7120e48b0b4cb177f1b`; symbols ZIP: `4146ddf17ea671487048961a9ad34bd983b110744a33991f35e62632df656d3e`. Package, symbols ZIP, and checksum validation passed. Manual two-Windows retest passed: Raider loss returns to its original map, Raider victory returns to its original map, Defender loss goes to title, and Defender victory remains correct.


## Android client 0.0.160 APKs for remote multiplayer testing

Both Android ABIs were built with the Docker Android builder from branch commit `d4483c8`: 32-bit ARMv7 (`armeabi-v7a`) and 64-bit ARM64 (`arm64-v8a`). Both APKs use package ID `com.al4xdev.dw2003`, versionName `0.0.160`, versionCode `160`, and signing certificate SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching the existing .150 APK for in-place update installation.

Artifacts: `import-artifacts/android/dw2003-0.0.160-android-armeabi-v7a.apk` (14 MB, SHA-256 `1dcc176739c0791d36e4c137212eeee4ef195954f3c34e8468ec9694b42c6744`) and `import-artifacts/android/dw2003-0.0.160-android-arm64-v8a.apk` (18 MB, SHA-256 `e6574dddf8b216198c5a3d3c3b5af18c66fdafa286745d181622113f4097c218`). Both APK signatures, package/version metadata, native ABI contents, and the checksum manifest were verified. Live Android multiplayer testing remains pending.


## Android PvP role and KO switch UI follow-up — 0.0.161

After a completed PvP Raider battle, returning to the captured original map now changes the local multiplayer role to Defender. The role notice is shown there; pressing L2 selects Raider again when field role switching is allowed. Disconnect/timeout returns do not trigger the role change. In PvP, entering PLEASE WAIT now closes and clears stale command child references and the old P4 scene, and a KO forced-switch phase rebuilds those UI objects before opening the replacement menu. PvE battle UI, battle synchronization, transport, movement UDP, and server code are unchanged.

Android .161 was built with the Docker builder for ARMv7 and ARM64. Both APKs keep package `com.al4xdev.dw2003`, increment to versionName `0.0.161` / versionCode `161`, and use the same signing certificate as .160 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so they install as updates. SHA-256: ARMv7 `43267bdd67fffba956cfb6c8fa0a0ec33118ae16eaecbdb7cd0b2d0a60c193de`; ARM64 `c03a1d8fb2451b12ed499b60e1c957cf2198ddf0fb25999291a8ee0e74065608`. APK metadata, native ABI contents, signatures, and manifest hashes were verified. Docker builds succeeded; live multiplayer retest remains pending.


## Windows client and launcher 0.0.161 package

The Windows game executable, launcher, updater, and symbols were built in Docker from `battle-multiplayer`. The game includes the Raider post-battle Defender role and L2 Raider selection, plus the PvP KO switch UI reset. The package was checked for GUI subsystem, manifest, and Windows system imports. The client ZIP SHA-256 is `9f31c0332949b52458c564473b6ef084f80acd0be1b975465c156d7a1c506d8f`; symbols ZIP `d388a72fa5aabf70bff66e6251c1ca3adb3736743da225905db09f691268deda`; `dw2003.exe` `be98b80fa15cc675c47cb286e8ee45a5fba62387ff275075b350af91b4fe31dc`; launcher `cdc8e6c7042970d69d9ac2c78edafdecb64f967d130a9dd1f33094de149a7cd5`. ZIPs and versioned package are staged in `import-artifacts/windows/`; the current game/launcher/updater and PDBs are also at its root. Rebuilt and restaged again as .161 after the prior Windows update was triggered accidentally. Manual Windows/Android multiplayer retest remains pending.


## Windows PvP Bk Kimeramon slot-1 safety — 0.0.162

Code review found the main crash hazard: species 237 is present in the enemy-record bank but absent from the player's 52-entry `RecordsDigimon` table. The debug setup substitutes it into player slot 1, while battle-stat and attack/counter paths still looked it up as a normal player Digimon. That lookup returns `NULL`; dereferencing it can crash as soon as stats or a signature attack are evaluated. The .162 fix gets the debug type/technique from the existing Armageddemon enemy record and guards the player-record lookups used by attacks, counters, and DNA-pair menu checks. The saved party remains untouched. The available Windows crash report is from a `.dirty` build and labels the fault as FIELD/D3D12, so it cannot confirm which one of these unsafe references fired during the reported Kimeramon session.

Windows 0.0.162 was built with Docker and staged under `import-artifacts/windows/` for manual retest. Client ZIP SHA-256: `ca62906df5d742c3b36f54774c267e25e8b5dd21230b3802010a3abc80b6f758`; symbols ZIP: `6bb69a4dffca6ca771b72e3d63f4c21bc2100f5d2cc4c98cd2fc3b06558825c9`; `dw2003.exe`: `0171644973856a1b5edbbc47624451bb9c61f3f64c269019fdab96519c90c7b4`; launcher: `78cdb61e65e82532a329d15328b7011d5158ed376c017409abe1c8fe13f95406`. ZIP integrity, hashes, and equality between the staged client and root executables passed. Live two-client Kimeramon retest is pending; Android APK was not rebuilt because the debug replacement is Windows-only.


## Bk Kimeramon playable player record — Windows 0.0.163

The .162 crash guards did not make the debug Digimon a complete player-side species. Windows .163 now exposes a battle-only `RecordsDigimon` record for ID 237 while the PvP debug Kimeramon is active. The player roster stays local and the original save is unchanged. The temporary player record carries Kimeramon's name/model identity and player-compatible type, stats, resistances, and Armageddemon-baseline signature technique; the normal player battle actor handles its commands and actions. The temporary record is returned only for active Windows PvP debug battles, so normal game lookups and Android are unchanged.

Windows .163 was built with Docker and staged for manual testing. Client ZIP SHA-256: `fb2f8e793b77468ca9ce3a7e3fd66a46e660b99e29f48ac848edf6b9b2d16479`; symbols ZIP: `20e1bebce0079f03c0e188b7e90a3f92d95440e56fe4e2273ea2cd1c6dc8570a`; `dw2003.exe`: `5f332700762acc10e2fb284bdcc5547aaa131f16310208cc3a5c3cec01171316`; launcher: `4c87ee8a39099d1596a4e17d87a761dd22afae334c5fc7cd514e8ad840f2590a`. ZIP integrity and staged executable equality passed. Live battle verification is pending; this build is not pushed yet.


## PvP debug Bk Kimeramon opening model — Windows 0.0.164

The .163 player record and Bk Kimeramon name override were present, and species 237 is the Kimeramon enemy/model record. The remaining visual bug was setup order: WFIGHTMN created the opening player model from the saved Digimon before installing the temporary PvP roster. The battle member then became Kimeramon, but the already-created model stayed as the saved Digimon (reported as Imperialdramon). Windows .164 now replaces the local opening model with the active PvP roster species immediately after the debug roster is applied. This lets the existing slot-0 black recolor hook run on Kimeramon's model; the displayed name remains explicitly `Bk Kimeramon`. The saved party and PvE paths are unchanged.

Docker build completed. Package: `import-artifacts/windows/dw2003-0.0.164-windows-x86_64.zip` (SHA-256 `9758f5fa94ab495d1114b679bcec69a782ef64b3303162ade585a4923810143e`); symbols: `import-artifacts/windows/dw2003-0.0.164-windows-x86_64-symbols.zip` (SHA-256 `2cc52a826a4cb8883060f99a96380344cfec17ecfede1f2bb34eac9119ef62b2`). Versioned extracted client: `import-artifacts/windows/client-0.0.164/dw2003-0.0.164-windows-x86_64/`; its launcher is `dw2003-launcher.exe`. Game executable SHA-256 `9181368c2a6ef83225fb4974ca9ee40da0f8f046ba7bc729f7b5b0810cc1fd14`; launcher SHA-256 `b08231a9f7589ccc9b13cae20271480de7fddb794b395d7e5d826717a8f40416`. ZIP integrity and equality of the staged executable, launcher, and updater passed. Manual two-client battle validation is still needed to confirm the name and black model in play. Windows only; no Android, server, movement UDP, or VPS change. Not pushed.


## PvP debug Kimeramon name and remote recolor — Windows 0.0.165

The .164 local model fix did not cover the opponent's copy: the received debug roster intentionally uses Armageddemon record 382 for battle stats, which also supplied the visible name on peers without a player record for species 237. Its black recolor was gated on the sender's local Windows debug flag, so the remote model stayed normal-colored. .165 keeps the Armageddemon stat/technique baseline but takes the visible name from native Kimeramon record 237, applies the existing `Bk Kimeramon` label override when the roster debug marker is present, and enables black recolor for that marked remote model on PC_PORT clients. It also includes .164's replacement of the local opening model after debug roster setup. Saved roster, ordinary battle models, PvE, movement, UDP, and server behavior are unchanged.

Windows .165 was built in Docker and staged at `import-artifacts/windows/client-0.0.165/dw2003-0.0.165-windows-x86_64/`; use `dw2003-launcher.exe`. Client ZIP SHA-256 `8edc0f5445310cad6fd76a83d734e3bc6cf12fde189cb0d19919c332954c3c5a`; symbols ZIP `63a8dd2f3c6a82a20574429f4ce3b2d2d76448558fae9d79244b525911308235`; `dw2003.exe` `a48b3fd0a14f4e8415890ef5706fd201d05ee65c960b8cab664347c16e57a23b`; launcher `473a7f5c83d87630e7ad7e535e5eca60e11c2978417415cca0f57a67ffb71fd2`. ZIP integrity and equality between staged and root executables passed. Manual two-client validation remains necessary. Android code paths were updated; the corresponding APKs are documented in the Android follow-up below. Not pushed.


## Android peer display update and branch rename — 0.0.165

Built both Android ABIs in Docker from the Bk Kimeramon debug worktree: ARMv7 APK `import-artifacts/android/dw2003-0.0.165-android-armeabi-v7a.apk`, SHA-256 `b80408621d2c1dc63ad17b4a18213eb548057a5a8b9f9acac63f2ec791c93e8b`; ARM64 APK `import-artifacts/android/dw2003-0.0.165-android-arm64-v8a.apk`, SHA-256 `19f6b448fed98607c5127076ed8ad150b747a494a32a0bca9caca9766715be6f`. Both use package `com.al4xdev.dw2003`, versionName `0.0.165`, versionCode `165`, and signer SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`, matching Android .160 for in-place update. APK metadata, ABI and signer were checked; manual multiplayer retest remains pending. Local branch was renamed to `Bk-Kimeramon-Debug`; it still tracks `origin/battle-multiplayer`. No commit or push was made.

## PvP debug Bk Kimeramon remote color and camera framing — Windows 0.0.166

The two-client screenshot showed the remote debug Kimeramon still using the red Raider tint and filling too much of the paired battle view. The .166 fix recognizes the transmitted debug marker for species 237 regardless of the local model slot, so the existing black recolor hook applies on either Windows client. It also scales only this marked PvP debug model to 81.25% and adjusts its model-based vertical/depth placement, giving the rotating camera more room without changing normal battle models. Saved party, PvE, Android, battle transport, and movement UDP are unchanged.

Windows .166 was built with Docker and staged at `import-artifacts/windows/client-0.0.166/dw2003-0.0.166-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `a583e2983f1a5b4c77e4c1316997e4c1ac533d88d38900a68fc329a25ed2e6df`; symbols ZIP `467c702cd20a3d6a893f6cce627d681311efd3a23837e5123088cca44610da92`; game `8036a38841ff77998179b125325f52a758ef882d63e5bf49f14bcae53736d31e`; launcher `f4a49eeb23319f5d3de9357c6c36499ccbdc39e0730f49cf5c8c7d0758e767f6`. ZIP integrity, checksum manifest, and equality of the staged game/launcher/updater with the root copies passed. Manual two-Windows battle validation remains pending; specifically verify the Defender sees black Kimeramon and the rotating camera is clear. Not pushed.

## PvP debug Bk Kimeramon side detection and size correction — Windows 0.0.167

The .166 retest still showed the playable Kimeramon oversized and the opponent copy red. The hook was matching only model species 237 without checking which battle side created the model; the peer's enemy model can use fallback record 382, so it bypassed the black recolor and entered the Raider-red path. .167 now checks the local debug roster marker on party-side slots and the received debug marker on opponent-side slots, accepting the fallback model record too. The marked model is scaled to 50% and its opening placement is adjusted with the same scale. No ordinary battle model or PvE path is targeted; network/server behavior is unchanged.

Windows .167 was built with Docker and staged at `import-artifacts/windows/client-0.0.167/dw2003-0.0.167-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `e735aa86d52716a2b8c7e7ad749e706fc08cd1d727088b4dd2208ea0635a4aeb`; symbols ZIP `865260a955fa77c2c368f0a11e3ef36c160dffdd470369d0615554c79ad75b43`; game `fe0a904083d860a2105c4a59b8dae4b2ab2ec398752831c68d45901c854a7646`; launcher `fabddb806f906480a64be4b788fa9c14d288d6051196773768f98c2293964137`. Docker build, ZIP integrity, checksum manifest, and staged game/launcher/updater equality passed. Manual two-Windows confirmation is pending; check the local Kimeramon size and opponent-side black color. Not pushed.

## PvP debug Bk Kimeramon exact-slot model detection — Windows 0.0.168

The .167 path still depended on `model_id` being species 237 or fallback 382. The battle model creation call can pass a different model identifier, so both the rescale and black-recolor hooks could miss the actual roster model. .168 identifies the marked debug Digimon by exact party roster slot (local slots use the local roster; opponent slots use the received roster), independent of that model identifier. It reduces the marked model root to 25% and logs the slot/model whenever that scale is applied; recolor logs now include slot and model IDs, making the next retest diagnostic. This is limited to the Windows PvP debug roster marker.

Windows .168 was built with Docker and staged at `import-artifacts/windows/client-0.0.168/dw2003-0.0.168-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `0df0d0de2ed2d765e356bf95d2ed2cf17a143e115f37e36d105e62dde1d5990c`; symbols ZIP `b6334eb69a89ddfb7880bf7900f9f96214fa8aac1447c201f387c85bfe9ff2a5`; game `0665f343f56fc888c8d307823eecdc6018e2d3f43143a76119c23a016d3dbc50`; launcher `e137f643ac0bd79526d1962b64bee83091f19f849dffb08a7f1539695d8808fb`. Docker build, checksum validation, ZIP integrity, and staged executable equality passed. Manual two-Windows verification remains pending; if the model still looks unchanged, include log lines containing `scaled Bk Kimeramon` and `recolor: PvP Bk Kimeramon` / `Ghost battle enemy, red`. Not pushed.

## PvP debug Bk Kimeramon local-only scaling — Windows 0.0.169

The .168 retest showed the opponent's copy was also reduced. .169 now applies the quarter-size root scale and matching placement adjustment only when the marked Kimeramon is in a local party slot (`id < 0x10`). The opponent-side copy remains at its normal model size. Marker-based black recolor still applies on both sides. Windows .169 was built with Docker and staged at `import-artifacts/windows/client-0.0.169/dw2003-0.0.169-windows-x86_64/`; client ZIP SHA-256 `8926aeebccd454011a036d243f3f743c9d01b95d4aee3daf7f3556bcf778658f`; symbols ZIP `8736c4b28bb12bdcad2fabb5e749543195b6a114d3d64733bf118ec0635fbc95`; game `12f540369ff49e0ad2e1e00f85f9140f3bcca0fd65257eb32ba511feed386729`; launcher `e5683e1d3e2a730e602b32cfa4eba6b777eed417de70ea9a3074ef1ab79ffa3c`. Docker build, checksum validation, ZIP integrity, and staged executable equality passed. Two-Windows retest is pending. Not pushed.

## PvP Bk Kimeramon persistent black recolor and local scale — Windows 0.0.170

The .169 runtime log showed both Kimeramon slots were recognized as black, but the visible opponent could still become red because its debug model reused the generic `rc_party_model` pointer, which normal party model additions clear. .170 tracks the marked PvP Kimeramon in a dedicated recolor pointer and clears it when that model is removed, so normal party/enemy recolor updates cannot overwrite it. The local player's model alone is reduced to 12.5%; the opponent remains at default scale. Windows .170 was built with Docker and staged at `import-artifacts/windows/client-0.0.170/dw2003-0.0.170-windows-x86_64/`; client ZIP SHA-256 `b00159dee06eb7fd7cf19311923cdab15ebb11d784369b0afa10b37ac9052847`; symbols ZIP `28aa23932c0625095f76c71567b47ce4b3e4d4a76c0907171819c52a8e645099`; game `b6e459fc36056760d35287bfa1169bfb1b2196bee575186e95246c7f78a90d80`; launcher `abd55b8bd1e9241157b3be079214edef2a8eff4df93ab1d60fa8fcb3d169c688`. Docker build, checksum manifest, ZIP integrity, and package/root executable equality passed. Manual two-client visual test pending; not pushed.


## PvP Bk Kimeramon dual-side recolor and neutral black — Windows 0.0.171

The .170 log registered both local slot 0 and opponent slot 16 as Bk Kimeramon. The previous dedicated recolor state was still one pointer, so registering the second model replaced the first. .171 tracks one marked model per battle side and clears each pointer independently when that model is removed. The black palette mapping now preserves luminance as dark neutral gray instead of adding crimson highlights. A one-time log identifies if either model uses direct-color texture pages, which the existing CLUT path cannot recolor; use that log to determine whether a pixel-level path is also needed. The local scale remains 12.5% of native size and opponent size remains unchanged. No movement, battle protocol, Android, or server code changed.

Windows .171 was built and packaged in Docker at `import-artifacts/windows/client-0.0.171/dw2003-0.0.171-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `3732185e2236b7dafbf3f436d01374cecf8df616b095702e6c463df2ac52b7ec`; symbols ZIP `18f8ede017d0773b65e589e2ba41a31e353ad2c4e8c125aaab175ab03081b96a`; versioned checksum file `import-artifacts/windows/SHA256SUMS-windows-0.0.171.txt`. The package build verified game, launcher, and updater GUI subsystem/manifest/import requirements. Manual two-Windows color and size validation remains pending. Not pushed.


## PvP debug Bk Kimeramon local camera framing — Windows 0.0.172

The .171 retest confirmed black recolor works, but the local debug Kimeramon still fills the view. The battle re-reads species 237's native camera preset (eye, target, projection) whenever it changes shots, so actor scaling alone does not give the local debug shot its own framing. .172 doubles the eye-to-target distance for marked local Kimeramon camera presets only. It leaves the model scale, opponent camera, ordinary PvP models, PvE, Android, movement and server unchanged. A one-time log records each adjusted local camera preset.

Windows .172 was built and packaged in Docker at `import-artifacts/windows/client-0.0.172/dw2003-0.0.172-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `1434dac7ea5c1877a3f02ffad5d607323cd40081c9a22e632ccd25816f855b2b`; symbols ZIP `bdc5148b6204ac9ef8b9a55f82319a38eeb05a9bc5be0d3cb105bf16f349e184`; versioned checksum file `import-artifacts/windows/SHA256SUMS-windows-0.0.172.txt`. Package checks passed for executable subsystem, manifest and runtime imports. Manual two-Windows framing test pending. Not pushed.

## PvP debug Bk Kimeramon camera and name correction — Windows 0.0.173

The .172 log confirmed the local camera override ran, but the 2× eye-to-target distance still left the Kimeramon close-up filling the viewport. .173 increases that local marked-model camera distance to 8×. The same review found the custom battle name byte string was malformed: it used the wrong first letter, a non-space extended glyph and a lowercase K. It now encodes exactly `Bk Kimeramon`. Both changes are confined to the Windows PvP debug Kimeramon path; opponent framing, model scale, regular battles, Android, movement and server behavior are unchanged.

Windows .173 was built and packaged in Docker at `import-artifacts/windows/client-0.0.173/dw2003-0.0.173-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `9caf8b86488ecb69b0c46a7877091ace6c98b38bfa29843a2cf81b461abb6412`; symbols ZIP `b2fb888e36a2e7ae0a18f4ad25469cece20e11f876a16a32fd93719242c2f7f9`; game `a3c07aa8d4f34a06d9ca07a749c91b1eb87503e8673f98421f1758bae6a6c1ee`; launcher `77abfeed6c0523759b736ba80d5cdf3e1a0d7e2629c0a8505559862d729e835c`. Package GUI/manifest/import checks and ZIP integrity passed. Manual two-Windows framing and rendered-name check pending. Not pushed.

## PvP debug Bk Kimeramon playable camera source — Windows 0.0.174

The .173 log showed that its 8× adjustment was still reading camera data from native model 237. The follow-up screenshot showed the shot framing the opposing Imperialdramon in the foreground while Kimeramon sat behind it. For the local marked debug Kimeramon, .174 now saves the playable leader species that the debug slot replaces and reads that Digimon's normal player camera preset. It removes the artificial 8× distance change. Opponent camera selection and non-debug battles are unchanged. The corrected `Bk Kimeramon` name from .173 is retained.

Windows .174 was built and packaged in Docker at `import-artifacts/windows/client-0.0.174/dw2003-0.0.174-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `6f7e552e0eaa5a1ccf5930c68933df6f682b0a1017eea9859d53cf77fbe79cfe`; symbols ZIP `27a67eb968849055d5acdd527b5a30738d952fb0bda733190bdcb5402f568cd4`; game `b6e8d54412e3bb1e8cf7fb9e308986a567db6e633d2c680b4e381e4bbaad497d`; launcher `6fd818c4acab5f7c0faa34a6f635fd68f3dc219bf78adf4a9351f0b1fae8149c`. Docker package checks and ZIP integrity passed. Manual two-Windows camera comparison pending. Not pushed.

## PvP debug Bk Kimeramon local model size — Windows 0.0.175

The .174 camera retest now uses the replaced playable leader's normal camera, but that framing made the local Kimeramon appear smaller than its opponent copy. .175 sets only the local marked debug model's root scale to the native `0x1000`, matching the opponent copy, and removes the local-only height/depth reduction so battle placement uses native model dimensions too. Camera source and model color are unchanged.

Windows .175 was built and packaged in Docker at `import-artifacts/windows/client-0.0.175/dw2003-0.0.175-windows-x86_64/`; launch `dw2003-launcher.exe` on both test clients. Client ZIP SHA-256 `0bc27a52428f03ca6604f5acbbb8dbbb48e01655bef31ff500db18fe39c0077d`; symbols ZIP `17051e68fc7c6fdd637bdf89e3949c47ceb212d7bcb8dd70fe1e9181c1a0282a`; game `abf1e4967c5e1abc0c0e91a03ff216a1bba135a1ea9cb8d65befc75a0a031775`; launcher `c28b0546a47021d970881cddd1767800f9779ccfdf32ddc780c3999eb134f73d`. Docker package checks and checksum validation passed. Manual two-Windows size/framing confirmation pending. Not pushed.

## PvP debug Bk Kimeramon skills and instant-KO resistance — 0.0.177

The Windows-only O debug roster now exposes Mega Heal (technique ID 185) and Kimera Beam. Kimera Beam keeps the Armageddemon signature animation, displays its custom name/description, and resolves to 9999 damage. The transmitted debug roster marker identifies the skill on both clients, so damage and Mega Heal use the regular PvP action/commit flow. Marked Bk Kimeramon also receives maximum instant-KO resistance and an explicit no-KO result for instant-death rolls, including Soul Plumber, on either side. These rules do not affect ordinary roster members, saved party data, server code, or UDP movement.

Windows .177 was built in Docker and staged at `import-artifacts/windows/client-0.0.177/dw2003-0.0.177-windows-x86_64/`; launch `dw2003-launcher.exe`. Client ZIP SHA-256 `a6cc36196ecbc427e4f7de4d6e47d306205c35562bb72074be04d1239f98e4bc`; symbols ZIP `a0a66453cd131075edbf95c6cf3d922bb83ab49ce841049ccb1049acf53bdc7a`. Android ARMv7 .177 was built in Docker at `import-artifacts/android/dw2003-0.0.177-android-armeabi-v7a.apk`; SHA-256 `b6d363b17e4018a950976ee2540185e573c36a4e5b53696c9a6074ada9e8e32d`. Its package remains `com.al4xdev.dw2003`, versionCode is 177, and signer matches Android .165. Android 64-bit was not built. Build/package checks passed; manual battle testing is pending. The .177 changes are not pushed.

## Proposed next Raider rules — pending Alex's approval

Do not implement these changes until Alex approves them:

1. Player Raider only: when the Defender enters an Inn during a Player Raider hunt, return the Player Raider to the Player Raider's original map and cancel the active hunt. This rule does not apply to the AI Raider.
2. Player Raider only: add a one-hour cooldown for Raider mode. Start it after the Player Raider's battle with a Defender finishes, not when the encounter begins. This cooldown does not apply to the AI Raider.

## Kimera Beam hit guarantee — client 0.0.178

Kimera Beam now bypasses both normal and special accuracy/evasion rolls when the PvP roster marker identifies debug Bk Kimeramon and the selected move is its signature Beam. Other moves and status checks retain their normal rules. The first .178 follow-up treated the KO menu as a turn-lock problem; the user clarified that the menu exists but is invisible. That visual issue was not fixed by .178. The forced-switch state-order edit was reverted for .179.

Docker built Windows .178 and Android ARMv7 .178. Windows ZIP SHA-256: `e0b25d2a25d894d8249186f1e5a63f3440b0c5fd0ec4970340634d06517166d9`; symbols: `b389ca7ed5a2721a5c2bc6332e66568fc966d206adcd150d577a684f63a114ea`; APK SHA-256: `38914c601fd98bd8658b88ca6a1dae90c5a95cdf989ddb902e6f7c36da2e37fc`. The APK signer matched .177. These artifacts remain staged; use .179 for retesting.

## Forced-switch menu visibility fallback — client 0.0.179

The new P4 member/form selectors draw their options only while the shared HUD's `fightstg_p4.cam_on` flag is active. The PvP KO path cuts and rebuilds that scene, so the selector object could be alive while the P4 drawing gate kept its contents invisible. While the local forced-switch state is active, both roster selection and form selection now use the original message-window renderer instead. The renderer remains pinned for the full forced-switch flow even if synchronized HP changes before the replacement animation finishes. Other battle menus keep the new P4 design.

Kimera Beam's no-evade behavior is retained. Built with Docker: Windows .179 and Android ARMv7 (32-bit) .179 only. APK package `com.al4xdev.dw2003`, versionCode 179; its signer matches .178 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates in place. Windows package SHA-256: `8756442e4a60b46e6ea1b36a6a8eb7a1cf96ba74e7528f9be34bda9965fadb03`; symbols: `9e781c44b197a999ee18dc41f5ef2fee641a63f54e9fe3d03f7de82f072e00fb`; APK SHA-256: `5e27cf3d9ec23612729cee6d0b0069fd72a1e390d1167430ae4ca9bc60bec6cf`. Test the forced roster and form windows after a KO, with the opponent waiting, and confirm Kimera Beam hits high-evasion targets. The .179 checkpoint was pushed to `Bk-Kimeramon-Debug`; no server, transport, or movement code changed. Manual gameplay validation remains pending.

## PvP P4 Digivolution and forced-switch menus — client 0.0.180

PvP now selects the P4 renderer for Digivolution, roster replacement after KO, and form selection on both Windows and Android, even if the optional battle-menu launcher toggle is off. The selector entry path starts/re-enters the P4 scene after multiplayer UI cuts, rather than falling back to the legacy message-window menu. Non-PvP battles still honor the existing launcher toggle. No battle protocol, server, movement, or UDP behavior changed.

Built with Docker: Windows x86_64 and Android ARMv7 32-bit .180. Windows client ZIP SHA-256: `0ee463914cb4202139f969e62b1a9953778e48578c441dcf9dca280694606743`; symbols ZIP: `1e2b31fde8fd6b434f90172e3dfdf314b35ea368b0f28b047eab7c63240cac4b`; APK SHA-256: `9583756a4d581ebff99334ad27c498ee9f07eee3998a7848d094586874dc98d2`. APK package is `com.al4xdev.dw2003`, versionCode 180, ABI `armeabi-v7a`, and signing certificate matches .179 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`) for in-place update. ZIP/APK integrity and package metadata checks passed. Artifacts are under `import-artifacts/`. The user confirmed .180 is okay. No server change.

## Remaining multiplayer work

### Investigate: peer disconnect during an attack

Observed: when one player is attacking and the other client force-closes or disconnects, the attacking client crashes. This is not diagnosed or fixed yet. Reproduce on both Raider and Defender roles, collect logs/crash dumps from the attacker and the disconnecting peer, and trace disconnect/timeout handling while an attack animation or battle commit is in flight. The attacker must leave the battle through the existing disconnect-grace/abort flow without crashing, and both clients must finish cleanup and return to their role-appropriate maps. Keep the battle result, turn sync, and normal attack animation behavior intact.

### Pending Alex's approval: Player Raider rules

1. If a Defender enters an Inn during a Player Raider hunt, cancel the hunt and return the Player Raider to its original map. This applies only to a player-controlled Raider; AI Raider behavior stays unchanged.
2. Add a one-hour cooldown to Player Raider mode, starting after that Player Raider's battle with a Defender ends. This does not apply to AI Raider and does not start merely from selecting Raider mode.

Do not implement these two gameplay rules until Alex approves them. After approval, agree how disconnect-aborted battles count toward the cooldown before coding it.

### Client 0.0.180 result

The user confirmed .180 is okay; no further visual-menu fix is pending for this build.

### Completed: synchronized per-turn PvP timeout — Windows 0.0.181

Each authoritative `raid.battle.turn` now starts a 30-second deadline in the server's match state. The server sends the remaining seconds to both clients and sends one timeout event to both when the deadline expires. Each client shows the shared countdown (`D:30s` or `R:30s` down to `1s`) centered above the battle HUD, between the two health-bar areas. A submitted command stops the choice timer while its animation and normal commit/ACK handoff complete; the next authoritative turn starts a fresh 30 seconds. This keeps multi-action speed turns intact and avoids timing out an action that was already submitted.

On timeout, both clients suppress any late command for that turn, consume it without an attack, and move the opposing event to the front of the shared battle queue. The Defender still commits the resulting runtime snapshot and waits for the Raider ACK before either side advances. A network disconnect pauses the remaining turn time and retains the existing separate 60-second reconnect grace.

Docker built Windows client/launcher 0.0.181 and the Windows self-contained server. Client ZIP SHA-256 `cd106b70f8bb9927411de2620f1cb74d79ca81bbab8d30f2bf3d07019072397b`; symbols ZIP `33184c7453c38dfc1284778a2d89af508129822773c648be81d305c6f2130d7c`; server EXE `d3d1143b7ea2e9cfaaa4c8f0f229de84ddd2a66c41d92bd14770579d37ff785e`. The client is under `import-artifacts/windows/client-0.0.181/`; the server is under `multiplayer/server/artifacts/win-x64/`. C# publish and Windows compilation/package checks passed. No Android APK was built, no live two-client gameplay run was performed, and the server has not yet been deployed to the VPS. Older Android clients do not yet parse the timeout event, so timeout testing should use two .181 Windows clients until an Android APK is built.


## Aggregate PvP action damage — Windows 0.0.186

Each completed PvP action now carries one aggregate effective HP loss for the target alongside the existing authoritative runtime snapshot. The value is derived from the active target's HP before and after the full action/combo, so repeated hits are represented by one result and capped at the HP actually removed. The receiving client continues to apply the authoritative snapshot only after the commit arrives; both clients hold their HP-bar display through the commit/ACK handoff. Existing TCP commit relay is reused; no server or movement UDP protocol change.

Docker built the Windows x86_64 client, launcher, and updater as 0.0.186. Package ZIP SHA-256: 078b9fed2043405218a8425df5d8e7fded0b790d5581a2d2cd9370121d940cc6; symbols ZIP: 06ff10983c303f6d5a6074dca5b08cea247603d18265cb8e2940def5890b7916; game EXE: 87b46d12c5d21e832a52294d92aaf1398135134d403e83bf6e4bbfc116a90aaa; launcher EXE: 370e19472955798c5d650cf0d595c51e60385a46971dee58f8c1b8fdcfbad852. Artifacts are in import-artifacts/windows/client-0.0.186/ and the Windows artifact root. Package import/manifest/GUI checks and both ZIP integrity checks passed. No Android build or gameplay session was run; manually test combo HP-bar timing and both attacking roles.


## Local attacker HP bar before remote turn — Windows 0.0.187

The attacking client now releases its locally predicted battle HUD bars during its own action, so the target HP change is visible locally as the action resolves. The non-acting client continues to hold its bars until it receives and applies the Defender-authoritative runtime commit. Its existing commit ACK gate remains in place, so that client cannot start the next turn until the received HP/state snapshot has been applied. This changes the display timing only; command relay, authoritative snapshot, TCP transport, and UDP movement remain unchanged.

Checkpoint 0.0.186 was pushed first to Bk-Kimeramon-Debug as commit a804153. Then Docker built Windows x86_64 client 0.0.187. Client ZIP SHA-256: 7096792618eb2943a540f5f5ec7d83c5c76e04fbdb5794e512391aac57c77b0c; symbols ZIP: a3c6c55e45116e1204df1954e97057bb64bb49343403c9bc628f75f86c17dd91; game EXE: 34681ca50e2434e574aaf92729b5a18f7b16384c1a7c6aedb7c3b43ffe6dc691. Package/manifest/GUI/import and ZIP integrity checks passed. No Android build or two-client gameplay retest yet; compare the attacker's immediate bar against the target's received bar, then verify the target's turn starts after that update.


## Signed PvP HP changes, including heals — Windows 0.0.188

The authoritative battle commit now carries a signed HP delta for every member on both teams. Negative values record HP loss; positive values record healing, including passive and technique healing. The receiving client applies the full authoritative HP snapshot after commit receipt and reports mismatches against the signed deltas. Retries preserve the same six-member result. The attacking client's local bars still update during its action; the other client updates after receiving the commit, and its ACK continues to gate the next turn. The server remains a transparent TCP relay; no server or UDP code changed.

Docker built Windows x86_64 client 0.0.188. Client ZIP SHA-256: a808a02158869492e7af00489a797c13165a5a5bea2f641f49ff17e684d3ca17; symbols ZIP: 65340a603f2f0d185cdc462cd0755dad15d32f42d352524cbd37b56a50d5ffec; game EXE: a239d0d688a0bbfb6f3c13b483e803a99bf0da7099e6701f9d66589070cd3117. Package import/manifest/GUI checks and ZIP integrity checks passed. No Android build or two-client gameplay run yet; retest both attack damage and healing, including passive heal, with two .188 clients.


## PvP authoritative remaining HP — Windows 0.0.189

The existing damage/heal commit and turn order stay in place. Each runtime commit now explicitly carries the active Defender and Raider's absolute remaining HP (`remainingHp`), alongside the six-member state snapshot and signed HP deltas. The receiver validates the two values against the active members in the snapshot, then applies those exact values. After commit application or ACK, each client snaps both displayed HP bars to the committed values before the next turn can proceed. Sender/receiver logs include the remaining HP values for diagnosis. No server or UDP movement changes.

Docker built Windows x86_64 client 0.0.189. Client ZIP SHA-256: `1967eaf8c70cfe9294b2ce155839c78363a3f1fdcf7dd1c0f9cec9281074b05b`; symbols ZIP: `53f2fbef847a2ed6af87976ee08c8d21b639e9fcd3837046fc1c9aa9e0294acd`; game EXE: `79f17e05abd2550ddec0e15e00bb2f42cb271cd7339f5af30d92209d0bba2b1d`; launcher: `8ab2cebed2bea61ec52f1145b0f838e8fffb7242e3deaff76079008a98845c43`. Artifacts are staged in `import-artifacts/windows/client-0.0.189/` and the Windows artifact root. Docker package checks and both ZIP integrity checks passed. The Android ARMv7 build was completed afterward; see the following entry. Two-client gameplay retest remains: test damage, healing, passive healing, and both role directions with .189 clients.


## Android ARMv7 PvP remaining-HP update — 0.0.189

Built the 32-bit Android APK in Docker from the same remaining-HP synchronization change as Windows .189. APK: `import-artifacts/android/dw2003-0.0.189-android-armeabi-v7a.apk`; package `com.al4xdev.dw2003`; versionCode 189; versionName `0.0.189`. Its signing certificate SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches the existing .185 APK, so it installs as an update. APK SHA-256: `fb2f87b05b789a44131089d2dfa40206a80d93cbd0167dfd1931a8aa01d48d6d`. Package/version, signer, and ARMv7 native library checks passed. ARM64 was not built. Two-client PvP retest remains pending.

## Android PvP move briefly missing before PLEASE WAIT — source review only

Nanda reports that Android sometimes appears not to play a move and then shows PLEASE WAIT, while damage still synchronizes. No session logs were attached for this report; no code change or build was made during this review.

The current protocol sends the authoritative `raid.battle.turn` as soon as the Defender selects the next speed-queue event, before that turn owner's command is submitted. The non-owner displays PLEASE WAIT as soon as the turn owner is known. The owner submits its command after its menu closes; the peer replays that command locally, and the Defender runtime commit/ACK gates the next event. Therefore `turn -> PLEASE WAIT -> command/action -> committed HP` is a valid sequence on the waiting peer. Consecutive speed events can also give one role multiple actions before ownership changes. Since damage synchronizes, the command/commit path is completing; this symptom alone does not show a lost move or HP transport failure.

If PLEASE WAIT appears on the client that owns the current turn before its chosen action/animation runs, that is not explained by the intended sequence and needs both clients' logs to isolate. Existing logs can correlate `received PvP turn`, `sent/received PvP command`, `PLEASE WAIT shown/hidden`, `Defender selected/accepted turn`, `sent/applied runtime commit`, and `commit ACK` by turn ID. The turn ownership, event gating, and wait-state logic are shared: the Android ARMv7 build and Windows both compile these game units with `PC_PORT`; there is no separate Android turn/wait implementation in this path. Runtime presentation can still differ with device frame pacing. Review the paired logs before changing the wait/animation barrier, and keep the existing damage commit order intact.

## Forced KO switch shows PLEASE WAIT over the move page; HP bar animation review

The follow-up screenshot narrows the case: after Bk Kimeramon is KO'd and replaced, Android has the incoming Digimon's TECH page open (page 2/2), then PLEASE WAIT appears over it. This path is not exclusive to Bk Kimeramon; any PvP KO forced replacement can enter the same state.

Source review found a direct UI cause. `def_multiplayer_battle_submit_forced_switch()` marks `waiting_for_forced_switch_commit`, and `multiplayer_battle_should_show_wait_notice()` displays PLEASE WAIT unconditionally for that flag before checking turn ownership. It does not check whether the current authoritative turn is still owned locally or whether that turn's 30-second deadline is still valid. Input is separately gated until the forced-switch commit is applied, so the banner can appear over an otherwise valid move page while the client is waiting for that state handoff. Windows and Android share this `PC_PORT` turn/wait path.

There is a timer caveat: the server stops a turn timer when it accepts command 7 (forced switch). Therefore a client-side `turn_timer_active` check alone cannot prove that the prior turn still has time remaining during this handoff. A fix should preserve/read the server's remaining time across the mandatory replacement and suppress only the wait banner when the same local turn is still valid; keep command submission blocked until the replacement commit/ACK completes. If ownership has changed or the timer has expired, show PLEASE WAIT as usual. This also needs to preserve forced replacement and KO/result handling.

The .189 HP synchronization change is the direct reason the received bar has no lerp: `def_multiplayer_battle_consume_hp_bar_sync()` currently sets `hp_from`, `hp_to`, and visible `hp` to the committed value and clears `moving`. `fightstg_hud_update_hp()` already interpolates a changed target over 30 frames. The sync point should set the authoritative target and let the existing bar movement animate from its currently displayed value; when the active party member itself changes, initialize that member's bar from its own HP rather than animating the previous Digimon's bar into the new one. Keep the commit/ACK gate unchanged so the next action still waits for authoritative HP.

No code change or build was made for this follow-up. A paired log would confirm which role owned the active turn and how much server time remained when the replacement commit arrived; the source already confirms the unconditional wait-banner branch and the immediate HP snap.

## Forced-switch wait banner and committed HP-bar lerp

Implemented after checkpoint `7432579` on `Bk-Kimeramon-Debug`. A KO forced switch now preserves the current turn's remaining seconds on both client and server. The server pauses that clock for the mandatory replacement and resumes the same remainder only after the Raider applies and ACKs the authoritative runtime commit. The client keeps the paused timer visible. PLEASE WAIT is suppressed during this handoff only when the current turn still belongs locally, the preserved timer is positive, and no local action/commit has already consumed the turn; controller input remains locked until synchronization completes. Expired turns and peer-owned turns continue to show PLEASE WAIT. The rule applies to any PvP Digimon forced replacement, not only Bk Kimeramon.

The authoritative HP commit no longer snaps an unchanged active member's visible bar. It animates from the currently displayed HP to the committed HP over the existing 30-frame bar movement. When the active member changes, the new member's own HP is initialized immediately so one Digimon's bar never animates into another's. Damage/restore snapshot application and commit ACK ordering are unchanged. The shared `PC_PORT` code path covers Windows and Android; movement UDP is untouched.

Docker built Windows x86_64 client/launcher .190, Android ARMv7 .190, and the self-contained Windows server. Windows client ZIP SHA-256: `25e0806015e71ddce1e7cc23eb40f2cae5cda40ec3ebba39969673d0a44bc6eb`; symbols ZIP: `4ff65c2d7d0c77088f6dc67fc188694e994b845e3e8cec4bfb7b05fb7712ab76`; game EXE: `cb0e314870860fb98e8d63b85628f8c55f16588e68fcfed7df608e071c43ca52`. Android APK `import-artifacts/android/dw2003-0.0.190-android-armeabi-v7a.apk` is package `com.al4xdev.dw2003`, versionCode 190, signed with the same certificate as .189 (`f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d`), so it updates in place; APK SHA-256: `e2f830d4d6daf462c504b05743d13478b4a015b459c0741104ba89f37c457069`. ARM64 was not built. Server EXE is at `multiplayer/server/artifacts/win-x64-0.0.190/dw3-multiplayer-server.exe`, SHA-256 `a39b68267b2db1c368b10199c7808b458dab6994e58afa39d3f4317ea5b26072`. Windows package executable checks, both ZIP integrity checks, artifact checksums, APK version/signer/ABI checks, and server publish completed. Two-client gameplay retest remains pending; deploy the matching server build for timer resume to work.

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

Windows 0.0.197 is built from the first-turn PLEASE WAIT fix. The receiver ACKs after synchronous application of the authoritative runtime snapshot; HUD interpolation stays queued separately. Artifacts are staged under `import-artifacts/windows/`, with the package at `client-0.0.197/package/`; the prior direct Windows files are preserved in `archive-before-0.0.197/`. ZIP hashes are recorded in `SHA256SUMS-windows-0.0.197.txt`. Both paired clients were 0.0.196; the 0.0.197 two-client retest is pending. No server source changed.

The paired Windows 0.0.197 Impact Rush retest still stalled on the first Defender attack. The live log showed the Raider applying the turn-1 snapshot (remaining HP 4911/4422), then receiving repeated duplicate snapshots through sequence 35 with no ACK attempt, followed by the 60-second abort. The remaining ACK gate was `pending_ko_message_mask`; the `.197` log had no KO presentation completion, so the barrier needs to be checked against the active member's actual HP. Windows 0.0.198 now clears only stale KO barrier bits when the active member is alive or the slot is invalid, while preserving the barrier for a real zero-HP KO. Added a one-line barrier/active-HP diagnostic. Docker build and package checks passed. The versioned package is `client-0.0.198/package/`; the currently staged direct `.197` executables were left untouched while the Windows clients remain open. Paired retest is pending; server unchanged.

The Windows 0.0.198 paired retest completed Defender's first Impact Rush: Raider applied the snapshot with KO barrier mask 0 and ACKed turn 1. On turn 2, Raider's command reached Defender and both clients played Impact Rush, but Raider's runtime commit was retried repeatedly without a receive/apply log, then the 60-second transfer timeout fired. This is a different failure from the .197 first-turn ACK barrier. Server relay code accepts generic `raid.*` frames and remains unchanged. Windows 0.0.199 makes the current peer's commit for the active battle/turn eligible even if a sequence watermark advanced unexpectedly, keeps that watermark monotonic, and logs malformed/stale/mismatched commits explicitly. Both Defender and Raider use the same apply-then-ACK path for their owned turns. Docker build and package checks passed; paired gameplay retest is pending. Versioned package is `import-artifacts/windows/client-0.0.199/package/`; direct executables were left untouched while the Windows clients were open.

The Windows .199 retest still stalled on Raider's second-turn commit. The shared client log shows Raider sent `role=raider`, while the commit encoder still wrote the JSON field as the literal `role=defender`; the Defender therefore classified each Raider snapshot as its own role and ignored it. This explains why Defender's first action and ACK worked, but Raider's response never applied. Fixed `dw3_mp_battle_commit_frame` to serialize `commit->role`, so both owners' attacks use the same snapshot/apply/ACK flow. Windows x86_64 .200 was built with Docker and staged under `import-artifacts/windows/client-0.0.200/package/`; ZIP hashes are recorded in `SHA256SUMS-windows-0.0.200.txt`. Package and symbols ZIP integrity and checksum checks passed. Paired .200 gameplay retest is pending. No server changes; direct files remain untouched while clients are open.

Windows .200 testing showed HP snapshots could be accepted while the opponent's HUD still had the previous bar target queued, and the action owner did not reach its own KO event until the receiver ACKed. Tightened the turn barrier: after every committed action (damage or healing), the receiver ACK now waits for the authoritative HP bar interpolation to finish; the next event/turn remains locked until that ACK returns. For lethal commits, the receiver also holds its forced-switch menu until the action owner finishes its KO animation and relays a role/turn/member `raid.battle.ko.ack`. The existing server relay passes this frame without a server change. The regular KO animation still runs before the switch menu, matching single-player order. Windows x86_64 .201 built with Docker; package at `import-artifacts/windows/client-0.0.201/package/`; client ZIP SHA-256 `a383cd6102dbfe42ef4c55c89d4ab073b3410ec94f273e26c973aec1a1126805`, symbols ZIP SHA-256 `5c3b69c7be0f57fa21fb98b25fef759beceea8c59208cfd7d93e4b7a96d5c592`. ZIP/checksum validation passed. Two-client gameplay retest remains pending; Android has not been rebuilt, and the open .200 executables were left untouched.

Windows .201 did not yet contain the final Raider event-queue ordering fix: on a lethal peer action, the forced-switch snapshot could be applied before the Raider-side KO presentation event ran. Windows x86_64 .202 includes that gate. For each action, the owner sends the resulting runtime HP snapshot; the receiver applies it, displays the committed HP change through the HUD interpolation, and only then ACKs. The owner cannot advance its event queue/next action until that ACK arrives, including when a turn has multiple actions. On a KO, the defeated Digimon's death presentation must finish on the other client before its forced-switch menu is released; the local KO animation flow remains the regular battle flow. Added a KO presentation ACK relayed through the existing server; server code/configuration and movement UDP are unchanged. Docker build produced the Windows .202 client and launcher. Package: `import-artifacts/windows/client-0.0.202/package/`; client ZIP SHA-256 `95f67c769d71bf6ae8a46a8121d5b68d9c9b5b2bb58ae6b554c547cfa959ab96`, symbols ZIP SHA-256 `47e74020643797a0979f21a06773caa0ae5601032b2bf094b3674ed3f84b2e7c`. ZIP integrity and checksum validation passed. Paired .202 gameplay verification remains pending; Android was not rebuilt.

## .202 PLEASE WAIT regression and Windows client 0.0.203

The fresh .202 paired log stalled on turn 1. The Defender sent its runtime snapshot and retried it (sequences 7–10); the other client applied the turn-1 snapshot once, but did not send `raid.battle.commit.ack`. No HUD-target-consumed or HP-interpolation-complete callback appeared after the apply log. This isolated the lock to the client-side commit ACK waiting on the HUD animation callback; the relay had passed the repeated snapshots, and movement UDP was not involved.

Removed HP-bar interpolation completion from the network ACK condition. Once the receiver applies the authoritative runtime snapshot, it can ACK and release the next turn; the HUD continues lerping toward the applied HP from battle state. A missed HUD callback can no longer deadlock both clients. Lethal commits still wait for KO-message completion and the peer KO-presentation ACK before forced switch, preserving death-animation-before-switch. No server or movement UDP code changed.

Docker built Windows x86_64 client/launcher/updater .203. Package is `import-artifacts/windows/client-0.0.203/package/`; client ZIP SHA-256 `d4d450a340a315ebd5ffa2aa912d33c7cae5f3b4d21eb97a885159331e018b8f`, symbols ZIP SHA-256 `d5cf06072a70df49bb78b1630095aed59d9987e02947e73c2724bdac4c3b47b4`. Both ZIP integrity and checksum checks passed. Two-client .203 gameplay retest is pending; Android was not rebuilt, and no push was made.

### Android ARMv7 package 0.0.204

Built the Android 32-bit `armeabi-v7a` client from the same code as the .203 Windows ACK-barrier fix. APK: `import-artifacts/android/dw2003-0.0.204-android-armeabi-v7a.apk`; package `com.al4xdev.dw2003`, versionCode 204, versionName `0.0.204`. Its signing certificate SHA-256 `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches .193, so it can update in place. APK SHA-256: `0fb919ba66aa19410eec3f362d73c86b399b6d10daf7430d9848f3df637601f1`. The Android compile needed the Windows-only DigiLab debug roster indices guarded by `_WIN32`; no Android PvP behavior changed. APK build and package/version/ABI/signature/checksum checks passed. Manual Android gameplay retest remains pending.

## DigiLab Bk Kimeramon debug slot: PvP-only model

The Bk Kimeramon DigiLab entry is a Windows-only multiplayer debug partner. It is registered while DigiLab loads only when the multiplayer client is started; no paired opponent is needed to withdraw it. Its saved partner index deliberately keeps the underlying partner record so offline saves and ordinary single-player battles are not rewritten. During PvP roster capture, the marked partner is exchanged as species 237 and the multiplayer battle model hook selects Bk Kimeramon. Therefore, withdrawing it and entering a single-player encounter will show the underlying partner's normal model; use a PvP battle to test the Bk Kimeramon battle model. Android does not register this debug partner. No code change was made for this clarification.

The .203 Windows client and .204 ARMv7 APK were pushed on `Bk-Kimeramon-Debug` in commit `8fdd577`.


## PvP Auto Recover and action commit barrier — Windows .214

The .213 retest still showed PLEASE WAIT after Auto Recover. The remaining blocker was the receiver waiting for the HUD interpolation callback before sending the runtime commit ACK. The callback can be absent or delayed for a passive heal even though authoritative HP/status state has already been applied. The ACK now follows successful runtime snapshot application; the HUD keeps its existing interpolation independently. The KO message/presentation mask still delays ACK until the required KO event finishes. Ordinary attacks, techniques (including heal/buff), multi-hit techniques, and gear Auto Recover all use the same completed-action snapshot/ACK path; each multi-hit action commits after the full action animation. Items remain unavailable in PvP. Server code and movement UDP are unchanged.

Docker built Windows x86_64 client/launcher/updater .214 and staged it at `import-artifacts/windows/client-0.0.214/package/`. Client ZIP SHA-256: `5efe5ec9dcdc1f64b5d4bc6e1ba449d062dc35910ac8b130dd0c200c7635244c`; symbols ZIP SHA-256: `3cd2740d3c1cf203600a19c00d1570b83f424d70494cae80194487951ad6eec3`. Package import checks passed. A paired gameplay retest is pending. Android was not built because the release keystore was unavailable; a debug-signed APK cannot update-install over the existing release-signed package.

## Auto Recover and KO synchronization follow-up — Windows .215

The broad .214 ACK behavior was rolled back to the .213 receiver HP-bar and KO-presentation barrier for ordinary attacks, techniques, buffs/heals, multi-hit actions, and KO events. Auto Recover keeps its role/member/context/serial matching: the receiver ACKs its passive type-6 snapshot only after the matching regen event finishes; the authoritative HP target and normal bar interpolation remain in place. For KO, the action owner now repairs a missing local peer-KO event after receiving the receiver's commit ACK. Completing that KO event sends the peer-presentation ACK even if the commit ACK was already received, and send failures continue retrying independently. This keeps the owner's KO animation ahead of its next event and the defeated client's forced-switch release behind that presentation ACK. No relay/server or movement transport code changed.

Docker built Windows x86_64 .215. Launcher: `import-artifacts/windows/client-0.0.215/package/dw2003-launcher.exe`; game executable: `import-artifacts/windows/client-0.0.215/package/dw2003.exe`. Client ZIP SHA-256: `1f8704f9ec6711c5f8394f04b0ca1e39c3c72ceb9d75d5a552ef79d5bf622e39`; symbols ZIP SHA-256: `bcbc1964b02401cc8142efdb41875e37f7b768c7c39ec33311c0debcd1f4dc4b`. The Docker package checks confirmed GUI subsystem, manifest, and required Windows imports; both ZIP integrity checks passed. Paired KO and Auto Recover gameplay verification is pending. Android was not rebuilt. Nothing was pushed.

## Auto Recover no-op commit ACK — Windows .216

Windows log `/mnt/c/Users/Nanda/AppData/Roaming/dw2003/logs/game.log` shows battle `2881629454`, turn 1: Auto Recover ran on both peers, then the Defender owner sent a regular commit (`passive=0`) with no HP delta and unchanged active members. The receiver applied that snapshot but waited for the HUD HP callback; because no HP bar needed to move, the callback never released the ACK. The owner retried the same commit until the clients closed. This was an ACK/HUD no-op deadlock, not a server or UDP failure.

The receiver now detects a snapshot whose full-party HP and active members match the turn baseline and releases the HP-bar ACK gate without waiting for a nonexistent lerp. Changed HP and member switches still wait for the HUD; passive type-6 regen still waits for its matching animation event. Windows .216 was built in Docker. Launcher: `import-artifacts/windows/client-0.0.216/package/dw2003-launcher.exe`; game: `import-artifacts/windows/client-0.0.216/package/dw2003.exe`. Client ZIP SHA-256: `e0a88f35d9053555c658c4ddedb44d872662a8609193f3c6a49aca81d9d2d71c`; symbols ZIP SHA-256: `a8958288c8da07adc536423a969e7a0d2395bc0f82ca43034e164d57f41343a0`. Package GUI/import checks and ZIP checks passed. Two-client retest remains pending. Android ARMv7 was built afterward; server and UDP were unchanged. Source and notes were pushed in commit `67c5fd7` on `Bk-Kimeramon-Debug`.

Android ARMv7 (.216) was built in Docker from the same source. APK: `import-artifacts/android/dw2003-0.0.216-android-armeabi-v7a.apk`, package `com.al4xdev.dw2003`, versionCode 216, ABI `armeabi-v7a`, SHA-256 `85d6ae88742f609b879664708c593b9ae5aff618e46b537764d4eb129a50fcb8`. Its signer fingerprint `f1c0587b2bb2f88151d5316bbd3438e36c966f52a9ecb9d3cc8de246c8580f7d` matches the existing .204 APK, so it can update-install over that build. Two-client Android gameplay retest remains pending; server and movement UDP are unchanged.
