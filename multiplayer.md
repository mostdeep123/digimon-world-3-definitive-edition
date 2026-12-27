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
