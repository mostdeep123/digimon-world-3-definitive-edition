#!/usr/bin/env python3
import argparse
import json
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STORY_C = ROOT / "port/game/definitive_story.c"
PT_STORY = ROOT / "tools/text_override/pt_story.txt"
PT_CHOICES = ROOT / "tools/text_override/pt_choices.txt"
PT_ECHOES = ROOT / "tools/text_override/pt_echoes.txt"
DUMPS_DIR = ROOT / ".dumps/mini_arcs"
IN_DIR = DUMPS_DIR / "in"
OUT_DIR = DUMPS_DIR / "out"
MANIFEST_PATH = DUMPS_DIR / "manifest.json"
WAVES_MD = DUMPS_DIR / "waves.md"

PAIRS = {
    (0, 1): ("mika_patamon", "Mika & Patamon"),
    (4, 31): ("jake_beth", "Grandpa Jake & Vovó Beth"),
    (5, 32): ("jack_guilmon", "Maniac Jack & Guilmon do Jack"),
    (9, 10): ("maria_elle", "Crybaby Maria & Charming Elle"),
    (12, 13): ("sasaki_olivia", "Manager Sasaki & Ms. Olivia"),
    (19, 20): ("maya_plum", "Maya & Grandma Plum"),
    (21, 22): ("tony_aiko", "Student Tony & Class Pres Aiko"),
    (42, 43): ("remy_max", "Operador Remy & Guarda Max"),
}

WAVE_BY_NPC = {
    0: "w1_asuka", 1: "w1_asuka", 2: "w1_asuka", 3: "w1_asuka",
    4: "w1_asuka", 5: "w1_asuka", 6: "w1_asuka", 7: "w1_asuka",
    8: "w1_asuka", 27: "w1_asuka", 28: "w1_asuka", 29: "w1_asuka",
    30: "w1_asuka", 31: "w1_asuka", 32: "w1_asuka", 33: "w1_asuka",
    34: "w1_asuka",
    9: "w2_seiryu", 10: "w2_seiryu", 11: "w2_seiryu", 12: "w2_seiryu",
    13: "w2_seiryu", 14: "w2_seiryu", 35: "w2_seiryu", 36: "w2_seiryu",
    37: "w2_seiryu",
    15: "w3_suzaku", 16: "w3_suzaku", 17: "w3_suzaku", 18: "w3_suzaku",
    38: "w3_suzaku", 39: "w3_suzaku", 40: "w3_suzaku",
    19: "w4_byakko", 20: "w4_byakko", 21: "w4_byakko", 22: "w4_byakko",
    41: "w4_byakko", 42: "w4_byakko", 43: "w4_byakko", 46: "w4_byakko",
    67: "w4_byakko", 68: "w4_byakko", 69: "w4_byakko", 70: "w4_byakko",
    23: "w5_genbu", 24: "w5_genbu", 25: "w5_genbu", 26: "w5_genbu",
    47: "w5_genbu", 48: "w5_genbu", 49: "w5_genbu", 50: "w5_genbu",
    52: "w6_amaterasu_inn", 53: "w6_amaterasu_inn", 54: "w6_amaterasu_inn",
    71: "w6_amaterasu_inn", 72: "w6_amaterasu_inn", 73: "w6_amaterasu_inn",
    74: "w6_amaterasu_inn", 75: "w6_amaterasu_inn", 76: "w6_amaterasu_inn",
}

CHOICE_RE = re.compile(r"^Q(\d+)\s+(\S+)\s+(\d+)@([123]):\s*(.*?)\s*\|\s*(.*)$")
ECHO_RE = re.compile(r"^Q(\d+)=([0123](?:,[0123])*)\s+(?:(kail)\s+)?(\S+)\s+(\d+):\s*(.*)$")
STORY_RE = re.compile(r"^(\S+)\s+(\d+):\s*(.*)$")
FX_RE = re.compile(r"\s*\[([^\]]+)\]\s*$")
VALID_FX_KEYS = {"cha", "rep", "teddy", "ivy", "lisa", "keith", "kurt"}


def slugify(text):
    s = text.lower()
    for a, b in [("á", "a"), ("à", "a"), ("â", "a"), ("ã", "a"), ("é", "e"), ("ê", "e"),
                 ("í", "i"), ("ó", "o"), ("ô", "o"), ("õ", "o"), ("ú", "u"), ("ç", "c")]:
        s = s.replace(a, b)
    s = re.sub(r"[^a-z0-9]+", "_", s).strip("_")
    return s


def parse_npc_arcs():
    text = STORY_C.read_text(encoding="utf-8")
    m = re.search(r"static const DefNpcArc npc_arcs\[\] = \{(.*?)\};", text, re.S)
    if not m:
        sys.exit("Could not find npc_arcs[] in definitive_story.c")
    npcs = defaultdict(list)
    for line in m.group(1).splitlines():
        mm = re.search(
            r"\{\s*(\d+),\s*(0x[0-9A-Fa-f]+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}.*?/\*\s*(.*?)\s*\*/",
            line,
        )
        if not mm:
            continue
        nid, mp, actor, pmin, pmax, stg, comment = mm.groups()
        talk_m = re.search(r"(TALK\d+)\s+(\d+)", comment)
        if not talk_m:
            sys.exit(f"Missing TALK ref in npc_arcs comment: {comment}")
        name = comment.split("—")[0].strip()
        npcs[int(nid)].append({
            "npc_id": int(nid),
            "name": name,
            "map": mp,
            "actor_id": int(actor),
            "min_progress": int(pmin),
            "max_progress": int(pmax),
            "stage": int(stg),
            "talk_file": talk_m.group(1).upper(),
            "talk_msg": int(talk_m.group(2)),
            "comment": comment,
        })
    return npcs


def load_text_maps():
    story = {}
    for line in PT_STORY.read_text(encoding="utf-8").splitlines():
        m = STORY_RE.match(line)
        if m:
            story[(m.group(1).upper(), int(m.group(2)))] = line

    choices_by_key = defaultdict(list)
    choices_by_q = defaultdict(list)
    max_q = 0
    for line in PT_CHOICES.read_text(encoding="utf-8").splitlines():
        m = CHOICE_RE.match(line)
        if m:
            q = int(m.group(1))
            max_q = max(max_q, q)
            key = (m.group(2).upper(), int(m.group(3)))
            choices_by_key[key].append(line)
            choices_by_q[q].append(line)

    echoes_by_key = defaultdict(list)
    for line in PT_ECHOES.read_text(encoding="utf-8").splitlines():
        m = ECHO_RE.match(line)
        if m:
            key = (m.group(4).upper(), int(m.group(5)))
            echoes_by_key[key].append((int(m.group(1)), line))

    return story, choices_by_key, choices_by_q, echoes_by_key, max_q


def build_units(npcs):
    pair_lookup = {}
    for pair_ids, meta in PAIRS.items():
        for nid in pair_ids:
            pair_lookup[nid] = (pair_ids, meta)

    seen_ids = set()
    units = []
    for nid in sorted(npcs):
        if nid in seen_ids:
            continue
        if len(npcs[nid]) < 2:
            continue
        if nid in pair_lookup:
            pair_ids, (slug, title) = pair_lookup[nid]
            npc_ids = list(pair_ids)
            for pid in npc_ids:
                seen_ids.add(pid)
            wave = WAVE_BY_NPC[npc_ids[0]]
            unit_id = f"{npc_ids[0]:02d}_{slug}"
        else:
            seen_ids.add(nid)
            npc_ids = [nid]
            title = npcs[nid][0]["name"]
            wave = WAVE_BY_NPC[nid]
            unit_id = f"{nid:02d}_{slugify(title)}"
        units.append({
            "unit_id": unit_id,
            "wave": wave,
            "title": title,
            "npc_ids": npc_ids,
        })
    return units


def cmd_extract(_args):
    npcs = parse_npc_arcs()
    story, choices_by_key, choices_by_q, echoes_by_key, max_q = load_text_maps()
    units = build_units(npcs)

    IN_DIR.mkdir(parents=True, exist_ok=True)
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    next_q = max(400, max_q + 1)
    manifest = {"next_q_start": next_q, "units": {}}
    by_wave = defaultdict(list)

    for u in units:
        unit_id = u["unit_id"]
        wave = u["wave"]
        wave_dir = IN_DIR / wave
        wave_dir.mkdir(parents=True, exist_ok=True)

        stages = []
        own_qs = set()
        alloc_qs = []
        cross_qs = set()
        talk_keys = []

        for nid in u["npc_ids"]:
            for st in npcs[nid]:
                key = (st["talk_file"], st["talk_msg"])
                talk_keys.append(f"{key[0]} {key[1]}")
                existing_choices = choices_by_key.get(key, [])
                existing_echoes = echoes_by_key.get(key, [])
                q_here = None
                if existing_choices:
                    q_here = int(CHOICE_RE.match(existing_choices[0]).group(1))
                    own_qs.add(q_here)
                else:
                    q_here = next_q
                    next_q += 1
                    alloc_qs.append(q_here)

                for eq, _ in existing_echoes:
                    cross_qs.add(eq)

                stages.append({
                    **st,
                    "existing_choice_q": int(CHOICE_RE.match(existing_choices[0]).group(1)) if existing_choices else None,
                    "assigned_q": q_here,
                    "story_line": story.get(key),
                    "existing_choices": existing_choices,
                    "existing_echoes": [l for _, l in existing_echoes],
                })

        external_cross_qs = sorted(cross_qs - own_qs)
        out_file = OUT_DIR / f"{unit_id}.txt"

        lines = [
            f"# Mini-Arc Dossier: {u['title']} (`{unit_id}`)",
            "",
            f"- **Wave:** `{wave}`",
            f"- **NPC IDs:** `{u['npc_ids']}`",
            f"- **Exclusive output file:** `.dumps/mini_arcs/out/{unit_id}.txt`",
            f"- **Existing Qs in this unit:** `{sorted(own_qs)}`",
            f"- **Pre-allocated NEW Qs (exclusive to this unit):** `{alloc_qs}`",
            "",
            "> Use ONLY the existing + pre-allocated `Q` IDs above when creating or editing choices.",
            "> **REQUIRED on 100% of stages (including the Finale):** every stage listed below without a choice MUST receive a 3-option choice (`@1`, `@2`, `@3`) using its assigned pre-allocated `Q`.",
            "",
            "---",
            "",
            "## Mini-Arc Stages",
            "",
        ]

        for st in stages:
            key_str = f"{st['talk_file']} {st['talk_msg']}"
            status = f"already has `Q{st['existing_choice_q']}`" if st["existing_choice_q"] is not None else f"NO choice → use **`Q{st['assigned_q']}`**"
            lines.append(f"### {st['name']} — Stage {st['stage']} (`prog {st['min_progress']}..{st['max_progress']}`, `{key_str}`, map `{st['map']}`)")
            lines.append(f"- **Status:** {status}")
            lines.append(f"- **Note in `npc_arcs[]`:** `{st['comment']}`")
            if st["story_line"]:
                lines.append(f"- **Base line (`pt_story.txt`):**")
                lines.append("```text")
                lines.append(st["story_line"])
                lines.append("```")
            if st["existing_choices"]:
                lines.append("- **Current choices (`pt_choices.txt`):**")
                lines.append("```text")
                lines.extend(st["existing_choices"])
                lines.append("```")
            if st["existing_echoes"]:
                lines.append("- **Current echoes (`pt_echoes.txt`):**")
                lines.append("```text")
                lines.extend(st["existing_echoes"])
                lines.append("```")
            lines.append("")

        if external_cross_qs:
            lines.append("---")
            lines.append("")
            lines.append("## Cross-References (Qs from other NPCs referenced by the echoes above)")
            lines.append("")
            for cq in external_cross_qs:
                lines.append(f"### `Q{cq}` (read-only — belongs to another NPC)")
                lines.append("```text")
                lines.extend(choices_by_q.get(cq, [f"(Q{cq} not found in pt_choices.txt)"]))
                lines.append("```")
                lines.append("")

        dossier_path = wave_dir / f"{unit_id}.md"
        dossier_path.write_text("\n".join(lines), encoding="utf-8")

        manifest["units"][unit_id] = {
            "wave": wave,
            "title": u["title"],
            "npc_ids": u["npc_ids"],
            "dossier": str(dossier_path.relative_to(ROOT)),
            "output": str(out_file.relative_to(ROOT)),
            "own_qs": sorted(own_qs),
            "alloc_qs": alloc_qs,
            "talk_keys": sorted(set(talk_keys)),
        }
        by_wave[wave].append(unit_id)

    manifest["next_q_end"] = next_q - 1
    MANIFEST_PATH.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    wave_lines = [
        "# Swarm Waves — Multi-Choice Mini-Arcs",
        "",
        f"- **Total units:** {len(units)}",
        f"- **Pre-allocated `Q` range:** `Q{manifest['next_q_start']}..Q{manifest['next_q_end']}` (current limit: `Q1023`)",
        "",
    ]
    for wave in sorted(by_wave):
        uids = by_wave[wave]
        wave_lines.append(f"## `{wave}` ({len(uids)} units)")
        for uid in uids:
            meta = manifest["units"][uid]
            wave_lines.append(f"- `{uid}` — {meta['title']} (`{meta['dossier']}` → `{meta['output']}`)")
        wave_lines.append("")
    WAVES_MD.write_text("\n".join(wave_lines), encoding="utf-8")

    print(f"Extracted {len(units)} units into {IN_DIR.relative_to(ROOT)}")
    print(f"Pre-allocated Q{manifest['next_q_start']}..Q{manifest['next_q_end']} (max allowed: 1023)")
    print(f"Wave index: {WAVES_MD.relative_to(ROOT)}")


def parse_worker_file(path):
    section = None
    choices = []
    echoes = []
    errors = []
    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith("```"):
            continue
        if line == "=== CHOICES ===":
            section = "choices"
            continue
        if line == "=== ECHOES ===":
            section = "echoes"
            continue
        if section == "choices":
            choices.append((lineno, line))
        elif section == "echoes":
            echoes.append((lineno, line))
        else:
            errors.append(f"{path.name}:{lineno}: content outside === CHOICES === / === ECHOES ===")
    return choices, echoes, errors


SUPPORTED_LANGS = ("pt", "en", "es", "fr", "de", "it")


def get_unit_out_path(unit_id, meta, lang):
    if lang == "pt":
        return ROOT / meta["output"]
    return DUMPS_DIR / f"out_{lang}" / f"{unit_id}.txt"


def validate_unit(unit_id, meta, all_existing_qs, lang="pt"):
    out_path = get_unit_out_path(unit_id, meta, lang)
    if not out_path.exists():
        return None, None, [f"{unit_id}: output file not found ({out_path.relative_to(ROOT)})"]

    choices, echoes, errors = parse_worker_file(out_path)
    allowed_qs = set(meta["own_qs"]) | set(meta["alloc_qs"])
    allowed_keys = set(meta["talk_keys"])

    choice_opts = defaultdict(list)
    choice_q_by_key = {}

    for lineno, line in choices:
        m = CHOICE_RE.match(line)
        if not m:
            errors.append(f"{out_path.name}:{lineno}: invalid choice syntax")
            continue
        q, fname, idx, k, raw_label, text = int(m.group(1)), m.group(2).upper(), int(m.group(3)), int(m.group(4)), m.group(5), m.group(6)
        key_str = f"{fname} {idx}"
        if q not in allowed_qs:
            errors.append(f"{out_path.name}:{lineno}: Q{q} not allowed for {unit_id} (allowed: {sorted(allowed_qs)})")
        if key_str not in allowed_keys:
            errors.append(f"{out_path.name}:{lineno}: {key_str} does not belong to {unit_id}")
        fx_m = FX_RE.search(raw_label)
        label = raw_label
        if fx_m:
            label = raw_label[:fx_m.start()].strip()
            for part in fx_m.group(1).split(","):
                part = part.strip()
                if ":" not in part:
                    errors.append(f"{out_path.name}:{lineno}: invalid fx {part!r}")
                else:
                    fk, fv = part.split(":", 1)
                    if fk.strip() not in VALID_FX_KEYS:
                        errors.append(f"{out_path.name}:{lineno}: unknown fx key {fk!r}")
                    try:
                        int(fv.strip())
                    except ValueError:
                        errors.append(f"{out_path.name}:{lineno}: non-int fx value {fv!r}")
        if len(label) > 26:
            errors.append(f"{out_path.name}:{lineno}: label > 26 chars ({len(label)}: {label!r})")
        if "<7><9><7>" not in text:
            errors.append(f"{out_path.name}:{lineno}: choice missing hero reply speaker <7><9><7>")
        choice_opts[(q, key_str)].append(k)
        if key_str in choice_q_by_key and choice_q_by_key[key_str] != q:
            errors.append(f"{out_path.name}:{lineno}: {key_str} has multiple Qs")
        choice_q_by_key[key_str] = q

    for (q, key_str), ks in choice_opts.items():
        if sorted(ks) != [1, 2, 3]:
            errors.append(f"{out_path.name}: Q{q} ({key_str}) must have options 1,2,3 (got {ks})")

    provided_qs = {q for (q, _) in choice_opts}
    missing_alloc = sorted(set(meta["alloc_qs"]) - provided_qs)
    if missing_alloc:
        errors.append(f"{out_path.name}: missing mandatory choices for allocated Qs {missing_alloc}")

    defined_qs = all_existing_qs | provided_qs
    echo_masks = defaultdict(int)

    for lineno, line in echoes:
        m = ECHO_RE.match(line)
        if not m:
            errors.append(f"{out_path.name}:{lineno}: invalid echo syntax")
            continue
        q = int(m.group(1))
        ks = [int(x) for x in m.group(2).split(",")]
        fname, idx = m.group(4).upper(), int(m.group(5))
        key_str = f"{fname} {idx}"
        if key_str not in allowed_keys:
            errors.append(f"{out_path.name}:{lineno}: echo {key_str} does not belong to {unit_id}")
        if q not in defined_qs and q >= 8:
            errors.append(f"{out_path.name}:{lineno}: echo references undefined Q{q}")
        if choice_q_by_key.get(key_str) == q:
            errors.append(f"{out_path.name}:{lineno}: self-echo Q{q} on {key_str}")
        for k in ks:
            echo_masks[(q, key_str)] |= 1 << k

    for (q, key_str), mask in echo_masks.items():
        if mask != 0b1111:
            missing = [k for k in range(4) if not (mask & (1 << k))]
            errors.append(f"{out_path.name}: echo Q{q} on {key_str} missing answers {missing}")

    return [l for _, l in choices], [l for _, l in echoes], errors


def cmd_validate(args):
    if not MANIFEST_PATH.exists():
        sys.exit("Run `extract` first.")
    lang = args.lang
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    _, _, choices_by_q, _, _ = load_text_maps()
    all_existing_qs = set(choices_by_q.keys())
    lang_choices = ROOT / f"tools/text_override/{lang}_choices.txt"
    if lang != "pt" and lang_choices.exists():
        for line in lang_choices.read_text(encoding="utf-8").splitlines():
            m = CHOICE_RE.match(line)
            if m:
                all_existing_qs.add(int(m.group(1)))

    targets = [args.unit] if args.unit else sorted(manifest["units"].keys())
    checked = 0
    failed = 0
    for uid in targets:
        if uid not in manifest["units"]:
            sys.exit(f"Unknown unit: {uid}")
        meta = manifest["units"][uid]
        if not args.unit and not get_unit_out_path(uid, meta, lang).exists():
            continue
        checked += 1
        _, _, errs = validate_unit(uid, meta, all_existing_qs, lang=lang)
        if errs:
            failed += 1
            for e in errs:
                print(f"ERROR: {e}")
        else:
            print(f"OK: {uid}")
    print(f"Validated {checked} file(s) [{lang}], {failed} failed.")
    if failed:
        sys.exit(1)


def cmd_merge(args):
    if not MANIFEST_PATH.exists():
        sys.exit("Run `extract` first.")
    lang = args.lang
    target_choices = ROOT / f"tools/text_override/{lang}_choices.txt"
    target_echoes = ROOT / f"tools/text_override/{lang}_echoes.txt"
    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    _, _, choices_by_q, _, _ = load_text_maps()
    all_existing_qs = set(choices_by_q.keys())
    if lang != "pt" and target_choices.exists():
        for line in target_choices.read_text(encoding="utf-8").splitlines():
            m = CHOICE_RE.match(line)
            if m:
                all_existing_qs.add(int(m.group(1)))

    new_choices_by_key = defaultdict(list)
    new_echoes_by_key = defaultdict(list)
    merged_units = []
    merged_talk_keys = set()
    all_errors = []

    for uid, meta in sorted(manifest["units"].items()):
        out_path = get_unit_out_path(uid, meta, lang)
        if not out_path.exists():
            continue
        ch_lines, ec_lines, errs = validate_unit(uid, meta, all_existing_qs, lang=lang)
        if errs:
            all_errors.extend(errs)
            continue
        merged_units.append(uid)
        for tk in meta["talk_keys"]:
            tfile, tmsg = tk.split()
            merged_talk_keys.add((tfile.upper(), int(tmsg)))
        for line in ch_lines:
            m = CHOICE_RE.match(line)
            new_choices_by_key[(m.group(2).upper(), int(m.group(3)))].append(line)
        for line in ec_lines:
            m = ECHO_RE.match(line)
            new_echoes_by_key[(m.group(4).upper(), int(m.group(5)))].append(line)

    if all_errors:
        for e in all_errors:
            print(f"ERROR: {e}")
        sys.exit(f"Aborting merge: {len(all_errors)} validation error(s).")

    if not merged_units:
        out_dir = OUT_DIR if lang == "pt" else DUMPS_DIR / f"out_{lang}"
        print(f"No completed worker outputs found in {out_dir.relative_to(ROOT)}/.")
        return

    def rewrite_file(path, regex, key_groups, replacements, strip_keys=None):
        kept = []
        replaced_keys = set(replacements.keys())
        if strip_keys:
            replaced_keys |= strip_keys
        if path.exists():
            for line in path.read_text(encoding="utf-8").splitlines():
                m = regex.match(line)
                if m:
                    key = (m.group(key_groups[0]).upper(), int(m.group(key_groups[1])))
                    if key in replaced_keys:
                        continue
                kept.append(line)
        if replacements:
            kept.append("")
            kept.append("# --- Merged from mini_arcs_swarm ---")
            for key in sorted(replacements):
                kept.extend(replacements[key])
        return "\n".join(kept) + "\n"

    updated_choices = rewrite_file(target_choices, CHOICE_RE, (2, 3), new_choices_by_key)
    updated_echoes = rewrite_file(target_echoes, ECHO_RE, (4, 5), new_echoes_by_key, strip_keys=merged_talk_keys)

    if args.dry_run:
        print(f"DRY-RUN [{lang}]: would merge {len(merged_units)} unit(s): {', '.join(merged_units)}")
        print(f"  choices keys updated: {len(new_choices_by_key)}")
        print(f"  echoes keys updated:  {len(new_echoes_by_key)}")
        print(f"  echoes talk keys stripped: {len(merged_talk_keys)}")
        return

    target_choices.write_text(updated_choices, encoding="utf-8")
    target_echoes.write_text(updated_echoes, encoding="utf-8")
    print(f"Merged {len(merged_units)} unit(s) into {target_choices.name} and {target_echoes.name}.")

    res = subprocess.run([sys.executable, str(ROOT / "tools/gen_text_override.py")], cwd=ROOT)
    if res.returncode != 0:
        sys.exit(res.returncode)
    print("gen_text_override.py succeeded.")


def main():
    p = argparse.ArgumentParser(description="Swarm extract/validate/merge pipeline for NPC mini-arcs.")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("extract", help="Generate per-unit dossiers and pre-allocate Q IDs.")
    pv = sub.add_parser("validate", help="Validate worker output files.")
    pv.add_argument("--unit", help="Validate a single unit_id.")
    pv.add_argument("--lang", choices=SUPPORTED_LANGS, default="pt", help="Target language code (default: pt).")
    pm = sub.add_parser("merge", help="Validate and merge worker outputs into <lang>_choices.txt / <lang>_echoes.txt.")
    pm.add_argument("--lang", choices=SUPPORTED_LANGS, default="pt", help="Target language code (default: pt).")
    pm.add_argument("--dry-run", action="store_true", help="Show what would be merged without writing.")
    args = p.parse_args()

    if args.cmd == "extract":
        cmd_extract(args)
    elif args.cmd == "validate":
        cmd_validate(args)
    elif args.cmd == "merge":
        cmd_merge(args)


if __name__ == "__main__":
    main()
