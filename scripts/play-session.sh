#!/usr/bin/env bash
# Play the game from a throwaway copy of your own setup, recording what you do so an agent can replay it.
# Usage: scripts/play-session.sh [name] [-- extra game args]      (env vars before it reach the game, e.g. DW3_LIMIT_BREAK_TEST=1)
#
# Copies your settings and saves (the data directory: ~/.local/share/dw2003, or $DW3_DATA) into
# .dumps/session/<name>/ WITHOUT the cloud sync file (no account, no token: nothing syncs, nothing of the live card is
# touched), then runs the windowed port on the copy with --record and --log written next to it. When you close the
# window, hand the folder to the agent: `tools/replay_record.py .dumps/session/<name>` replays it headless to where you
# stopped and saves a state for the MCP to continue from. `start/` is the pristine copy the replay starts from; `play/`
# is what you played on (its saves moved on).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DATA="${DW3_DATA:-$HOME/.local/share/dw2003}"
NAME="$(date +%Y%m%d-%H%M%S)"
if [ $# -gt 0 ] && [ "$1" != "--" ]; then NAME="$1"; shift; fi
if [ "${1:-}" = "--" ]; then shift; fi
BIN="${DW3_BIN:-$ROOT/build/port-sdl/dw2003}"
D="$ROOT/.dumps/session/$NAME"

[ -d "$DATA" ] || { echo "no data directory at $DATA (set DW3_DATA)" >&2; exit 2; }
[ -x "$BIN" ] || { echo "no binary at $BIN (build it: cmake --build build/port-sdl)" >&2; exit 2; }
rm -rf "$D" && mkdir -p "$D/start"

# What a run needs: the settings, the cards and their expansion saves, the pad and key maps. Not cloud_sync.json
# (the token), not logs, crashes or backups.
for f in settings.json pad.map keys.map card1.mcd card2.mcd card1.def.json card2.def.json; do
    [ -f "$DATA/$f" ] && cp "$DATA/$f" "$D/start/$f"
done
[ -f "$D/start/settings.json" ] || { echo "no settings.json in $DATA" >&2; exit 2; }

# Paths in settings.json are relative to the file; the disc one may be too, so make it absolute for the copy.
python3 - "$D/start/settings.json" "$DATA" <<'PY'
import json, os, sys
p, data = sys.argv[1:3]
c = json.load(open(p))
d = c.get("disc", {})
if d.get("path") and not os.path.isabs(d["path"]):
    d["path"] = os.path.normpath(os.path.join(data, d["path"]))
    c["disc"] = d
json.dump(c, open(p, "w"), indent=1)
PY
cp -r "$D/start" "$D/play"
ln -sfn "$D" "$ROOT/.dumps/session/latest"

echo "session: $D  (play on $D/play, replay from $D/start)"
[ -n "${DW3_SESSION_NO_RUN:-}" ] && exit 0
cd "$ROOT"
"$BIN" --window --config "$D/play/settings.json" --record "$D/run.json" --log "$D/frames.log" "$@" 2> "$D/stderr.log" || true
echo "closed. Give the agent: $D   (replay: tools/replay_record.py $D)"
