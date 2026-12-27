# Red Ghost multiplayer rules

## Goal

The multiplayer Raider is the existing Red Ghost encounter with one change: a remote player controls the Red Ghost's field movement instead of the local pursuit AI. Preserve the existing Red Ghost's other behavior and lifecycle.

## Gameplay contract

- Keep the current Red Ghost spawn cadence, lifetime, safe-area exclusions, encounter trigger, battle setup, and transition handling for both kinds of Raider.
- On the target player's game, create a separate player-controlled Red Ghost field actor using the existing actor setup, sprite, movement, and collision behavior. Its controller consumes movement input received from the Raider client. Do not run pathfinding or pursuit AI for this actor. On the Raider client, reuse the local player actor as the visible Red Ghost and keep the field camera focused on that actor.
- Keep the original AI Raider as its own independent actor, state, alert, and lifecycle. It may spawn and attack at the same time as the player-controlled Raider; neither actor replaces or controls the other.
- The target player's game is authoritative for the field map, target position, encounter lifecycle, battle state, and transition state. The VPS relays session messages and does not simulate gameplay.
- The Raider client's local player actor becomes the Red Ghost visually and follows the Defender's authoritative Red Ghost map and position, keeping the camera on the controlled ghost. Movement input is sent to the target player's game. The Defender also sends its avatar's map, position, direction, and field actor ID to the Raider as `raid.target` frames so the Defender avatar can be rendered there.
- On the Raider client, the local ghost predicts movement while input is held and reconciles to acknowledged Defender authority after a short idle window. The Defender avatar proxy uses recent receive-timestamped poses and bounded extrapolation. The Raider client's own avatar is tinted red and receives a blue `TARGET FOUND` banner; the Defender retains the red `RED GHOST APPROACH` alert. These changes do not alter AI Raider spawning or rendering.
- The Raider-side Defender proxy follows FIELDSTG walk and idle animation states based on successive `raid.target` positions. When changing maps, discard Raider-side notice pointers from the old heap before creating or running objects in the new map heap. This prevents a stale `TARGET FOUND` notice from being run after a transition.
- When the target enters an unrelated battle or starts a map transition, hide the player-controlled Red Ghost on both clients and stop applying movement input. Keep that multiplayer transport alive while the target is away from the field.
- When the Defender returns to a normal field on a different map, the Raider client follows to that exact internal map and searches for a free nearby tile around the Defender for the player Raider. It then resumes from the authoritative Red Ghost pose near the Defender. This placement applies only to the player Raider; AI Raider spawn behavior is unchanged. `safe` states for Inns and Submarimon suspend the field actors without teleporting the Raider client into those areas; resume only after the Defender returns to a normal field.
- After the target returns to an interactive field, re-create or reveal the player-controlled Red Ghost near the target using the existing rejoin spawn behavior. This is a direct rejoin/teleport; do not pathfind across maps or battles.
- If the player-controlled Red Ghost reaches the target, it only triggers the existing AI-handled Red Ghost battle. Keep the Defender's currently active Digimon party; use the AI Raider's current enemy roster and battle control. Do not add a networked battle simulation.
- When that contact starts battle, close the multiplayer socket and despawn only the player-controlled actor. After battle returns to field, both clients automatically open a fresh connection and re-enter ordinary matchmaking. Do not resume the old match or add a reconnect grace period.
- Contact order is resolved by the existing AI Raider frame running before the player-controlled Raider frame. If the AI Raider touches the target first, its AI battle owns the encounter; suspend the player-controlled actor across the battle and keep its multiplayer transport alive. Resume the player actor afterward. AI state must never stop or reset the player session.
- If the target enters an inn, the Velvet Room, or uses Submarimon, send `raid.state` with phase `safe` and suspend the player-controlled actor. Keep the transport open. Resume the actor and send field state after the target returns to a normal field map.
- Field actors are visible only when both clients report the same internal map ID. On a normal Defender map transition, the Raider client uses the relayed map and avatar pose to follow to that map before resuming actor display. A `safe` Inn/Submarimon phase never triggers that teleport.
- On either peer or local transport disconnect, clients close stale transport state and retry matchmaking with a fresh WebSocket after a short delay. Failed connection attempts back off before retry; old sessions are not resumed.
- The AI Raider and player-controlled Raider have separate actor state, alert state, movement/controller paths, and cleanup. They share only the game's existing Red Ghost battle engine and its AI-controlled enemy roster when contact starts battle.

## Platform behavior

- Keep Windows and Android on their native runtime paths. Windows uses its Windows transport adapter and normal PC game loop. Android uses its Android app/JNI transport adapter and Android game loop. Share only the platform-neutral protocol and gameplay rules.
- Network work must not block either game's frame loop. Deliver transport events to the game thread before touching FIELDSTG actors.
- Do not expose rooms or room codes to players. Players choose to be available as a target (Defender) or search for a target (Raider); the server automatically pairs a searching Raider with an available Defender. A Raider may enter during ordinary field gameplay like the AI Raider.
- The chosen role is sent automatically during the WebSocket handshake. No account, token copying, room code entry, or Windows logon authentication is part of normal gameplay. When a Raider disconnects, that raid ends and the Defender remains available for the next Raider; the Raider must enter matchmaking again. When a Defender disconnects, its current Raider is disconnected too.
- For the prototype, clients may use plain `ws://`; use `wss://` when TLS is configured for tests outside a trusted network.

## Current prototype rules

- There are no rooms, room codes, or manual pairing steps. A Defender makes their game available; a Raider joins matchmaking. The server pairs the first waiting clients with opposite roles.
- The player-controlled Raider is a separate field actor from the local AI Raider. It uses player input instead of pathfinding, and both Raiders may be present at once.
- The Defender's game is authoritative for the map, target position, collisions, safe areas, transitions, and encounter lifecycle. The Raider client uses its local player actor as the Red Ghost, follows authoritative pose updates, and sends directional input. The Defender also relays its avatar pose in `raid.target` frames. The server only matches clients and relays frames.
- Player Raider contact only triggers the existing AI-controlled Red Ghost encounter. The Defender keeps their current Digimon party; enemies use the AI Raider roster.
- A player Raider contact battle closes the current WebSocket; both clients automatically re-enter matchmaking after returning to field.
- If the AI Raider contacts first, the AI battle proceeds independently. The player Raider actor pauses and resumes after battle; AI cleanup must not close the player multiplayer transport.
- Hide/suspend the player Raider during normal battles, map transitions, Inns, the Velvet Room, and Submarimon. Keep the transport open in safe areas and resume the actor after the Defender returns to a normal field.
- Either peer or transport may disconnect. Clients retry ordinary matchmaking on a fresh connection; there is no old-session grace period.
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

### Current analysis

- `.74` shows that suppressing position correction during active movement is not enough by itself. Raider input, prediction, and Defender authority still diverge while movement is held; the Windows samples cannot isolate whether collision or movement tick/speed differences are responsible.
- Keep the improved Defender proxy interpolation from `.73` intact. No additional code fix has been written for this finding; compare the Windows prediction with the Defender authority log before choosing the next change.

### Next paired check

- Keep Android as Defender and Windows as Raider. Export both clients' logs from the same session, including the Android authority position/input/lease/ACK samples. If practical, include a short held movement on open ground and beside a tree or wall so the authority coordinates can distinguish a collision block from a client prediction/render issue.

## Pull and start the Windows VPS server

The repository is a shallow sparse checkout on the VPS. Keep the source directory and branch used during the initial setup:

```powershell
$ErrorActionPreference = 'Stop'
$root = 'C:\DW3Multiplayer'
$repo = Join-Path $root 'source'
$project = Join-Path $repo 'multiplayer\server\src\Dw3.Multiplayer.Server\Dw3.Multiplayer.Server.csproj'
$stage = Join-Path $root 'publish-new'
$live = Join-Path $root 'publish'

git -C $repo pull --ff-only origin multiplayer-prototype
if ($LASTEXITCODE -ne 0) { throw 'Git pull gagal.' }

dotnet publish $project `
  --configuration Release `
  --runtime win-x64 `
  --self-contained true `
  --property:PublishSingleFile=true `
  --property:IncludeNativeLibrariesForSelfExtract=true `
  --output $stage
if ($LASTEXITCODE -ne 0) { throw 'Publish server gagal.' }
```

To update an existing deployment, stop the old process, back up its executable, and copy the newly published executable into the live directory:

```powershell
$exe = Join-Path $live 'dw3-multiplayer-server.exe'
$newExe = Join-Path $stage 'dw3-multiplayer-server.exe'

Stop-Process -Name 'dw3-multiplayer-server' -Force -ErrorAction SilentlyContinue
if (Test-Path $exe) {
    Copy-Item $exe "$exe.bak-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
}
Copy-Item $newExe $exe -Force
```

Open TCP 7443 in Windows Firewall (run PowerShell as Administrator) and in the VPS provider firewall:

```powershell
$ruleName = 'DW3MultiplayerWSS7443'
if (-not (Get-NetFirewallRule -Name $ruleName -ErrorAction SilentlyContinue)) {
    New-NetFirewallRule `
      -Name $ruleName `
      -DisplayName 'DW3 Multiplayer TCP 7443' `
      -Direction Inbound `
      -Protocol TCP `
      -LocalPort 7443 `
      -Action Allow `
      -Profile Any
}
```

No certificate or port 80 is required for the prototype's plain WebSocket mode. Start the server in HTTP mode and leave that PowerShell window running:

```powershell
Set-Location $live
$env:ASPNETCORE_URLS = 'http://0.0.0.0:7443'
$env:ASPNETCORE_ENVIRONMENT = 'Production'
.\dw3-multiplayer-server.exe
```

From another PowerShell window, verify the local health endpoint and public port:

```powershell
Invoke-RestMethod 'http://127.0.0.1:7443/healthz'
Test-NetConnection 38.47.176.12 -Port 7443
```

On each client, set `multiplayer.server` in `settings.json` to `ws://38.47.176.12:7443/ws/raid`, then choose `Defender` or `Raider` in the launcher. Install the updated Windows game executable or Android 0.0.51 APK so the client has plain `ws://` support.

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
6. AI Raider and player-controlled Raider remain independent and can both appear/attack. Offline AI Raider behavior remains unchanged when no multiplayer session is active.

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
