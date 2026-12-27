# DW3 multiplayer game client

This folder owns the game-side protocol shared by Windows and Android. It is separate from `../server/`: the game builds and ships client code; the VPS receives only the published server program.

## Current base

- `include/dw3_mp_protocol.h` and `src/dw3_mp_protocol.c` define protocol-v1 auth/control parsing and the first defender-authoritative `raid.pose` frame.
- The client core is platform-neutral C and has no third-party dependencies.
- Platform transport adapters and game-loop integration are not wired yet. They must provide WSS with the same control/data frames on Windows and Android. Windows can use WinHTTP WebSocket APIs; Android needs an app-side WebSocket bridge (the existing `HttpURLConnection` helper is HTTP-only).

## Roles and first game message

- `defender`: owns the local world and sends authoritative map/player snapshots.
- `raider`: connects from the attacking build and consumes defender snapshots; later frames will carry Raider inputs/actions.
- `raid.pose` is an initial protocol frame only. It does not yet spawn or control a remote Raider actor, start a multiplayer battle, or sync rewards.

## Next client work

1. Implement the WSS adapters without blocking the game frame.
2. Add safe configuration for server URL, role, room code, and one-session token.
3. Integrate the defender snapshot and remote Raider control with `def_raider_frame()` while keeping existing local AI Raider behavior opt-in and independent.
4. Add Windows-to-Android session tests after the client transport is wired.

Do not put session tokens, VPS certificate files, or player save data in this folder or in Git.
