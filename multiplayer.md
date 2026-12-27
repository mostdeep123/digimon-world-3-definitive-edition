# Red Ghost multiplayer rules

## Goal

The multiplayer Raider is the existing Red Ghost encounter with one change: a remote player controls the Red Ghost's field movement instead of the local pursuit AI. Preserve the existing Red Ghost's other behavior and lifecycle.

## Gameplay contract

- Keep the current Red Ghost spawn cadence, lifetime, safe-area exclusions, encounter trigger, battle setup, and transition handling for both kinds of Raider.
- On the target player's game, create a separate player-controlled Red Ghost field actor using the existing actor setup, sprite, movement, and collision behavior. Its controller consumes movement input received from the Raider client. Do not run pathfinding or pursuit AI for this actor.
- Keep the original AI Raider as its own independent actor and state. It may spawn and attack at the same time as the player-controlled Raider; neither actor replaces or controls the other.
- The target player's game is authoritative for the field map, target position, encounter lifecycle, battle state, and transition state. The VPS relays session messages and does not simulate gameplay.
- The Raider client shows a local visual proxy of its Red Ghost. It follows the target's authoritative map and position updates; movement input is sent to the target player's game.
- When the target enters an unrelated battle or starts a map transition, hide the player-controlled Red Ghost on both clients and stop applying movement input. Keep that multiplayer session alive while the target is away from the field.
- After the target returns to an interactive field, re-create or reveal the player-controlled Red Ghost near the target using the existing rejoin spawn behavior. This is a direct rejoin/teleport; do not pathfind across maps or battles.
- If the player-controlled Red Ghost reaches the target and contact starts a Red Ghost battle, close that multiplayer session and despawn only its actor before starting the existing AI-handled Red Ghost battle. An independently active AI Raider follows its already-implemented battle/transition lifecycle and is not removed by multiplayer cleanup.
- Contact order is resolved by the existing AI Raider frame running before the player-controlled Raider frame. If the AI Raider touches the target first, disconnect and despawn only the player-controlled Raider. Do not despawn, pause, or otherwise alter the AI Raider because of multiplayer cleanup; it continues through the existing AI contact-battle and despawn rules unchanged.
- If the target enters an inn or uses Submarimon, close the multiplayer session and despawn the player-controlled actor. Do not respawn it after the target leaves the safe area.
- If the Raider disconnects, close the multiplayer session and despawn its actor immediately. Do not allow a reconnect grace period or resume that session.
- The current Red Ghost contact battle continues to use the existing local encounter setup. Multiplayer prototype synchronization covers the field actor and lifecycle, not a networked battle simulation.

## Platform behavior

- Keep Windows and Android on their native runtime paths. Windows uses its Windows transport adapter and normal PC game loop. Android uses its Android app/JNI transport adapter and Android game loop. Share only the platform-neutral protocol and gameplay rules.
- Network work must not block either game's frame loop. Deliver transport events to the game thread before touching FIELDSTG actors.
- Do not expose rooms or room codes to players. Players choose to be available as a target (Defender) or search for a target (Raider); the server automatically pairs a searching Raider with an available Defender. A Raider may enter during ordinary field gameplay like the AI Raider.
- The chosen role is sent automatically during the WebSocket handshake. No account, token copying, room code entry, or Windows logon authentication is part of normal gameplay. When a Raider disconnects, that raid ends and the Defender remains available for the next Raider; the Raider must enter matchmaking again. When a Defender disconnects, its current Raider is disconnected too.
- For the prototype, clients may use plain `ws://`; use `wss://` when TLS is configured for tests outside a trusted network.

## Current prototype rules

- There are no rooms, room codes, or manual pairing steps. A Defender makes their game available; a Raider joins matchmaking. The server pairs the first waiting clients with opposite roles.
- The player-controlled Raider is a separate field actor from the local AI Raider. It uses player input instead of pathfinding, and both Raiders may be present at once.
- The Defender's game is authoritative for the map, target position, collisions, safe areas, transitions, and encounter lifecycle. The Raider client displays a proxy and sends directional input; the server only matches clients and relays frames.
- If the player Raider reaches the target, close and despawn that player session before the existing local AI-handled Red Ghost battle. Do not turn this prototype into a networked battle.
- If the AI Raider contacts first, disconnect and despawn only the player Raider. Preserve the AI Raider's existing battle and despawn behavior.
- Hide the player Raider while the target is in a normal battle or map transition. Rejoin near the target after they return to an interactive field. Entering an Inn or using Submarimon disconnects and despawns the player Raider permanently for that session.
- If either player disconnects, end the current raid without a reconnect grace period. A disconnected Raider must enter matchmaking again; a connected Defender stays available for another Raider.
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
