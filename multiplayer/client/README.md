# DW3 multiplayer game client

The Windows and Android game clients use the same C protocol and game actor rules. Windows uses a background WinHTTP WebSocket worker; Android uses a Java `SSLSocket` WSS bridge and passes queued events through JNI. Neither transport blocks FIELDSTG's frame loop.

## Matchmaking

The launcher stores `multiplayer.role` (`off`, `defender`, or `raider`) and `multiplayer.server` in `settings.json`. The server value is a WSS URL such as `wss://host:7443/ws/raid`. There are no room codes or player-visible tokens. Select Defender on the target build and Raider on the attacking build; the server pairs the first waiting players.

## Prototype boundary

- The Defender's game owns map, actor collision, safe-area, transition, and contact-battle decisions.
- The Raider client renders a local proxy and sends field direction input. It does not simulate the target's battle.
- Player-controlled and AI Raiders are independent. Either can contact first; multiplayer cleanup removes only the player-controlled actor and leaves the AI's existing lifecycle intact.
- A disconnect ends the match. The client does not reconnect automatically.

Do not store account credentials, player saves, or private certificate material in this folder.
