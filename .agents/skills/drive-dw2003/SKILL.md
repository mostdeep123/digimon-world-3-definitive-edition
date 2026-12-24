---
name: drive-dw2003
description: Drive the Digimon World 2003 PC port from a script or the dw2003 MCP server — boot it, reach any screen fast (warps, test pokes, savestates), press buttons, read/write memory by symbol, take GPU 8x screenshots and record GIF/MP4 clips. Use it to verify a change in game, reproduce a bug, replay a person's play session, or capture README/site shots. Start with "New here?".
---

# Driving the game

The port has a **debug channel**: a socket the game listens on while it runs, used by
`psxstack/tools/mcp/game.py` (`Game`) and by the `dw2003` MCP server built on it. Through it you
step frames, hold the pad, peek/poke native memory, take screenshots and save/load states. Every
call happens between two vsyncs, so a run is **deterministic**: the same state + the same inputs
on the same frames give the same pixels. Use that: find your inputs once, then replay them.

## New here? (for a person, or an agent working with one)

You do not need to know this codebase, the game, or how agents work. The whole idea in four lines:

1. **An agent can drive the game** (press buttons, read memory, take screenshots) through the `dw2003` MCP server.
2. **The hard part is getting to the screen**: a story state, a map, a battle with the right party. A person gets there in
   seconds; an agent guessing buttons burns an hour.
3. So **the person plays once, recording**: `scripts/play-session.sh`. It copies your own settings and saves into
   `.dumps/session/<name>/` (never the cloud-sync file, never your live card), runs the game on the copy, and writes down
   every button by frame.
4. **The agent replays that** to the exact screen and works from there: `python3 tools/replay_record.py
   .dumps/session/latest`, then the MCP's `state_load`, `mem_write`, `pad_press`, `screenshot`.

Setting it up once (Linux/macOS shell, from the repository root):

```sh
scripts/setup.sh venv                      # tools/venv, the Python the MCP server uses
tools/venv/bin/pip install mcp             # the MCP package; setup.sh does not install it
cmake -S port -B build/port -G Ninja && cmake --build build/port      # headless binary: the MCP and the replay use it
cmake -S port -B build/port-sdl -G Ninja -DPSXSTACK_SDL=ON && cmake --build build/port-sdl   # windowed: you play on it
```

`.mcp.json` (tracked) registers the server for Claude Code; open the repository there and the `mcp__dw2003__*` tools
appear. The disc image and the extracted game are yours to provide (`docs/` explains `scripts/extract.sh`).

**An agent that cannot reach a screen says so and asks for a session.** It does not keep guessing inputs. A person who
wants help with a bug: run `scripts/play-session.sh`, play to the problem, close the window, and give the agent the
folder. If you used the fast-forward hotkey, say nothing: the game logs it and the replay reports which stretches you
skipped through.

## Start from a person's session (the replay)

- `scripts/play-session.sh [name] [-- game args]` makes `.dumps/session/<name>/` with `start/` (settings + saves as the run
  began), `play/` (what was played on), `run.json` (the record: every button change by frame, the maps and overlays),
  `frames.log` (a live per-frame log that survives a crash) and `stderr.log` (the game's own messages: fast-forward
  on/off, blast/chosen events...). `latest` links to the newest. Env vars before the script reach the game.
- `python3 tools/replay_record.py SESSION [--until FRAME] [--env K=V] [--shift N]` copies `start/` to `replay/`, runs the
  headless binary on it with the person's settings, repeats the inputs and writes `replay/there.state` and
  `there.ppm`. The state belongs to that binary: rebuild, replay again.
- Find the frame you want (`run.json`'s `inputs`, `map_sequence`, `overlay_sequence`; `stderr.log` for events), replay
  `--until` a few frames before it, then `state_load` that state in the MCP and drive from there.
- **A replay that does not reach the same screen has diverged. Find where**: run it, then diff `frames.log` (the person's)
  against `replay/frames.log` line by line; the first differing `F`/`M`/`S` line is the frame it parted. The inputs
  (`I` lines) matching and the map differing a frame later means something outside the inputs differs: see below.

## Lessons that cost hours (add yours)

- **Keep the person's whole `video` block, only turn the window off.** Dropping it ran the replay at 50 Hz against a 60 Hz
  run and it diverged at frame 229 (the opening movie's map). Refresh rate changes the game's timing.
- **Replay on a copy of the starting saves, never on `start/` or the live card**: the game writes its saves.
- **`draw_quad(..., semi=1)` in the battle HUD subtracts** (`0xE1000245`, abr 2): gold on a pale arena comes out blue. Use the
  opaque one for a flame, a glow needs another blend. A lower OT depth is drawn **on top** (0 over 3).
- **Fast-forward is not a pad input**: the record's `inputs` lack it; `stderr.log` has `fast-forward: on|off at frame N`.
  It does not change frames, only wall time, so the replay is still exact; it runs unthrottled anyway.
- **To see a rare state, force it with a one-line hook** behind an env var (`getenv("DW3_...")`), use it, then remove it
  before committing. `tests`' and the code's existing `DW3_*` hooks are the pattern. A debug aid is not a feature.
- **Software screenshots are 320x240**: a fine detail (a heavy font stroke, 1 px rims) is mush there. Judge layout on them,
  pixels on the GPU renderer at 8x (a real window; see below).
- **Static arrays the game rebuilds on entry are not in a savestate** (rule 2 below): reach the screen by inputs.

`scripts/dw.py` wraps all of this (`seq`, `rec`, `sheet`, `clip`; `--help` lists the options).

## Pick the channel

- **MCP tools** (`mcp__dw2003__*`): interactive poking, one call at a time. `game_start` cannot set
  env vars and always runs `build/port/dw2003` (headless, software renderer only).
- **Python** (`scripts/dw.py`, or `Run` in it): anything with env vars, loops, GPU captures or
  recording. A savestate made by Python can be loaded by MCP only if it is the same binary.

## Rules that cost hours when ignored

1. **A savestate belongs to one binary** (sha1 checked: "saved by another binary"). Rebuilds
   invalidate states. When another session may rebuild (`Permission denied` on the binary while
   it is being linked), **copy the binary** to `.dumps/…/bin/` and use the copy with `--bin`.
2. **Static arrays the game rebuilds on entry are not in the savestate** (example: the Bestiary's
   `catalog[]` is built when the stage opens, so `catalog_count` reads 0 after a state load).
   Reach the screen by inputs from a field state, then read/poke.
3. **Screenshots on the GPU renderer need a real window**: `--window --renderer gpu
   --internal-scale 8 --subpixel on` with `screenshot(renderer="gpu")`. Offscreen SDL silently
   falls back to software (320x240-ish frames); the headless `build/port/dw2003` has no GPU at
   all ("no GPU renderer in this run"). Use `build/port-sdl/dw2003`.
4. **The window is real**: if the user closes it, the run dies with `GameExited: Broken pipe`.
   Just run again. A capture is ~1 s per GPU frame at 8x; tell the user before long ones.
5. **Never write to a player's memory card**. Copy it (`--card1 copy.mcd`) or use a test card.
6. Look at a **contact sheet** (`dw.py sheet DIR STEP out.png`, then Read the PNG) before
   building anything: timings at 60 Hz drift from what you guessed.

## Getting somewhere fast

- **Warp at boot**: `--env DW3_TIME_TEST=0x23b:1736:468:26` (map:x:y:progress, see
  `port/game/definitive_time_room.c` `test_warp`). Then load a save from the title and you stand
  on that map. Save a state right there and start every later run from it.
- **Title → game** (default buttons, a card with a save in slot 1): run ~7700 frames, `CROSS`,
  ~1500 frames, hold `START` 30 frames to skip the movie, then `START`, `CROSS` through the load
  menu. Do it once with `seq`, save the state, never again.
- **Random battle now**: poke `gamestate_data+0x30=1` (encounter timer) and walk a few steps. A
  big value means *later*, not *now*.
- **Test hooks the code already has** (grep `getenv("DW3_` and "the in-game test pokes it"):
  `DW3_RUSH_TEST=1` offers the Overlevel Rush whatever the levels (2 also takes it);
  `--poke def_superhunt_debug=1` opens the Super Rare hunt board on the next idle field frame;
  `--poke bm_ui=1` (its first field is `request`) opens the Black Market anywhere on the field.
- **Field menu**: `START` (not TRIANGLE). The cursor does not wrap: count DOWNs to the item.

## Memory

- Symbols come from `nm` of **the same binary** (`dw.py` resolves `name+off`). Statics work too
  (`b`/`d` in nm), but the same static name can exist in several files: `dw.py` refuses ambiguous
  names; take the address from `nm -n` and pass `0x…+off`.
- Structs: read the C definition and count. Check your layout by the gap to the next symbol
  (`catalog` is 512 × 20-byte entries = 0x2800 before `saved_count`).
- Battle: `fightstg_battle+0x76` enemy max HP, `+0x78` current HP (2 bytes each). Raise HP to
  film several turns; drop it to 40 to film a KO (OVERFINISH).
- To fake progress for a screen (discovered entries, owned items), poke the in-memory table the
  screen reads, then make the screen rebuild (switch tab / re-enter). Prefer this to editing
  saves; the expansion save (`<card>.def.json`) is the alternative when it must persist.

## Battle buttons (default HUD)

CROSS fight · CIRCLE tag · TRIANGLE digivolve · SQUARE run · L2 info · R1 tech · L1 bag · R2 blast.
Radials confirm in two steps (choose, then confirm); the form marked NOW does nothing on confirm.

## Recording

```fish
set D .agents/skills/drive-dw2003
uv run --with pillow python $D/scripts/dw.py rec --bin .dumps/x/bin/dw2003-sdl \
    --config $D/settings-capture.json --card1 .dumps/x/c1.mcd --state .dumps/x/battle.state \
    .dumps/x/raw/weak 300 "R1@10,CROSS@22,CROSS@34"
uv run --with pillow python $D/scripts/dw.py sheet .dumps/x/raw/weak 8 /tmp/s.png
uv run --with pillow python $D/scripts/dw.py clip .dumps/x/raw/weak \
    docs/images/definitive/shots/battle-weak.gif site/assets/shots/battle-weak.mp4 "10-160,200-290" 120
```

Frames are taken every 2 vsyncs (30 per second) and saved at 1280 wide. Budgets that worked:
README GIF 480 wide, 8 fps, no dither, under ~5 MB; site MP4 1280x720 crf 25–29 with a JPG
poster; stills PNG 1280x720. Cut idle stretches with several ranges rather than lowering quality.
`settings-capture.json` is English, default HUD, widescreen, muted: not the player's own mods.
