# DW3 multiplayer game client

The Windows and Android game clients use the same C protocol and game actor rules. Windows uses a background WinHTTP WebSocket worker; Android uses a Java socket bridge and passes queued events through JNI. Both accept `ws://` and `wss://`; plain WS is for trusted prototype testing only. Neither transport blocks FIELDSTG's frame loop.

## Matchmaking

The launcher stores `multiplayer.role` (`off`, `defender`, or `raider`) and `multiplayer.server` in `settings.json`. The server value may be a WS URL such as `ws://host:7443/ws/raid` for prototype testing, or WSS when TLS is configured. There are no room codes or player-visible tokens. Select Defender on the target build and Raider on the attacking build; the server pairs the first waiting players.

## Prototype boundary

- The Defender's game owns map, actor collision, safe-area, transition, and contact-battle decisions.
- The Raider client renders a local proxy and sends field direction input. A same-map proxy requires equal internal map IDs on both clients.
- Player-controlled and AI Raiders have independent actors, state, alerts, and cleanup. AI contact pauses the player actor through battle without stopping its transport.
- Player Raider contact only triggers the existing AI-controlled Red Ghost battle. The Defender keeps the currently active Digimon party; enemies use the AI Raider roster.
- During Inn, Velvet Room, and Submarimon safe states, the actor is suspended while transport stays open. It resumes on a normal field map.
- Contact battle closes the current socket. After returning to field, clients reconnect using a fresh WebSocket and ordinary matchmaking; there is no grace period for the old match.
- A peer or socket disconnect closes local transport state and schedules another matchmaking attempt. Clients retry after a short delay, then back off if opening a transport fails; reconnecting creates a new match rather than resuming the old one.

Do not store account credentials, player saves, or private certificate material in this folder.
