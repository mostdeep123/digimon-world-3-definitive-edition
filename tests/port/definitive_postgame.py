#!/usr/bin/env python3
"""Post-game (0x2D) logic and table checks: compiles port/game/definitive_postgame.c against
definitive_postgame_driver.c and verifies the underground place masks, battle-list counts,
and crisis-music table directly against src/wstag/*.c."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/port-test/definitive_postgame"


def tables_ok():
    src = (ROOT / "port/game/definitive_postgame.c").read_text()

    # 1. Verify pg_battle_counts_normal / pg_battle_counts_extra against src/wstag/
    def parse_u8_array(name):
        m = re.search(rf"{name}\[15\] = \{{([^}}]*)\}};", src)
        assert m, f"missing {name}"
        return [int(x.strip(), 0) for x in m.group(1).split(",") if x.strip()]

    norm_tbl = parse_u8_array("pg_battle_counts_normal")
    extra_tbl = parse_u8_array("pg_battle_counts_extra")
    norm_files = [825 + 5 * i for i in range(15)]
    extra_files = [960 + i for i in range(15)]

    ok = True
    for i, n in enumerate(norm_files):
        m = re.search(r"FieldstgBattleLists \w+\[(\d+)\]", (ROOT / f"src/wstag/wstag{n}.c").read_text())
        if not m or int(m.group(1)) != norm_tbl[i]:
            print(f"FAIL normal count wstag{n}: table={norm_tbl[i]} actual={m.group(1) if m else None}")
            ok = False
    for i, n in enumerate(extra_files):
        m = re.search(r"FieldstgBattleLists \w+\[(\d+)\]", (ROOT / f"src/wstag/wstag{n}.c").read_text())
        if not m or int(m.group(1)) != extra_tbl[i]:
            print(f"FAIL extra count wstag{n}: table={extra_tbl[i]} actual={m.group(1) if m else None}")
            ok = False

    # 2. Verify pg_underground_places against WstagExits in wstag960..wstag974
    m = re.search(r"pg_underground_places\[15\]\[7\] = \{(.*?)\n\};", src, re.S)
    assert m, "missing pg_underground_places"
    rows = [[int(x.strip(), 0) for x in r.split(",") if x.strip()]
            for r in re.findall(r"\{([^}]+)\}", m.group(1))]
    assert len(rows) == 15
    for i, n in enumerate(extra_files):
        text = (ROOT / f"src/wstag/wstag{n}.c").read_text()
        actual = [0] * 7
        for em in re.finditer(r"WstagExits \w+ = \{ (\d+), (\d+),", text):
            actual[int(em.group(1))] |= 1 << int(em.group(2))
        if actual != rows[i]:
            print(f"FAIL underground places wstag{n}: table={rows[i]} actual={actual}")
            ok = False

    # 3. Verify every non-2d stage with progress != 0x26 -> music = 0x1F is in pg_music with its default music
    fsrc = (ROOT / "src/fieldstg/fieldstg_80087DB0.c").read_text()
    m2d = re.search(r"fieldstg_stages_2d\[\d+\] = \{(.*?)\n\};", fsrc, re.S)
    assert m2d, "missing fieldstg_stages_2d"
    stages_2d = {int(x) for x in re.findall(r"\{ (\d+), \d+, WSTAG_ENTRY", m2d.group(1))}
    assert len(stages_2d) == 55

    m = re.search(r"pg_music\[\] = \{(.*?)\n\};", src, re.S)
    assert m, "missing pg_music"
    music_pairs = [(int(a, 0), int(b, 0)) for a, b in re.findall(r"\{ (0x[0-9A-Fa-f]+), (0x[0-9A-Fa-f]+) \}", m.group(1))]
    music_map = dict(music_pairs)
    if len(music_map) != len(music_pairs):
        print("FAIL pg_music has duplicate map entries")
        ok = False
    expected_music = {}
    for p in sorted((ROOT / "src/wstag").glob("wstag*.c")):
        text = p.read_text()
        if "music = 0x1F" not in text or "progress != 0x26" not in text:
            continue
        hm = re.search(r"stage (0x[0-9A-F]+) \(", text)
        setup = text.split("_setup(void)")[1].split("\n}")[0]
        ms = re.findall(r"fieldstg_stage\.music = (0x[0-9A-Fa-f]+|\d+);", setup)
        ss = re.findall(r"fieldstg_stage\.sound = (0x[0-9A-Fa-f]+|\d+);", setup)
        stage_id, default_m, default_s = int(hm.group(1), 16), int(ms[0], 0), int(ss[0], 0)
        if stage_id not in stages_2d:
            if default_s != (0x60000000 | (default_m << 18)):
                print(f"FAIL {p.name} sound bank {default_s:#x} != expected {(0x60000000 | (default_m << 18)):#x}")
                ok = False
            expected_music[stage_id] = default_m
    if music_map != expected_music:
        print(f"FAIL pg_music mismatch: table={music_map} expected={expected_music}")
        ok = False

    print(f"{'ok' if ok else 'FAIL'} postgame tables verified against src/wstag/*.c")
    return ok


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    exe = OUT / "definitive_postgame_driver"
    cc = [
        "gcc", "-std=gnu99", "-Wall", "-Wextra", "-Werror",
        "-I", str(ROOT / "include"), "-I", str(ROOT / "tests/host"),
        "-I", str(ROOT / "psxstack/include"), "-I", str(ROOT / "port/game"),
        str(ROOT / "port/game/definitive_postgame.c"),
        str(ROOT / "tests/port/definitive_postgame_driver.c"),
        "-o", str(exe),
    ]
    subprocess.run(cc, check=True)
    subprocess.run([str(exe)], check=True)
    if not tables_ok():
        sys.exit(1)


if __name__ == "__main__":
    main()
