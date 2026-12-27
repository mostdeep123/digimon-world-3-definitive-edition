# Red Ghost multiplayer rules

## Goal

The multiplayer Raider is the existing Red Ghost encounter with one change: a remote player controls the Red Ghost's field movement instead of the local pursuit AI. Preserve the existing Red Ghost's other behavior and lifecycle.

## Gameplay contract

- Keep the current Red Ghost spawn cadence, lifetime, safe-area exclusions, encounter trigger, battle setup, and transition handling for both kinds of Raider.
- On the target player's game, create a separate player-controlled Red Ghost field actor using the existing actor setup, sprite, movement, and collision behavior. Its controller consumes movement input received from the Raider client. Do not run pathfinding or pursuit AI for this actor. On the Raider client, reuse the local player actor as the visible Red Ghost and keep the field camera focused on that actor.
- Keep the original AI Raider as its own independent actor, state, alert, and lifecycle. It may spawn and attack at the same time as the player-controlled Raider; neither actor replaces or controls the other.
- The target player's game is authoritative for the field map, target position, encounter lifecycle, battle state, and transition state. The VPS relays session messages and does not simulate gameplay.
- The Raider client's local player actor becomes the Red Ghost visually and follows the Defender's authoritative Red Ghost map and position, keeping the camera on the controlled ghost. Movement input is sent to the target player's game. The Defender also sends its avatar's map, position, direction, and field actor ID to the Raider as `raid.target` frames so the Defender avatar can be rendered there.
- On the Raider client, the local ghost predicts movement while input is held and waits through a short idle window before reconciling to Defender authority. The Defender avatar proxy projects two field ticks forward using recent pose samples to reduce visible network delay. The Raider client's own avatar is tinted red and receives a blue `TARGET FOUND` banner; the Defender retains the red `RED GHOST APPROACH` alert. These changes do not alter AI Raider spawning or rendering.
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
- Build `0.0.64` is the current Windows and Android test build. It includes Raider-side local movement prediction, animated Defender proxy walk/idle state and pose projection, a red player Raider with a blue `TARGET FOUND` banner, old-map notice pointer cleanup, paired-only random encounter suppression, Defender avatar pose actor-ID fallback, and normal-map teleport/rejoin with nearby free-tile placement for the player Raider. AI Raider spawning/rendering remains unchanged; Inn/Submarimon safe behavior is preserved. Runtime behavior still needs paired confirmation.
