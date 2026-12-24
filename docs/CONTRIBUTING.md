# Contributing

This page covers what you need before you open a pull request. Background on the project is in the
[README](../README.md) and [`docs/STATUS.md`](STATUS.md).

## Contents

- [Ground rules](#ground-rules)
- [What you can work on](#what-you-can-work-on)
- [Getting set up](#getting-set-up)
- [Repository layout](#repository-layout)
- [Making a change](#making-a-change)
  - [Decompilation (matching C)](#decompilation-matching-c)
  - [The PC port and the launcher](#the-pc-port-and-the-launcher)
  - [Scripts and tools](#scripts-and-tools)
  - [Documentation](#documentation)
- [Checks before a pull request](#checks-before-a-pull-request)
- [Opening a pull request](#opening-a-pull-request)
- [Reporting issues](#reporting-issues)
- [AI-assisted contributions](#ai-assisted-contributions)
  - [Debugging with an agent](#debugging-with-an-agent)

## Ground rules

- **Never commit game data.** Nothing from the disc: no BIN/ISO, extracted files, split assembly (`asm/`), assets,
  textures, audio, BIOS, and no Psy-Q/SDK files. The repository is code only; everyone supplies their own disc. Check
  `git status` before you commit.
- **The matching build must stay byte-identical.** Every game file (`SLES_039.36`, the overlays) must still rebuild to
  the original SHA-1. A change that breaks it can't be merged.
- **Europe only.** The target is the unpatched EU disc (SLES-03936). The US decompilation is a reference, not a
  dependency: anything you borrow from another project must be recorded in
  [`docs/THIRD_PARTY.md`](THIRD_PARTY.md) in the same pull request.
- **Don't decompile Psy-Q library functions.** They are identified by signature, named with Sony's names and stay as
  split assembly (excluded from the progress count).
- **Tests never change the game's code.** Reference tests live in `tests/` and `tools/`, never in `src/`.
- **Don't claim something works until you have run it.** Setup steps go in `scripts/` or `docs/`, not only in your
  shell history. Anything that needs `sudo` or a system-wide install is out; install into `tools/`.
- By contributing you agree that your work is released under the project's [MIT licence](../LICENSE).

## What you can work on

- **Open issues** labelled [`good first issue`](https://github.com/al4xdev/digimon-world-3-definitive-edition/labels/good%20first%20issue)
  or [`help wanted`](https://github.com/al4xdev/digimon-world-3-definitive-edition/labels/help%20wanted).
- **Planned work** on the [project board](https://github.com/users/gascarcella/projects/1).
- **Names and types:** many overlay functions and fields are still `func_…`/`unk_…`.
- **Matching workarounds:** every function matches (3606 of 3606), but some need
  tricks to get there; `tools/venv/bin/python tools/hacks.py --list` shows each one, and cleaner C that still matches
  is welcome.
- **Play-testing the PC port** against the original and reporting differences.

For anything bigger than a small fix, open an issue (or comment on an existing one) first, so we can agree on the
approach before you spend time on it.

## Getting set up

Follow [`BUILDING.md`](BUILDING.md): the requirements, `tools/local.env` pointing at your disc, the `psxstack`
submodule, git worktrees, and the extract, build and test commands.

## Repository layout

| Path | Contents |
|---|---|
| `src/`, `include/` | The decompiled C and the recovered headers and structs |
| `config/` | splat YAML per link unit, `symbol_addrs.txt` (EXE names), `<overlay>.symbols.txt` (overlay names), `*.sha1` |
| `port/` | The PC port's game side: the adapter, `game.json`, the mods ([`port/README.md`](../port/README.md)) |
| `psxstack/` | Submodule: the runtime and the Psy-Q shim |
| `tools/sprite-kit/` | Submodule ([dw3-sprite-kit](https://github.com/al4xdev/dw3-sprite-kit)): the artists' editor, importers and MCP server that build sprite packs ([`docs/definitive-edition/sprite-packs.md`](definitive-edition/sprite-packs.md)); no art in either repository |
| `tests/` | The reference tests ([`tests/README.md`](../tests/README.md)); they never touch `src/` |
| `scripts/`, `tools/` | Setup, build and test scripts; the Python tools. `tools/` also receives the built toolchain (untracked) |
| `launcher/` | The C99 console launcher `dw3-launcher` (PortMaster, Android, a standalone PC build) |
| `android/` | The Android APK: the entry point, the floating touch pad, the Gradle project |
| `cloud-sync/` | The Cloudflare Worker behind the launcher's cloud save sync |
| `.ci-cd/` | CI/CD by target: `common/` (CI areas, release checks, the local release), `linux/` (AppImage), `windows/`, `android/`, `portmaster/` (ARM builds, the package, the handheld scripts), `recomplauncher/` ([`.ci-cd/README.md`](../.ci-cd/README.md)) |
| `docs/` | Reference documentation ([index](README.md)); the Definitive Edition's in [`docs/definitive-edition/`](definitive-edition/README.md) |
| `iso/`, `extracted/`, `asm/`, `assets/`, `build/` | Untracked: your disc link, its contents, splat's output, build outputs |

## Making a change

### Decompilation (matching C)

The workflow, the tools (splat, objdiff, asm-differ, decomp-permuter, m2c) and the C patterns that make this compiler
match are in [`docs/MATCHING.md`](MATCHING.md). In short:

- A function is **matching** when it compiles from C and the full build is byte-identical. Work-in-progress C goes
  under `#ifdef NON_MATCHING` beside the `INCLUDE_ASM` and must still compile with `-DNON_MATCHING`.
- **Naming**: game symbols are `<module>_<verb>_<noun>` in snake_case, with the module prefix being the source file's
  name (`src/main/filetable.c` → `filetable_get_lba`); types are PascalCase, constants `MODULE_UPPER_SNAKE`, unknown
  fields `unk_1C`, padding `pad_<offset>`; an original name found in the binary wins and Psy-Q names stay Sony's.
  Unnamed symbols keep splat's defaults (`func_8001xxxx`, `D_8001xxxx`, `jtbl_…`; in overlays
  `func_FIELDSTG_8008xxxx`). Name only what you understand.
- New names go in `config/symbol_addrs.txt` (the EXE, `name = 0x80012345; // type:func`) or
  `config/<overlay>.symbols.txt` (overlays).
- The C must also compile for the PC port: `tools/venv/bin/python tools/port_inventory.py probe` must pass. Use the
  hooks in `include/port.h` for anything PS1-specific (see [`docs/PORT.md`](PORT.md)).

### The PC port and the launcher

The port's game side is `port/` (C: the adapter, `game.json`, the mods); the runtime and the Psy-Q shim are the
`psxstack` submodule, pinned by commit; the launcher is `launcher/` (C99, every platform's). Read
[`docs/PORT.md`](PORT.md), [`docs/LAUNCHER.md`](LAUNCHER.md), [`port/README.md`](../port/README.md) and psxstack's
`docs/RUNTIME.md`. A change to the runtime is a psxstack pull request, then a pin bump here; a change to this game's
adapter or mods, or to the launcher, is a pull request here. A change in behaviour should come with a test: a
layer-1 golden, a layer-2 pad script, or the launcher's self-test ([`tests/README.md`](../tests/README.md)).

### Scripts and tools

A new tool gets a `scripts/setup.sh` step that installs it into a gitignored `tools/<dir>` (add a `.gitignore` line
without a trailing slash if the directory is not already ignored). `setup.sh` installs into the main checkout's
`tools/` and links it into worktrees, so changing a pinned version affects every worktree.

### Documentation

`docs/` holds reference documentation only: how things are and why. Plans go in the project board, problems in
issues; history is in git. Update [`docs/STATUS.md`](STATUS.md)
when the state changed.

## Checks before a pull request

CI on a pull request from a fork has **no disc**, so it can only build the toolchain, compile every unit for the host
and run the disc-free checks. Please run the rest yourself and say so in the pull request:

```sh
scripts/build.sh --check                                    # every game file byte-identical, from scratch
scripts/test.sh                                             # the reference tests (needs the emulator: scripts/setup.sh redux)
tools/venv/bin/python tools/port_inventory.py probe         # the game C still compiles for the host
```

`.ci-cd/common/check_paths.sh` runs in CI and takes a second: it fails if a tracked file carries a path from a specific
machine (`/home/<someone>/`, `/Users/<someone>/`, `C:\Users\<someone>`, a mounted drive). Write `<name>`, `$HOME` or a
path relative to the checkout instead.

For port or launcher changes also build them (the `cmake` commands in
[`BUILDING.md`](BUILDING.md#the-pc-port-and-the-launcher)) and run the relevant tests (`tests/port/run.py`, the
launcher's `--self-test`). CI also cross-builds them for Windows and runs them under Wine; `.ci-cd/windows/build_windows.sh
--test` is the same gate (it needs `scripts/setup.sh llvm-mingw sdl3-windows` and `wine`). A change to the release
packaging has its own checks in [`RELEASE.md`](RELEASE.md). `.ci-cd/common/ci_areas.sh --diff origin/main` tells you which CI
areas your change touches.

## Opening a pull request

- Branch from `main`, keep the pull request focused on one thing, and write commit messages that say what changed and
  why.
- Fill in the [pull request template](../.github/PULL_REQUEST_TEMPLATE.md): what changed, how you tested it, and the
  checklist.
- A maintainer reviews and merges. CI must be green.

## Reporting issues

Use the [issue templates](https://github.com/al4xdev/digimon-world-3-definitive-edition/issues/new/choose): a **bug report** for
something that is wrong in the game, the port, the launcher or the build, a **feature request** for an idea. Search the
[open issues](https://github.com/al4xdev/digimon-world-3-definitive-edition/issues) first. A bug report starts with its **report code**; the rest is below.

**How to report a bug that happens in the game or the launcher:**

1. In the launcher open **DEBUG** and set **LOGS** to **HEAVY**.
2. Play until the problem happens (or start the game again if it crashed).
3. Back in the launcher open **DEBUG** and choose **SEND LOGS**. It saves `dw3-logs-<date>.zip` beside the game and
   uploads the logs, the crash reports, the settings and your memory card (RPG data, nothing personal) to the
   developer, then shows a **report code** like `K7M2Q-9XPB4`.
4. Open a [bug report](https://github.com/al4xdev/digimon-world-3-definitive-edition/issues/new?template=bug_report.yml)
   and type the code in **Report code**, or attach a photo of the screen with it. The form requires it, and a bot closes a
   runtime bug report without one (editing the issue to add the code reopens it). Build and tools problems write `N/A`.

If the upload fails (offline), the zip is still saved: attach it to the issue instead.

A useful bug report has:

- the **version** (the AppImage's file name, or the commit you built) and your **system** (distribution, desktop, GPU,
  gamepad);
- **what happened** and **what you expected**, compared with the original game on a PS1 or an emulator if you can;
- **steps to reproduce** from a new game or a save (the memory card in `~/.local/share/dw2003/` helps);
- the **report code** from SEND LOGS (above);
- the **output**, if the code is not possible: the launcher shows the game's last lines after an error and has a **Copy** button for them;
- a screenshot or a short video when it is visual.

Never attach game files or a disc image.

## AI-assisted contributions

Most of this project was written with AI coding agents, and AI-assisted pull requests are welcome on the same terms as
any other: you are responsible for the change, you have run the checks above, and you can explain it. You don't need to
declare AI tool usage for code (even [the Linux kernel dropped obligatory AI confessions](https://www.theregister.com/ai-and-ml/2026/10/14/linux-kernel-devs-drop-obligatory-confession-of-ai-tool-usage/5303140)).
Whether it was AI-assisted or typed by hand doesn't matter. Only mention it if you are submitting media assets (images,
music or video) generated directly by AI models.

### Debugging with an agent

The port has a debug channel, and an MCP server on top of it (`psxstack/tools/mcp`, registered for Claude Code by the
repository's tracked `.mcp.json`; set it up with the steps in [`.agents/skills/drive-dw2003/SKILL.md`](../.agents/skills/drive-dw2003/SKILL.md),
which is written for someone who knows neither this codebase nor agents, and keeps the lessons learned doing this): an agent can start the game, press buttons, step frames, read and write memory by symbol name
and take screenshots, deterministically (every call lands between two vsyncs). What it cannot do well is *get to* a
screen: a story state, an inn, the right map takes a person seconds and an agent dozens of blind attempts.

So let the agent start from a play session of yours instead of guessing:

1. Play to the problem once with `scripts/play-session.sh` (extra environment variables before it reach the game; a
   name is optional). It copies your own settings and saves into `.dumps/session/<name>/` **without the cloud-sync
   file** (nothing syncs, your live card is never touched), runs the windowed port on the copy, and writes the
   record (`run.json`, every button change by frame) and a live frame log next to it when you close the window.
2. Give the agent that folder (`.dumps/session/latest` is a link to the newest). It runs
   `python3 tools/replay_record.py .dumps/session/latest`, which replays your session headless on a fresh copy of the
   starting saves and saves a state at the end; from there the MCP's `state_load`, `mem_write`, `pad_press` and
   `screenshot` work on the exact screen you saw, and the agent builds its own debug script on top of it.

An agent that cannot reach a screen should say so and ask the person for such a session, not keep guessing inputs. A
savestate belongs to one binary (rebuilding invalidates it, replay again); the session folder does not.
