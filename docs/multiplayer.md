# Multiplayer Red Ghost: architecture and implementation plan

Status: design note for the `multiplayer-red-ghost` branch  
Scope: let one player raid another player's live game world through the Red Ghost actor  
Server target: isolated Windows Server 2012 R2 experiment; the game client remains Windows/Android

## Goal and first playable slice

Player A joins as the raider. Player B opens a world as the defender. The server matches both clients and relays a session. The defender's game owns the live map and applies the Raider's movement through its normal FIELDSTG actor and collision code. The invader sees the defender's player and the authoritative Raider state as remote entities. Contact starts a shared raid battle in a later phase.

Start with a private, two-client test room and one map. The first playable slice synchronizes a remote ghost trail and proves identity, map compatibility, timing, and disconnect handling. Next, make the remote player control the Red Ghost actor on the defender's client. Defer network battles until field synchronization is stable.

The server is a matchmaker and relay. It does not run the PS1 game, load game assets, own a memory card, or decide the result of a game simulation. The defender's running game is the authority for its map, collision, player location, and local actor lifecycle. This is a private prototype trust model, not cheat resistant.

## Current code architecture

### Local Ghost

- `src/fieldstg/fieldstg_ghost.h` defines `FieldstgGhostSample` (28 bytes) and the Local Ghost API. A sample currently stores fixed point player `x/y`, direction, game tick timestamp, `frame_file`, and frame offsets.
- The implementation lives in `src/fieldstg/fieldstg_80087DB0.c`, not a separate ghost source file. `fieldstg_ghost_record_local_sample()` records the player actor; samples are grouped by map in `FieldstgGhostMapStorage`. The current in-memory limit is five tracks per map and 1,800 samples in the active recording.
- `fieldstg_ghost_playback_update()` advances local tracks by game ticks. The actor draw hook uses playback samples and local game assets to decode and render the animated ghost. Playback is passive: it does not collide, drive AI, or start a battle.
- `src/fieldstg/fieldstg_ghost_state.h` describes map/recording/playback state. `port/game/fieldstg_ghost_state.c` keeps it outside the replaceable FIELDSTG overlay and resets it on savestate load. This separation is valuable for network state too: overlay actor pointers must not be retained across map or battle heap replacement.
- The current Local Ghost state is process memory. `FieldstgGhostSample` has no player identity, map ID, protocol version, sequence number, or transport framing. `frame_file` is an in-game resource reference, not a safe cross-version network identity.

### AI Raider / Red Ghost

- `port/game/definitive_raider.c` implements one `static RaiderState raider`. It stores `FieldstgActor *actor` and `FieldstgActor *target`, route/cache data, and invasion/battle lifecycle flags. Those pointers are local to one process and one actor heap.
- `def_raider_frame()` is called from the PC port's FIELDSTG camera update in `src/fieldstg/fieldstg_80087DB0.c`. It checks gameplay state, times the invasion, creates an actor, and advances its pursuit. `raider_pursuit_control()` routes through ordinary actor movement/collision and bounded BFS recovery.
- `raider_start_battle()` calls the game's battle start, prepares a roster and seed locally, then uses `RAIDER_BATTLE_SENTINEL` plus `raider_battle_flag` to keep the encounter distinct from story battle index 1. `def_raider_battle_end()`, map transition, reset, and savestate hooks clear or disarm local pointers.
- The actor animation, collision, map transitions, and battle result are currently all local decisions. There is one Raider per process, and its target is the local player actor.
- The launcher persists the `ai_raider` option and `game_mods.c` maps it to `port_mod_ai_raider`. This setting can gate the multiplayer feature, but it is not a multiplayer identity or session state.

### Existing networking

`launcher/cloud.c` and the Android `HttpURLConnection` bridge handle account/save requests. Those calls are synchronous application operations and should not be invoked from FIELDSTG frame, movement, or rendering callbacks. No multiplayer transport, connection lifecycle, replicated entity IDs, or snapshot interpolation exists in the game runtime today.

## Proposed runtime boundaries

Keep the existing actor and battle code as the local gameplay adapter. Add a transport/session layer beside it, and pass bounded data snapshots between the network worker and the game thread.

Suggested new areas (names are provisional):

- `port/game/multiplayer_protocol.h`: wire message IDs, version, limits, and serializable value types only.
- `port/game/multiplayer_client.c`: session state, queues, sequencing, and platform transport adapter. Network I/O runs on a worker, never on the game frame thread.
- `port/game/raider_session.c`: map/session rules and conversion between replicated Raider values and the local FIELDSTG actor.
- `server/multiplayer/`: small matchmaker/relay service, independent of game data and memory-card contents.

Split today's Raider state conceptually into:

- `RaiderNetState`: entity/session IDs, map epoch and map ID, owner/role, sequence/tick, fixed-point position, direction, animation intent, and battle phase/seed. It contains no pointers and has a defined serialized format.
- `RaiderRuntime`: local actor pointer, target pointer, message window, decoded animation buffers, terrain probes, collision cache, and BFS arrays. It is reconstructed locally and never sent on the wire.

Do not turn the existing `FieldstgGhostSample` into a packet ABI. Define a versioned network sample separately. Send semantic actor/animation identifiers that every client resolves using its own game assets; do not send process addresses or assume `frame_file` has meaning across builds.

## Session and authority model

1. A client authenticates and advertises protocol version, game build ID, platform, and feature capability.
2. A defender creates a private room or opts into a queue. An invader requests a raid. The server matches only compatible protocol/build versions and returns a short-lived session ID and role.
3. The server relays messages between the two clients over a persistent connection. It checks message size, room membership, sequence, rate, and lease; it does not simulate the game.
4. The defender's game is authority for the target world. It accepts invader intent, checks session/map epoch and rate, then drives its local Raider actor through the existing movement/collision path.
5. The defender publishes authoritative snapshots/events. The invader renders remote entities from those snapshots and interpolates between recent samples. Late, duplicated, or old-map packets are discarded.
6. A disconnect pauses or ends the raid cleanly. It must not leave actor pointers active or alter the defender's save unless an explicit, validated battle result is applied.

This host-authority relay is suitable for an invite-only experiment. Before public matchmaking or rewards, move validation/authority to a trusted service or design anti-cheat and rollback rules; a client-hosted world can lie about collision and battle results.

## Wire protocol outline

Every message starts with `protocol_version`, `message_type`, `session_id`, `sender_id`, `sequence`, and a server/session tick. Payloads have strict maximum sizes and explicit integer widths/endianness.

Initial message types:

- `hello` / `hello_ack`: protocol and game build compatibility, auth, and heartbeat interval.
- `room_create`, `raid_queue`, `match_found`, `leave`: matchmaking and lifecycle.
- `world_state`: defender map ID, map epoch, player entity ID, fixed-point position/direction, and active actor state.
- `ghost_samples`: bounded batch of semantic movement/animation samples with their map ID, timebase, and sequence range.
- `raider_intent`: invader movement/action intent only; never accept arbitrary final position as truth.
- `raider_snapshot`: defender-authoritative Raider position, direction, state, and sequence.
- `map_transition`, `battle_start`, `battle_input`, `battle_snapshot`, `battle_end`: reserved for later milestones; battle messages include a unique battle session ID and deterministic seed.

Use a monotonic per-session sequence and map epoch so packets from a prior transition cannot revive an actor. Clamp and validate coordinates against current map dimensions before touching game arrays. Enforce a message cap and sample cap on both server and client.

## Concrete source entry points

| Need | Existing entry point | Planned change |
|---|---|---|
| Capture local movement | `fieldstg_ghost_record_local_sample()` in `src/fieldstg/fieldstg_80087DB0.c` | Publish a compact sample to a bounded outgoing queue at a fixed cadence; never send from the renderer. |
| Store/replay local samples | `FieldstgGhostMapStorage` and `fieldstg_ghost_playback_update()` in `src/fieldstg/fieldstg_80087DB0.c` | Keep as local playback. Add separate remote tracks keyed by entity/session and map epoch, or adapt the renderer to consume a shared read-only sample provider. |
| Render ghost actor | PC_PORT draw path in `src/fieldstg/fieldstg_80087DB0.c` near the `fieldstg_ghost_get_playback_sample_at()` calls | Resolve remote semantic animation to local assets and interpolate buffered snapshots. Preserve no-collision behavior for ghost-only mode. |
| Raider frame lifecycle | `def_raider_frame()` and its FIELDSTG camera call in `src/fieldstg/fieldstg_80087DB0.c` | Poll an immutable session snapshot once per frame; drive a remote-controlled intent mode without doing socket I/O. Keep the current offline AI path unchanged. |
| Raider movement/collision | `raider_pursuit_control()` in `port/game/definitive_raider.c` | Refactor control source behind an intent interface (local AI or remote input). Keep final movement and collision validation in defender's local game. |
| Raider creation/end | `raider_spawn()`, `raider_end()`, `def_raider_reset()` in `port/game/definitive_raider.c` | Add session/entity IDs and explicit session start/end. Clear session and disarm pointers before map/battle heap transitions. |
| Battle entry/exit | `raider_start_battle()`, `def_raider_battle_end()`, and `src/wfightmn/wfightmn_800A6440.c` hooks | Later: define battle ownership and input/result protocol. Do not send the internal sentinel as a public battle identity. |
| Configuration | `launcher/cfg.h`, `launcher/cfg.c`, `launcher/main.c`, `launcher/main_android.c` | Add opt-in multiplayer, server URL, privacy/queue controls, and connection status. Never block UI/game thread during connect. |
| Built-in mod | `port/game/game_mods.c` `ai_raider` entry | Extend only after the transport/session API exists; retain an offline AI setting and add explicit multiplayer role/session options. |
| Cloud transport reference | `launcher/cloud.c`, Android bridge in `android/android_entry.c` | Reuse auth conventions only. Do not reuse cloud save request functions for realtime messages. |

All new game hooks must remain inside the existing host-port guard boundary so PS1 builds do not gain network or Raider symbols. Preserve the current PS1 binary contract.

## Phased implementation plan

### Phase 0: contract and test harness

- Lock the session roles, wire format, version/build handshake, coordinate units, tick timebase, and disconnect behavior.
- Add protocol encode/decode tests and malformed-packet tests without linking them into game overlays.
- Add a local loopback relay that can drop, delay, duplicate, and reorder packets. Keep private save data out of the protocol.

### Phase 1: remote ghost sync

- Connect two clients to a private room and send bounded movement/animation sample batches.
- Show the remote participant as a passive ghost in the defender's current map. Reject stale map epochs and unsupported build IDs.
- Measure latency and jitter; tune interpolation and sample rate without allocating from per-frame render code.
- Keep Local Ghost recording/playback available offline and verify resets on map/savestate transitions.

### Phase 2: remote Red Ghost control

- Add a session-controlled intent source to the existing Raider actor. The invader sends desired direction/action; defender applies movement/collision and publishes snapshots.
- Add spawn/ownership events and make actor teardown idempotent for disconnect, map transition, battle start, and reset.
- Test one map, then map transitions and disconnects. Keep battle trigger disabled until both clients agree on the same authoritative contact event.

### Phase 3: raid battle

- Specify who owns the battle and whether the invader controls an enemy, joins as a party, or only initiates an NPC challenge. This is a product/gameplay decision, not implied by the current Raider code.
- Give each battle a network session ID and seed. Decide whether battle uses server-relayed inputs, lockstep, or a host-authoritative snapshot model; do not assume local RNG state produces matching results.
- Apply save rewards/losses only once, from a validated battle-end event with idempotency key and save backup. Define host disconnect behavior.

### Phase 4: broader rollout

- Add public matchmaking, account limits, abuse controls, version migration, metrics, and operational monitoring only after private-room tests.
- Consider trusted authority for competitive results. Keep private test server settings and credentials out of source and launcher defaults.

## Temporary server on Windows Server 2012 R2

For the experiment, run a separate relay/matchmaking process on the Windows Server 2012 R2 host. Keep the service stateless apart from short-lived room/session state, use TLS 1.2, and expose only the relay port needed by the clients. Start in an isolated LAN/VPN with private rooms; do not put save files or game assets on the server.

If using .NET Framework for the prototype, Microsoft lists .NET Framework 4.8 as installable on Windows Server 2012 R2. The operating system itself is out of support (extended support ended October 10, 2023; the final listed ESU year ended October 14, 2026), so treat this as a temporary isolated test host and keep the protocol/server portable to a supported OS. Sources: [Microsoft .NET Framework system requirements](https://learn.microsoft.com/en-gb/dotnet/framework/get-started/system-requirements), [Windows Server 2012 R2 lifecycle](https://learn.microsoft.com/en-us/lifecycle/products/windows-server-2012-r2).

## Initial acceptance checks

- Two clients with matching protocol/build can create/join a private room and see disconnect/rejoin behavior without freezing the game loop.
- A remote ghost appears on the correct map, follows the incoming sample timeline, and disappears on leave/map epoch change.
- Invader intent cannot move the Raider through defender collision or bounds checks.
- No network worker mutates FIELDSTG objects or follows a `FieldstgActor *` across a heap transition.
- Packet fuzz/oversize/old-sequence cases are rejected and do not crash either client.
- Offline Local Ghost and AI Raider continue to work when multiplayer is disabled.
- Windows and Android build; PS1 check remains unaffected by all networking hooks.
