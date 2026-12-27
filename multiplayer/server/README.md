# DW3 multiplayer prototype server

This folder contains the first server-side base for the Red Ghost raid prototype. It pairs one defender with one raider and relays small JSON messages between their game clients. The game clients still own gameplay and battle simulation; this service does not yet simulate a Digimon battle or decide its result.

## First milestone

- A defender creates an ephemeral room and receives a room code plus a private defender token.
- A raider claims the room code and receives a private raider token.
- Both clients authenticate over WebSocket. Once paired, `raid.*` JSON messages are relayed to the other client.
- `GET /healthz` reports that the process is running and the number of active rooms.
- Rooms and tokens live in memory only. Restarting the service clears all rooms.

The relay does not include accounts, persistent profiles, save or memory-card access, authoritative game state, battle adjudication, or reward writes. The defender-authoritative raid design and game-client integration are later milestones.

## Layout

| Path | Purpose |
|---|---|
| `src/Dw3.Multiplayer.Server/` | ASP.NET Core server source and project file |
| `scripts/run-local.ps1` | Run a loopback-only development server |
| `scripts/publish-windows.ps1` | Publish a self-contained Windows x64 executable |
| `appsettings.Production.example.json` | HTTPS endpoint template for a public VPS |
| `artifacts/` | Local publish output; ignored by Git |

## Protocol v1

1. Defender calls `POST /api/v1/rooms` and receives `roomCode` and `defenderToken`.
2. Raider calls `POST /api/v1/rooms/{roomCode}/join` and receives `raiderToken`.
3. Each opens `/ws/raid/{roomCode}` and sends one text frame:

   ```json
   { "type": "auth", "protocolVersion": 1, "token": "<private token>" }
   ```

4. The server replies with `auth.ok`; when both roles are connected, both receive `room.ready`.
5. Authenticated clients may send JSON text frames with a string `type` beginning with `raid.`. The server relays those frames unchanged to the other peer. Frames are limited to 8 KiB.

The room code is for inviting the other player; it is not an authentication token. Do not put the private tokens in a URL, log, screenshot, or public chat. A room accepts one raider claim. If that response is lost, create another room for this prototype.

## Programs and files on the VPS

For the prototype, publish on a development machine with the .NET 10 SDK, then copy the contents of `artifacts/win-x64/` to the VPS. The VPS needs only the published server program and its generated runtime/configuration files; it does not need this repository's game source, game assets, Windows game build, Android APKs, or player save data. The project is self-contained, so it does not require installing the .NET runtime separately.

For an external test, also place a TLS certificate at the path configured in `appsettings.Production.json` and set `ASPNETCORE_Kestrel__Endpoints__Https__Certificate__Password` in the process environment. Keep the PFX and password out of Git. Expose HTTPS/WSS only; the loopback HTTP command below is for development on the same machine. Open the configured TCP port (7443 by default) in both the VPS firewall and provider firewall.

Windows Server 2012 R2 is the initial prototype host. The current .NET install matrix lists Windows Server 2012 R2 as an x64 target for supported .NET releases; it also notes a Visual C++ 2015–2019 redistributable prerequisite for that OS in some cases. Verify the runtime on the actual VPS before deployment. This prototype should not be treated as a public production service yet.

## Local development

From PowerShell in the repository:

```powershell
.\multiplayer\server\scripts\run-local.ps1
```

The server listens on `http://127.0.0.1:5080` and exposes `GET /healthz`. To create a Windows x64 publish directory:

```powershell
.\multiplayer\server\scripts\publish-windows.ps1
```

The current game builds do not yet connect to this server. Multiplayer client transport, pairing UI, cross-platform Windows-to-Android testing, and gameplay message schemas remain to be implemented.
