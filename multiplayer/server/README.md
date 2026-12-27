# DW3 multiplayer prototype server

This folder contains the relay and automatic matchmaking service for the Red Ghost prototype. Players do not create rooms, share room codes, or handle tokens. A Defender makes their game available as a target; a Raider enters the search queue. The server pairs one waiting Raider with one waiting Defender and relays bounded JSON frames between their game clients.

## Protocol v1

- `GET /healthz` reports active matches and waiting player counts.
- `GET /ws/raid` upgrades to WebSocket. The client sends `{ "type":"auth", "protocolVersion":1, "role":"defender" }` or the same with `"raider"` as its first text frame.
- The server replies with `auth.ok`. If no opponent is available, it replies `match.waiting`. When paired, both peers receive `match.ready` with the opponent role.
- Authenticated peers may send text frames whose `type` begins with `raid.`. The server relays these unchanged and limits each frame to 8 KiB.
- If the Raider disconnects, that raid ends and the Defender stays connected and available for the next Raider. Clients may either wait on that Defender socket or reconnect; there is no reconnect grace period for the old match.
- If the Defender disconnects, the current match ends and the Raider connection closes. Updated game clients may open fresh sockets and re-enter ordinary matchmaking after field battle resumes; the server does not resume the old match.
- `raid.state` frames, including phase `safe`, are relayed unchanged. Inn/Submarimon suspension and actor resumption are client behavior; no server simulation is involved.
- `raid.target` frames carry the Defender avatar's authoritative map, position, and direction to the Raider client. They are relayed unchanged like other `raid.*` frames.
- Clients may retry matchmaking after any peer or transport disconnect by opening a fresh WebSocket. This uses the existing auth and queue behavior and does not resume an old match.

The server does not simulate gameplay, movement, battles, or rewards. The Defender's game is authoritative. Matchmaking currently chooses the first waiting peer of the opposite role, and each player can be in one match at a time.

## VPS deployment

Publish the self-contained Windows server with `scripts/publish-windows.ps1`, then copy `artifacts/win-x64/` to the Windows VPS. For the prototype, set `ASPNETCORE_URLS=http://0.0.0.0:7443`, allow TCP 7443 through Windows Firewall and the VPS provider firewall, and configure clients with `ws://<host>:7443/ws/raid`. The clients also support WSS when TLS is configured.

The service has no accounts or persistent player data. Plain WS is unencrypted and is intended only for trusted prototype tests. The role-based matchmaking endpoint should be restricted to trusted test users at the firewall or reverse proxy.

## Local development

`scripts/run-local.ps1` listens on `http://127.0.0.1:5080`; `/healthz` can be used to check it. The game clients can connect over WS or WSS.
