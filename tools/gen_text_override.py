#!/usr/bin/env python3
"""Encode the port's text overrides (definitive combat + PT-BR localization) into port/game/definitive_text.c.

  tools/venv/bin/python tools/gen_text_override.py            # write port/game/definitive_text.c (+ definitive_text_lang.inc)
  tools/venv/bin/python tools/gen_text_override.py --check    # exit 1 if the committed file is stale

Source: tools/text_override/en.txt (and optional tools/text_override/pt.txt), one line per entry,
`FILE index: text` or `FILE:sub index: text` (FILE is the text file's name without the language prefix, e.g. SKLINF;
sub is the sub-table index of a DMG* container; index is the table entry; `#` starts a comment). A line `$NAME: text`
is not an override: it is a string of the port's own (the battle HUD's labels, Guide, Bestiary, DRI, Black Market),
exported as `def_str_NAME` (a glyph-byte array). The game's glyph codes (including European accented letters 0x3B..0x72)
are looked up in the user's EXE (tools/dump_text.py char_tables).
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import disc_files as df  # noqa: E402
import dump_text as dt  # noqa: E402

SRC = ROOT / "tools/text_override/en.txt"
SRC_PT = ROOT / "tools/text_override/pt.txt"
OUT = ROOT / "port/game/definitive_text.c"
OUT_PT = ROOT / "port/game/definitive_text_lang.inc"
# The story rewrite: the lines that replace the game's story text, the Kail hero mode's variants of them, the hero's
# choice points and the lines that remember an earlier answer, in every language (STORY_LANGS, below render_pt;
# definitive_story.c reads the tables).
OUT_STORY = ROOT / "port/game/definitive_story_text.c"
ALIAS = {
    "-": "−", "–": "−", "—": "―",
    "'": "’", "‘": "’", "`": "’",
    '"': "”", "“": "”", "«": "”", "»": "”",
    "~": "〜", "°": "º", "\u00a0": " ",
}


def inverse(tables):
    """char -> its bytes: a main glyph is one byte, an extra glyph (space, punctuation, Latin) is `01 xx`."""
    chars, ext = tables
    inv = {}
    for g, code in sorted(chars.items()):
        inv.setdefault(dt.sjis(code), bytes([g]))
    for g, code in sorted(ext.items()):
        inv.setdefault(dt.sjis(code), bytes([1, g]))
    for g, ch in sorted(dt.LATIN.items()):
        inv[ch] = bytes([1, g])
    return inv


CONTROL = re.compile(r"<(\d+(?:,\d+)*)>")
# `{HH}`: the extra glyph 01 HH by its code, for the pictures no character reaches (01 29, the Speed picture, whose
# Shift-JIS twin '£' is taken by the European pound sign); the gym's guide draws the stat pictures this way.
ICON = re.compile(r"\{([0-9A-Fa-f]{2})\}")
BUTTON_TOKENS = {"{TAB_PREV}": bytes([1, 0xFE]), "{TAB_NEXT}": bytes([1, 0xFF])}


def encode(text, inv, src_name=SRC.name):
    """Text plus the game's control codes in dump_text's notation: `<5,1>` is bytes 02 05 01 (code 5, argument 1), `<1>` a
    line break (02 01). The length of each code is checked against message_code_lengths."""
    out = bytearray()
    i = 0
    while i < len(text):
        m = CONTROL.match(text, i)
        if m:
            nums = [int(x) for x in m.group(1).split(",")]
            want = dt.CODE_LENGTHS[nums[0]] if nums[0] < len(dt.CODE_LENGTHS) and dt.CODE_LENGTHS[nums[0]] >= 2 else 2
            if len(nums) + 1 != want:
                sys.exit(f"{src_name}: control code <{m.group(1)}> must have {want - 2} argument(s): {text!r}")
            out += bytes([2] + nums)
            i = m.end()
            continue
        tok_hit = False
        for tok, raw in BUTTON_TOKENS.items():
            if text.startswith(tok, i):
                out += raw
                i += len(tok)
                tok_hit = True
                break
        if tok_hit:
            continue
        m = ICON.match(text, i)
        if m:
            out += bytes([1, int(m.group(1), 16)])
            i = m.end()
            continue
        ch = ALIAS.get(text[i], text[i])
        if ch not in inv:
            sys.exit(f"{src_name}: no glyph for {ch!r} in {text!r}")
        out += inv[ch]
        i += 1
    return bytes(out)


_JPN_ID_CACHE = {}


def jpn_id(name):
    """The Japanese file's ID (or `(sub + 1) << 16 | id` for `FILE:sub` container sub-tables)."""
    if name in _JPN_ID_CACHE:
        return _JPN_ID_CACHE[name]
    if ":" in name:
        base, sub = name.split(":", 1)
        fid = dt.find_file(base, "JPN").id | ((int(sub) + 1) << 16)
    else:
        fid = dt.find_file(name, "JPN").id
    _JPN_ID_CACHE[name] = fid
    return fid


def load_source(path=SRC):
    rows = []
    if not path.exists():
        return rows
    for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = line.split("#", 1)[0].rstrip() if not line.lstrip().startswith("#") else ""
        if not line.strip():
            continue
        head, sep, text = line.partition(":")
        if sep and not head.startswith("$") and head.count(" ") == 0:
            # Handle `FILE:sub index: text` where the first `:` is inside `FILE:sub`
            head2, sep2, text2 = text.partition(":")
            if sep2:
                head = head + ":" + head2
                sep = sep2
                text = text2
        parts = head.split()
        if sep and len(parts) == 1 and parts[0].startswith("$"):
            text = text.strip()
            if len(text) >= 2 and text[0] == text[-1] == '"':  # a quoted text keeps its spaces (the port's separators)
                text = text[1:-1]
            rows.append((parts[0], -1, text))
            continue
        if not sep or len(parts) != 2 or not parts[1].isdigit():
            sys.exit(f"{path.name}:{n}: expected `FILE index: text`")
        rows.append((parts[0].upper(), int(parts[1]), text.strip()))
    return rows


def roundtrip(tables, inv):
    """Every entry of the disc's ENG text files named below that is plain glyphs and control codes re-encodes to the same
    bytes (the encoder is checked against the game's own text before anything is written)."""
    bad = 0
    for name in ("SKLINF", "SKLNAM", "STATUS", "TRAINI"):
        d = (df.DISC / dt.find_file(name, "ENG").path).read_bytes()
        (_, offs), = dt.tables_of(d)
        for o in offs:
            raw = d[o:d.index(0, o)]
            text, b = dt.decode(d, o, tables, latin=False)
            text = text.replace("\n    ", "").replace("\u2212", "-").replace("\u2019", "'")
            if b == 0 and all(ord(c) < 128 for c in text.replace("\u2192", "")):
                try:
                    if encode(text, inv) != raw:
                        bad += 1
                except SystemExit:
                    bad += 1
    return bad


# ---- Girls Power's Kail mode: the roles swap. The hero is the girl (Ivy in the Real World, the player's account name
# in the Digital World) and the friend is the boy, Junior, in both worlds (his account name stands in for Kail). So
# every text with no line of its own in en_kail.txt / pt_kail.txt names Junior as Ivy, and Ivy or Kail as Junior;
# Smith Junior, the Black Market's boy, keeps his name. A line that no longer fits its box is rewrapped within its page.
# Portuguese swaps the same names: its rewrite is written without gendered words next to them and without articles before
# them, and a line that still needs its own Girls Power wording has one in pt_kail.txt.
# (Smith Junior, the Black Market's boy, is Herrero Junior on the Spanish disc)
NAMES = re.compile(r"(?<!Smith )(?<!Herrero )(?<![A-Za-z])(Junior|Ivy|Kail)(?![a-z])")
NAMES_PT = NAMES
NAME_AS = {"Junior": "Ivy", "Ivy": "Junior", "Kail": "Junior"}


def names_swap(s, names=NAMES):
    return names.sub(lambda m: NAME_AS[m[1]], s)


CODE = re.compile(r"<[\d,]+>")


def _width(s):
    return len(CODE.sub("", s))


def _wrap(lines, width, max_lines):
    """The page's words greedily in lines of `width` letters (codes not counted); None if they need more lines."""
    words = " ".join(x.strip() for x in lines).split()
    out = [""]
    for w in words:
        cand = (out[-1] + " " + w) if out[-1] else w
        if _width(cand) <= width or not out[-1]:
            out[-1] = cand
        else:
            out.append(w)
    return out if len(out) <= max_lines else None


# Spanish "y" (and) is "e" before an /i/ sound: the swap turns "Teddy e Ivy" into "Teddy e Junior" and "y Junior" into
# "y Ivy". The other languages' "and" does not change with the next word (Italian and Portuguese "e" stays "e").
ES_E_JUNIOR = re.compile(r"(?<![A-Za-zÀ-ÿ])([eE])((?: |<1>)+)(?=Junior(?![a-z]))")
ES_Y_IVY = re.compile(r"(?<![A-Za-zÀ-ÿ])([yY])((?: |<1>)+)(?=Ivy(?![a-z]))")


def es_conjunctions(text):
    text = ES_E_JUNIOR.sub(lambda m: ("y" if m[1] == "e" else "Y") + m[2], text)
    return ES_Y_IVY.sub(lambda m: ("e" if m[1] == "y" else "E") + m[2], text)


def kail_swap(text, width, max_lines=3, names=NAMES, lang=None):
    """`text` with the names swapped (names_swap): each line that grew past `width` (or past its own old width, when the original was
    already wider) has its page rewrapped. None when a page no longer fits `max_lines` lines. `lang` "es" also mends the
    conjunctions next to the swapped names (es_conjunctions)."""
    m = re.match(r"(>hero )?(<7>.*?<7>)?", text)
    head, body = text[:m.end()], text[m.end():]
    head = names_swap(head, names)
    pages = body.split("<2,2>")
    out = []
    for page in pages:
        lead = "<3>" if page.startswith("<3>") else ""
        old = page[len(lead):].split("<1>")
        new = [names_swap(x, names) for x in old]
        limit = max([width] + [_width(x) for x in old])
        if any(_width(x) > limit for x in new):
            new = _wrap(new, limit, max(max_lines, len(old)))
            if new is None:
                return None
        out.append(lead + "<1>".join(new))
    out = head + "<2,2>".join(out)
    return es_conjunctions(out) if lang == "es" else out


def disc_name_entries(tables, lang="ENG"):
    """{(FILE[:sub], index): text} of every disc text entry of `lang` (ENG, FRA, GER, ITA, SPN) that names Junior, Ivy
    or Kail (dump_text's notation)."""
    found = {}
    for e in df.files():
        p = e.path.split("/")
        if len(p) != 5 or p[2] != "COUNTRY" or p[3] != lang:
            continue
        d = (df.DISC / e.path).read_bytes()
        for sub, offs in dt.tables_of(d):
            for i, o in enumerate(offs):
                t = dt.decode(d, o, tables)[0].replace("\n    ", "")
                if NAMES.search(t):
                    found[(p[4][2:-4] + ("" if sub is None else f":{sub}"), i)] = t
    return found


def kail_dollars(rows, src_name, names=NAMES, lang=None):
    """{$NAME: text} of the port's own strings that name Junior, Ivy or Kail, swapped (a balloon's lines are up to 22
    letters, the Guide's up to 44)."""
    out = {}
    for name, _, text in rows:
        if name.startswith("$") and names.search(text):
            t = kail_swap(text + "<2,2>", 22 if text.startswith("<7>") else 44, text.count("<1>") + 1, names, lang)
            if t is None:
                sys.exit(f"{src_name}: {name} does not fit its lines with the names swapped: give it its own")
            out[name] = t[:-len("<2,2>")]
    return out


def dollar_cap(en_b, pt_b=b"", *more):
    need = max([len(en_b), len(pt_b)] + [len(b) for b in more])
    if need <= 96:
        return 128
    return max(448, ((need + 63) // 64) * 64)


def render(en_rows, lang_rows, tables, inv):
    """`lang_rows` is {code: rows} of every translated language: a $string's buffer holds the longest of them."""
    pt_dollars = {}
    for code, path in LANGS:
        for name, _, text in lang_rows[code]:
            if name.startswith("$"):
                b = encode(text, inv, path.name).replace(b"\xe6", b"\x01\x09") + b"\0"
                pt_dollars[name] = max(pt_dollars.get(name, b""), b, key=len)
    k_dollars = [kail_dollars(en_rows, SRC.name)] + [kail_dollars(lang_rows[c], p.name, NAMES_PT, c) for c, p in LANGS]
    lines = ["/* Generated by tools/gen_text_override.py from tools/text_override/en.txt: do not edit. */",
             '#include "definitive.h"', ""]
    over = [r for r in en_rows if not r[0].startswith("$")]
    for i, (name, idx, text) in enumerate(en_rows):
        b = encode(text, inv, SRC.name) + b"\0"
        if name.startswith("$"):  # the port's own labels are drawn in the HUD's 9-pixel font, which has no glyph 0xE6
            b = b.replace(b"\xe6", b"\x01\x09")  # ('?'): the extra glyph draws it
            cap = dollar_cap(b, pt_dollars.get(name, b""),
                             *(encode(k[name], inv) + b"\0" for k in k_dollars if name in k))
            sym = f"def_str_{name[1:]}"
            lines.append(f"unsigned char {sym}[{cap}] = {{ "
                         + ", ".join(f"0x{x:02X}" for x in b) + f" }}; /* {text} */")
        else:
            sym = f"def_text_{i}"
            lines.append(f"static const unsigned char {sym}[] = {{ "
                         + ", ".join(f"0x{x:02X}" for x in b) + " };")
    lines += ["", "const DefTextOverride def_text_overrides[] = {"]
    for i, (name, idx, text) in enumerate(en_rows):
        if not name.startswith("$"):
            lines.append(f"    {{ 0x{jpn_id(name):X}, {idx}, def_text_{i} }}, /* {name} {idx}: {text} */")
    lines += ["};", f"const int def_text_override_count = {len(over)};", "", '#include "definitive_text_lang.inc"', ""]
    return "\n".join(lines)


# The translated languages, in the order of the C side's `def_lang()` (0 is English): the port's own strings and the
# entries the Definitive Edition adds to the disc. Portuguese is a sixth language of the disc's English set; French,
# German, Spanish and Italian already have the original campaign on the EU disc, so their files hold only the delta.
LANGS = [("pt", ROOT / "tools/text_override/pt.txt"), ("fr", ROOT / "tools/text_override/fr.txt"),
         ("de", ROOT / "tools/text_override/de.txt"), ("it", ROOT / "tools/text_override/it.txt"),
         ("es", ROOT / "tools/text_override/es.txt")]


def render_pt(en_rows, lang_rows, tables, inv):
    """The language tables: one `def_<l>_str_*` per string and language, `def_text_overrides_<l>` per language, and the
    switch (`def_language_set`). `lang_rows` is {code: rows}; a language without a file falls back to English."""
    def dollar(text, src):
        return encode(text, inv, src).replace(b"\xe6", b"\x01\x09") + b"\0"

    en_dollars = [(name, dollar(text, SRC.name)) for name, _, text in en_rows if name.startswith("$")]
    k_en = kail_dollars(en_rows, SRC.name)
    lines = ["/* Generated by tools/gen_text_override.py from tools/text_override/{pt,fr,de,it,es}.txt: do not edit. */",
             "#include <stdlib.h>", "#include <string.h>", ""]
    dmap, kmap = {}, {}
    for code, path in LANGS:
        rows = lang_rows[code]
        dmap[code] = {name: dollar(text, path.name) for name, _, text in rows if name.startswith("$")}
        kmap[code] = kail_dollars(rows, path.name, NAMES_PT, code)

    kail = {}  # $NAME -> {code: bytes} of the Kail mode, for the strings that name Kail in any language
    for name, en_b in en_dollars:
        sym = name[1:]
        lines.append(f"static const unsigned char def_en_str_{sym}[] = {{ " + ", ".join(f"0x{x:02X}" for x in en_b) + " };")
        named = name in k_en or any(name in kmap[c] for c, _ in LANGS)
        if named:
            kail[name] = {"en": dollar(k_en[name], SRC.name) if name in k_en else en_b}
            lines.append(f"static const unsigned char def_enk_str_{sym}[] = {{ "
                         + ", ".join(f"0x{x:02X}" for x in kail[name]['en']) + " };")
        for code, path in LANGS:
            b = dmap[code].get(name, en_b)
            lines.append(f"static const unsigned char def_{code}_str_{sym}[] = {{ " + ", ".join(f"0x{x:02X}" for x in b) + " };")
            if named:
                kb = dollar(kmap[code][name], path.name) if name in kmap[code] else b
                kail[name][code] = kb
                lines.append(f"static const unsigned char def_{code}k_str_{sym}[] = {{ "
                             + ", ".join(f"0x{x:02X}" for x in kb) + " };")

    lines.append("")
    counts = {}
    for code, path in LANGS:
        over = []
        for name, idx, text in lang_rows[code]:
            if not name.startswith("$"):
                over.append((jpn_id(name), idx, name, text))
        over.sort(key=lambda r: (r[0], r[1]))  # binary search in def_text_override
        counts[code] = len(over)
        for i, (fid, idx, name, text) in enumerate(over):
            b = encode(text, inv, path.name) + b"\0"
            lines.append(f"static const unsigned char def_{code}_text_{i}[] = {{ " + ", ".join(f"0x{x:02X}" for x in b) + " };")
        lines += ["", f"const DefTextOverride def_text_overrides_{code}[] = {{"]
        if over:
            lines += [f"    {{ 0x{fid:X}, {idx}, def_{code}_text_{i} }}, /* {name} {idx} */"
                      for i, (fid, idx, name, _) in enumerate(over)]
        else:
            lines.append("    { 0, 0, NULL },")
        lines += ["};", f"const int def_text_override_{code}_count = {len(over)};", ""]

    lines += ["const DefTextOverride *def_text_overrides_of(int lang, int *count) {", "    switch (lang) {"]
    for n, (code, _) in enumerate(LANGS, 1):
        lines += [f"    case {n}:", f"        *count = def_text_override_{code}_count;", f"        return def_text_overrides_{code};"]
    lines += ["    default:", "        *count = 0;", "        return NULL;", "    }", "}", ""]

    lines += [
        "static int def_lang_now = -1;",
        "static int def_lang_kail; /* Girls Power's Kail mode: the strings with Junior, Ivy and Kail swapped */",
        "",
        "/* Language 0 English, 1 Portuguese, 2 French, 3 German, 4 Italian, 5 Spanish: every string of the port's own is copied",
        " * into its def_str_* buffer, the Kail mode's variant when it has one. */",
        "void def_language_set(int lang) {",
        "    def_lang_now = lang >= 0 && lang <= %d ? lang : 0;" % len(LANGS),
    ]
    names = ["en"] + [c for c, _ in LANGS]
    for name, en_b in en_dollars:
        sym = name[1:]
        lines.append("    switch (def_lang_now) {")
        for n, code in enumerate(names):
            if name in kail:
                kb, b = kail[name][code], (en_b if code == "en" else dmap[code].get(name, en_b))
                kb_sym = f"def_{code}k_str_{sym}"
                lines.append(f"    case {n}: if (def_lang_kail) memcpy(def_str_{sym}, {kb_sym}, {len(kb)}); "
                             f"else memcpy(def_str_{sym}, def_{code}_str_{sym}, {len(b)}); break;")
            else:
                b = en_b if code == "en" else dmap[code].get(name, en_b)
                lines.append(f"    case {n}: memcpy(def_str_{sym}, def_{code}_str_{sym}, {len(b)}); break;")
        lines.append("    }")
    lines += [
        "}",
        "",
        "void def_language_kail(int on) {",
        "    if ((on != 0) != def_lang_kail) {",
        "        def_lang_kail = on != 0;",
        "        def_language_set(def_lang());",
        "    }",
        "}",
        "",
        "/* The language now in use: DW3_LANG (pt, fr, de, it, es) or the preset's; else the disc's own set (records_language",
        " * 3 French, 4 Italian, 5 German, 6 Spanish; 1 and 2 are English). Refreshes the strings when it changes. */",
        "int def_lang(void) {",
        "    extern int records_language;",
        "    int want = 0;",
        '    const char *v = getenv("DW3_LANG");',
        "    if (def_lang_now == 1) {",
        "        return 1; /* Portuguese rides on the English set, and is chosen by the preset or DW3_LANG only */",
        "    }",
        '    if (v != NULL && (strcmp(v, "pt") == 0 || strcmp(v, "ptbr") == 0 || strcmp(v, "portuguese") == 0)) {',
        "        want = 1;",
        "    } else if (records_language == 3) {",
        "        want = 2;",
        "    } else if (records_language == 5) {",
        "        want = 3;",
        "    } else if (records_language == 4) {",
        "        want = 4;",
        "    } else if (records_language == 6) {",
        "        want = 5;",
        "    }",
        "    if (want != def_lang_now) {",
        "        def_language_set(want);",
        "    }",
        "    return def_lang_now;",
        "}",
        "",
        "int def_is_ptbr(void) {",
        "    return def_lang() == 1;",
        "}",
        "",
    ]
    return "\n".join(lines)


ALLY_MAP = {"teddy": 0, "ivy": 1, "lisa": 2, "keith": 3, "kurt": 4}


def parse_choice_fx(label):
    """Extract optional `[teddy:+1,rep:-1,cha:+10]` tag from the end of a choice label."""
    ally, bdelta, rdelta, cdelta = -1, 0, 0, 0
    m = re.search(r"\s*\[([^\]]+)\]\s*$", label)
    if m:
        label = label[:m.start()].rstrip()
        for part in m.group(1).split(","):
            k, _, v = part.strip().partition(":")
            k = k.strip().lower()
            val = int(v.strip())
            if k == "rep":
                rdelta = val
            elif k == "cha":
                cdelta = val
            elif k in ALLY_MAP:
                ally = ALLY_MAP[k]
                bdelta = val
            else:
                sys.exit(f"unknown choice effect {k!r} in [{m.group(1)}]")
    return label, ally, bdelta, rdelta, cdelta


MAX_QUESTIONS = 1024


def load_choices(path):
    """`Q<n> FILE[:sub] index@<k>: label [fx] | text` -> {(name, index): (n, [(k, label, text, ally, bdelta, rdelta, cdelta)])}."""
    out = {}
    if not path.exists():
        return out
    for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        m = re.match(r"Q(\d+)\s+(\S+)\s+(\d+)@([123]):\s*(.*?)\s*\|\s*(.*)$", line)
        if not m:
            sys.exit(f"{path.name}:{n}: expected `Q<n> FILE index@<k>: label | text`")
        q, name, idx, k, raw_label, text = int(m[1]), m[2].upper(), int(m[3]), int(m[4]), m[5], m[6].strip()
        if q >= MAX_QUESTIONS:
            sys.exit(f"{path.name}:{n}: Q{q} exceeds MAX_QUESTIONS ({MAX_QUESTIONS})")
        label, ally, bdelta, rdelta, cdelta = parse_choice_fx(raw_label)
        if len(label) > 26:
            sys.exit(f"{path.name}:{n}: the label is longer than 26 letters ({label!r})")
        key = (name, idx)
        if key in out and out[key][0] != q:
            sys.exit(f"{path.name}:{n}: {name} {idx} has two question numbers")
        out.setdefault(key, (q, []))[1].append((k, label, text, ally, bdelta, rdelta, cdelta))
    # a question on several entries is one scene's copies (the partner packs' DMG200:3/4/5...): one plays, the same
    # options in each
    count = {}
    for (name, idx), (q, opts) in out.items():
        if count.setdefault(q, len(opts)) != len(opts):
            sys.exit(f"{path.name}: Q{q}'s copies do not have the same options")
    return out


ECHO = re.compile(r"Q(\d+)=([0123](?:,[0123])*)\s+(?:(kail)\s+)?(\S+)\s+(\d+):\s*(.*)$")
DREAMS = 8  # story answers 0..7 are Igor's dreams (definitive_story.c), 3 options each


def load_echoes(choices, path):
    """`Q<n>=<k>[,<k>...] [kail] FILE[:sub] index: text` -> [(name, index, n, mask, kail, text)] in the file's order.
    k=0 matches when the player ignored/missed the question. `kail` marks the Girls Power line."""
    out = []
    if not path.exists():
        return out
    asked = {q: len(opts) for (q, opts) in choices.values()}
    for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        m = ECHO.match(line)
        if not m:
            sys.exit(f"{path.name}:{n}: expected `Q<n>=<k> [kail] FILE index: text`")
        q, ks, name, idx, text = int(m[1]), [int(k) for k in m[2].split(",")], m[4].upper(), int(m[5]), m[6].strip()
        if q >= MAX_QUESTIONS or (q >= DREAMS and q not in asked):
            sys.exit(f"{path.name}:{n}: Q{q} is no question (choices, or 0..{DREAMS - 1} for the dreams)")
        if any(k > asked.get(q, 3) for k in ks):
            sys.exit(f"{path.name}:{n}: Q{q} has {asked.get(q, 3)} options")
        if (name, idx) in choices:
            if not name.startswith("TALK") or choices[(name, idx)][0] == q:
                sys.exit(f"{path.name}:{n}: {name} {idx} is itself a choice")
        if text.startswith(">hero "):
            sys.exit(f"{path.name}:{n}: an echo keeps the entry's speaker (en_kail.txt moves a balloon to the hero)")
        out.append((name, idx, q, sum(1 << k for k in ks), bool(m[3]), text))
    return out


# The story layer's languages, in def_lang()'s order (DEF_STORY_LANGS on the C side): each has <code>_story.txt,
# _choices.txt, _echoes.txt and _kail.txt (same formats as the English files). Portuguese is the source the others are
# translated from; the English stands in, entry by entry, for
# what a language lacks. Under the rewrite each language keeps its own disc text (STORY_DISC; Portuguese has pt.txt).
STORY_LANGS = ["en", "pt", "fr", "de", "it", "es"]
STORY_SOURCE = "pt"
STORY_DISC = {"en": "ENG", "fr": "FRA", "de": "GER", "it": "ITA", "es": "SPN"}


def story_src(code, kind):
    return ROOT / f"tools/text_override/{code}_{kind}.txt"


def render_story(tables, inv, en_rows, lang_rows):
    def arr(sym, b):
        return f"static const unsigned char {sym}[] = {{ " + ", ".join(f"0x{x:02X}" for x in b) + " };"

    def per_lang(decl, cells):
        return f"{decl}[DEF_STORY_LANGS] = {{ " + ", ".join(cells) + " };"

    lines = ["/* Generated by tools/gen_text_override.py from tools/text_override/<lang>_story.txt, _kail.txt,",
             " * _choices.txt and _echoes.txt for every language of STORY_LANGS (+ en.txt, pt.txt, fr.txt... and the disc",
             " * for the Kail mode's name swap): do not edit. */", '#include "definitive.h"', ""]

    # the rewrite's lines, one table per language
    story_rows = {c: [(n, i, t) for n, i, t in load_source(story_src(c, "story")) if not n.startswith("$")]
                  for c in STORY_LANGS}
    counts = []
    for code in STORY_LANGS:
        src = story_src(code, "story")
        rows = sorted(((jpn_id(n), i, n, t) for n, i, t in story_rows[code]), key=lambda r: (r[0], r[1]))
        for k, (_, _, _, text) in enumerate(rows):
            lines.append(arr(f"st_{code}_line_{k}", encode(text, inv, src.name) + b"\0"))
        lines += ["", f"static const DefStoryLine st_{code}_lines[] = {{"]
        lines += [f"    {{ 0x{fid:X}, {idx}, 0, st_{code}_line_{k} }}, /* {name} {idx} */"
                  for k, (fid, idx, name, _) in enumerate(rows)]
        lines += ["    { 0, 0, 0, 0 },", "};", ""]
        counts.append(str(len(rows)))
    lines += [per_lang("const DefStoryLine *const def_story_lines", [f"st_{c}_lines" for c in STORY_LANGS]),
              per_lang("const int def_story_line_count", counts), ""]

    def kail_rows(hand, base, src_name, hero_keys=frozenset(), names=NAMES, lang=None):
        """The hand-written lines of `hand`, then every text of `base` ({(FILE, index): text}) that names Junior, Ivy or
        Kail (or that the English moves to the hero: `hero_keys`) with the name swapped."""
        rows = {}
        for n, i, t in load_source(hand):
            if not n.startswith("$"):
                rows[(n, i)] = t
        for (n, i), t in sorted(base.items()):
            if (n, i) in rows or not (names.search(t) or (n, i) in hero_keys):
                continue
            plated = t.startswith("<7>")
            new = kail_swap(t, 22 if plated else 38, names=names, lang=lang)
            if new is None:
                sys.exit(f"{src_name}: {n} {i} does not fit its box with the names swapped: give it its own line")
            if (n, i) in hero_keys:
                new = ">hero " + re.sub(r"^<7>.*?<7>", "<7><9><7>", new)
            rows[(n, i)] = new
        out = []
        for (n, i), t in rows.items():
            hero = t.startswith(">hero ")
            out.append((jpn_id(n), i, n, t[len(">hero "):] if hero else t, hero))
        return sorted(out, key=lambda r: (r[0], r[1]))

    def kail_base(code):
        """{(FILE, index): text} the Kail mode swaps the names in: the language's text under the rewrite (Portuguese:
        pt.txt, the others: the disc's entries that name them, and their port's own entries), the rewrite's over it. An
        entry of the rewrite the language lacks is not taken from under it: the English rewrite's stands in for it."""
        if code == "pt":
            base = {(n, i): t for n, i, t in lang_rows["pt"] if not n.startswith("$")}
        else:
            base = disc_name_entries(tables, STORY_DISC[code])
            base.update({(n, i): t for n, i, t in (en_rows if code == "en" else lang_rows[code])
                         if not n.startswith("$") and ":" not in n})
        base = {k: t for k, t in base.items() if k not in rewritten}
        base.update({(n, i): t for n, i, t in story_rows[code]})
        return base

    # the Kail mode's lines; the lines the English gives the hero go to her in every language
    rewritten = {(n, i) for c in STORY_LANGS for n, i, _ in story_rows[c]}
    kail = {"en": kail_rows(story_src("en", "kail"), kail_base("en"), story_src("en", "kail").name)}
    hero_keys = frozenset((n, i) for _, i, n, _, hero in kail["en"] if hero)
    for code in STORY_LANGS[1:]:
        kail[code] = kail_rows(story_src(code, "kail"), kail_base(code), story_src(code, "kail").name, hero_keys,
                                 NAMES_PT, code)
    for code in STORY_LANGS:
        src = story_src(code, "kail")
        for k, (fid, idx, name, text, hero) in enumerate(kail[code]):
            lines.append(arr(f"st_{code}_kail_{k}", encode(text, inv, src.name) + b"\0"))
        lines += ["", f"static const DefStoryLine st_{code}_kail[] = {{"]
        lines += [f"    {{ 0x{fid:X}, {idx}, {int(hero)}, st_{code}_kail_{k} }}, /* {name} {idx} */"
                  for k, (fid, idx, name, _, hero) in enumerate(kail[code])]
        lines += ["    { 0, 0, 0, 0 },", "};", ""]
    lines += [per_lang("const DefStoryLine *const def_kail_lines", [f"st_{c}_kail" for c in STORY_LANGS]),
              per_lang("const int def_kail_line_count", [str(len(kail[c])) for c in STORY_LANGS]), ""]

    # the choices: the source's questions, options and effects; a language says them in its own words
    loaded = {c: load_choices(story_src(c, "choices")) for c in STORY_LANGS}
    ref = loaded[STORY_SOURCE]
    kail_keys = {c: {(n.upper(), i) for n, i, _ in load_source(story_src(c, "kail"))} for c in STORY_LANGS}
    for code in STORY_LANGS:
        src = story_src(code, "choices").name
        for key, (q, opts) in loaded[code].items():
            name, idx = key
            if key not in ref:
                sys.exit(f"{src}: Q{q} {name} {idx} is not a choice of {story_src(STORY_SOURCE, 'choices').name}")
            rq, ropts = ref[key]
            if q != rq or sorted(o[0] for o in opts) != sorted(o[0] for o in ropts):
                sys.exit(f"{src}: Q{q} {name} {idx}: not the question number and options of the source's Q{rq}")
            fx = {o[0]: o[3:] for o in ropts}
            if any(o[3:] != (-1, 0, 0, 0) and o[3:] != fx[o[0]] for o in opts):
                sys.exit(f"{src}: Q{q} {name} {idx}: an effect tag differs from the source's")
            # a choice's lines are said in both heroes' games as written: no name the Kail mode swaps, and no entry
            # that mode says its own way
            if key in kail_keys[code]:
                sys.exit(f"{src}: Q{q} {name} {idx} has a line of its own in {story_src(code, 'kail').name}")
            if any(NAMES.search(text) for _, _, text, _, _, _, _ in opts):
                sys.exit(f"{src}: Q{q} {name} {idx} names Junior, Ivy or Kail (the Kail mode cannot swap it)")
    keys = sorted(ref, key=lambda k: (jpn_id(k[0]), k[1]))
    for c, key in enumerate(keys):
        for code in STORY_LANGS:
            if key in loaded[code]:
                src = story_src(code, "choices").name
                for k, label, text, _, _, _, _ in sorted(loaded[code][key][1]):
                    lines.append(arr(f"st_choice_{c}_{code}_label_{k}",
                                     encode(label, inv, src).replace(b"\xe6", b"\x01\x09") + b"\0"))
                    lines.append(arr(f"st_choice_{c}_{code}_line_{k}", encode(text, inv, src) + b"\0"))

    def cells(c, key, what):
        out = []
        for code in STORY_LANGS:
            opts = sorted(loaded[code][key][1]) if key in loaded[code] else []
            out.append("{ " + ", ".join([f"st_choice_{c}_{code}_{what}_{o[0]}" for o in opts] + ["0"] * (3 - len(opts)))
                       + " }")
        return "{ " + ", ".join(out) + " }"

    lines += ["", "const DefStoryChoice def_story_choices[] = {"]
    for c, key in enumerate(keys):
        q, opts = ref[key]
        opts = sorted(opts)
        n = len(opts)
        allies = ", ".join(str(x[3]) for x in opts) + ", -1" * (3 - n)
        bdeltas = ", ".join(str(x[4]) for x in opts) + ", 0" * (3 - n)
        rdeltas = ", ".join(str(x[5]) for x in opts) + ", 0" * (3 - n)
        cdeltas = ", ".join(str(x[6]) for x in opts) + ", 0" * (3 - n)
        lines.append(f"    {{ 0x{jpn_id(key[0]):X}, {key[1]}, {q}, {n}, {cells(c, key, 'label')}, {cells(c, key, 'line')}, "
                     f"{{ {allies} }}, {{ {bdeltas} }}, {{ {rdeltas} }}, {{ {cdeltas} }} }}, /* {key[0]} {key[1]} */")
    lines += ["    { 0, 0, 0, 0, { { 0 } }, { { 0 } }, { -1, -1, -1 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } },", "};",
              f"const int def_story_choice_count = {len(keys)};", ""]

    # the echoes, in the source's order (the first that holds is said): mode 0 in both heroes' games, 1 without Girls
    # Power, 2 with it (its own line, `kail`, or the names swapped); a language without an echo has the English's
    plain = {c: {} for c in STORY_LANGS}
    hand = {c: {} for c in STORY_LANGS}
    order = {}
    for code in [STORY_SOURCE] + [c for c in STORY_LANGS if c != STORY_SOURCE]:
        src = story_src(code, "echoes").name
        for n, i, q, mask, k, text in load_echoes(ref, story_src(code, "echoes")):
            key = (n, i, q, mask)
            if code == STORY_SOURCE:
                order.setdefault(key, len(order))
            elif key not in order:
                sys.exit(f"{src}: Q{q} {n} {i} is not an echo of {story_src(STORY_SOURCE, 'echoes').name}")
            (hand if k else plain)[code][key] = text
        for key in hand[code]:
            if key not in plain[code]:
                sys.exit(f"{src}: Q{key[2]} {key[0]} {key[1]}: a kail echo is the twin of a plain one")
        for key in plain[code]:
            if (key[0].upper(), key[1]) in kail_keys[code] and key not in hand[code]:
                sys.exit(f"{src}: Q{key[2]} {key[0]} {key[1]} has a line of its own in {story_src(code, 'kail').name}: "
                         "give the echo a kail twin")
    echoes = []
    for key, pos in order.items():
        n, i, q, mask = key
        texts = {c: plain[c].get(key) for c in STORY_LANGS}
        swapped = {}
        for code in STORY_LANGS:
            if key in hand[code] or texts[code] is None:
                swapped[code] = hand[code].get(key)
                continue
            t = texts[code]
            sw = kail_swap(t, 22 if t.startswith("<7>") else 38, names=NAMES if code == "en" else NAMES_PT, lang=code)
            if sw is None:
                sys.exit(f"{story_src(code, 'echoes').name}: {n} {i} does not fit its box with the names swapped: "
                         "give it a kail line")
            swapped[code] = re.sub(r"^<7>.*?<7>", "<7><9><7>", sw) if (n, i) in hero_keys else sw
        if any(key in hand[c] for c in STORY_LANGS) or swapped != texts:
            echoes += [(n, i, q, mask, 1, texts, pos), (n, i, q, mask, 2, swapped, pos)]
        else:
            echoes.append((n, i, q, mask, 0, texts, pos))
    echoes.sort(key=lambda r: (jpn_id(r[0]), r[1], r[6], r[4]))
    for k, (_, _, _, _, _, texts, _) in enumerate(echoes):
        for code in STORY_LANGS:
            if texts[code] is not None:
                lines.append(arr(f"st_echo_{k}_{code}", encode(texts[code], inv, story_src(code, "echoes").name) + b"\0"))
    lines += ["", "const DefStoryEcho def_story_echoes[] = {"]
    for k, (n, i, q, mask, mode, texts, _) in enumerate(echoes):
        cells_ = ", ".join(f"st_echo_{k}_{c}" if texts[c] is not None else "0" for c in STORY_LANGS)
        lines.append(f"    {{ 0x{jpn_id(n):X}, {i}, {q}, 0x{mask:X}, {mode}, {{ {cells_} }} }}, /* {n} {i} */")
    lines += ["    { 0, 0, 0, 0, 0, { 0 } },", "};", f"const int def_story_echo_count = {len(echoes)};", ""]
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    tables = dt.char_tables()
    inv = inverse(tables)
    bad = roundtrip(tables, inv)
    if bad:
        sys.exit(f"the encoder does not reproduce {bad} entries of the disc's text: the glyph table is wrong")
    en_rows = load_source(SRC)
    lang_rows = {code: load_source(path) for code, path in LANGS}
    pt_rows = lang_rows["pt"]
    text = render(en_rows, lang_rows, tables, inv)
    text_pt = render_pt(en_rows, lang_rows, tables, inv)
    text_story = render_story(tables, inv, en_rows, lang_rows)
    if a.check:
        ok = OUT.exists() and OUT.read_text(encoding="utf-8") == text
        ok_pt = OUT_PT.exists() and OUT_PT.read_text(encoding="utf-8") == text_pt
        ok_story = OUT_STORY.exists() and OUT_STORY.read_text(encoding="utf-8") == text_story
        sys.exit(0 if (ok and ok_pt and ok_story) else 1)
    OUT.write_text(text, encoding="utf-8")
    OUT_PT.write_text(text_pt, encoding="utf-8")
    OUT_STORY.write_text(text_story, encoding="utf-8")
    print(f"{OUT.relative_to(ROOT)}: {len([r for r in en_rows if not r[0].startswith('$')])} EN overrides, "
          f"{len([r for r in pt_rows if not r[0].startswith('$')])} PT overrides")


if __name__ == "__main__":
    main()
