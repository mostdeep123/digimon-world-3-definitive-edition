#!/usr/bin/env python3
"""The Sepikmon's item locations: port/game/definitive_itemloc.c compiled alone against the game's real tables (the forge's
recipes, the replicas, the Rare Targets, the map graph) and the disc's map -> region table read from src/ststatus. Needs
only the host gcc."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/port-test/definitive_itemloc"


def areas_inc():
    s = (ROOT / "src/ststatus/ststatus_80099B6C.c").read_text()
    body = re.search(r"u8 ststatus_map_areas\[0xF0\] = \{(.*?)\};", s, re.S).group(1)
    return "static const unsigned char itemloc_areas[0xF0] = {" + body + "};\n"


def shops_inc():
    """The shop -> town table of the generator the C table is copied from: a shop that opens in several stages takes its
    first (the lowest) map, as the tabs do; 0 for a shop no stage file opens."""
    sys.path.insert(0, str(ROOT / "tools"))
    import gen_equipment
    towns = gen_equipment.shop_towns()
    return "static const int il_shop_town_gen[32] = {" + ",".join(
        str(min(towns[s])) if towns.get(s) else "0" for s in range(32)) + "};\n"


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "itemloc_shops.inc").write_text(shops_inc())
    (OUT / "itemloc_areas.inc").write_text(areas_inc())
    exe = OUT / "definitive_itemloc_driver"
    g = ROOT / "port/game"
    cc = ["gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "include"), "-I", str(ROOT / "tests/host"),
          "-I", str(ROOT / "psxstack/include"), "-I", str(g), "-I", str(OUT),
          str(g / "definitive_itemloc.c"), str(g / "definitive_recipes.c"), str(g / "definitive_replicas.c"),
          str(g / "definitive_hunt_targets.c"), str(g / "definitive_map_graph.c"),
          str(ROOT / "tests/port/definitive_itemloc_driver.c"), "-o", str(exe)]
    if subprocess.run(cc).returncode != 0:
        print("definitive_itemloc: FAIL: does not compile")
        return 1
    run = subprocess.run([str(exe)], capture_output=True, text=True)
    out = run.stdout
    print("\n".join(l for l in out.splitlines() if not l.startswith("ok ")))
    return 1 if run.returncode != 0 else 0


if __name__ == "__main__":
    sys.exit(main())
