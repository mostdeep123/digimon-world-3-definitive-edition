# Super Rare hunts, recolour and hero skins

[Technical reference index](README.md) · [Player README](../../README.md)

## Super Rare hunts

### Rules

- Regional Rare Targets: one Digimon per battle, any thematic species (preferably one absent from the region), level =
  region average + 5, HP x4 capped at 30000, **never Galacticmon**. With a hunt active and the player in the target's
  territory, the regional Rare "gets in the way": the chain gives a chance from 2 wins instead of 6 (the Rush counts) and
  the party's flee against it drops to 40%.
- 12 Super Rares, one Digimon each, no repeats, **unlocked in sequence**: all are listed with the recommended level, the
  next opens when the previous is finished, finished ones can be repeated, the active one can be cancelled (the target
  heals). Levels 29 to 61, HP 15900 to 30000 (the early targets' bars are lower so that their damage percent stays near 300%).
- Each has a fixed territory: a sector (North/East/Central/West/South, a hand-made table) of one server.
- The target sits on a **random map** of the territory at a reachable **point**; a **temperature compass** guides between
  maps (graph distance) and inside a map (distance to the point). Stepping on the point starts the battle. The compass
  also shows up to 3 exits outside the territory, to lead the player there.
- The target fights alone; losing **25% of its bar** in a fight makes it flee to another random map, **keeping the HP
  lost**; each re-meeting makes it take **10% less damage**, stacking (tougher, not deadlier). Fleeing or losing keeps the hunt open. The Rush never
  skips a Super Rare. Leaving the territory leaves the target where it was.
- Reward: **1 crystal per hunt**, which sells high; no big Bits or XP bonus.
- Colour: a palette swap on Super Rares and regional Rares.
- **Tutorial:** a level-3 hunt (Ogremon in Central Park, near Asuka) that the Sepikmon gives in the Velvet Room. The
  first visit comes through Repeating Tom's news at story step 4: see
  [The story layer](story.md#the-story-layer-velvet-room-in-the-main-story). Its special rules (whole damage both ways,
  no level penalty or meeting buff, uncapped heal, no player flee, the blessed Blast) apply only until the tutorial hunt is
  won; repeating Ogremon afterwards is an ordinary level-3 hunt with the normal rules.

### Data

- `def_super_rares[13]` in `definitive_hunt_targets.c` (battle, slot, level, HP, sector, server, area, species, price, `stat_scale`, `damage_pct`).
  Row 0 is the tutorial `{204, 1, 3, 480, 2, 0, 0x1D, Ogremon, 1500}`; then the 12 in level order. The `area` field >=
  0 restricts a hunt to one area (the tutorial); -1 uses the whole sector. Knightmon's bar is 9900 HP (halved) so its
  charge-and-release Berserk Sword does not make that early hunt drag. Crystal price 8000 to 16000; crystals are
  sold at the Sepikmon's board (Square), not at the Black Market. Super Rares by order: MasterTyrannomon (29),
  Pharaohmon (37), Cherrymon (40), Knightmon (46), Whamon (46), WaruMonzaemon (47), BK Seraphimon (47), Kimeramon (52),
  Gryphonmon (56), GrapLeomon (57), HiAndromon (59), Kyukimon (61).
- Sectors (`def_hunt_sector_of` in `definitive_hunt_targets.c`): North, East, Center, West, South, each a list of world
  map areas, per server (Asuka, Amaterasu).
- **Map graph:** `tools/gen_map_graph.py --apply` -> `port/game/definitive_map_graph.c` (map event types 1, 10 and 14,
  and `WstagExit` vehicle/dynamic exits): 239 maps, 613 exits, 122 with encounters (`def_map_wild`); `def_map_distance` is
  a BFS.

### Logic (`definitive_superhunt.c`, pure)

- Order open/locked/done/active, repeat, cancel (heals), the draw of a map in the territory (`draw_map`).
- Target ground: a map with random encounters in the hunt's region that another map of its sector/server has an exit
  into (`target_map_node`). This leaves out the UG lakes that only hang off the no-territory underwater extras (0x241
  Suzaku, 0x2AE Zhu Que): the compass never crosses those extras, so a target there would show only once the player
  stood on its own map. A save or savestate holding a target there moves it into reach on load, keeping its HP lost.
- Territory: `hunt_region` / `hunt_map`. Compass zone: only maps of the hunt's own sector/server (`territory_of` ==
  `territory_of_hunt`), so another sector/server, Duel Island (the Digi-Eggs' maps, no territory) and the special maps
  with no territory (underground/underwater extras, area `0xFF`) show nothing. Inside the sector,
  `def_super_territory_distance` (BFS walking only that sector's maps) <= `DEF_SUPER_COMPASS_REACH` (3); a same-sector
  map with no route to the territory shows nothing.
- Temperature: distance inside that sector (`hunt_sector_distance`, BFS restricted to the territory's maps): COLD
  (>= 4 maps), COOL (2-3), WARM (1), HOT (on the target's map), BURNING (<= 120 px from the point); no route or outside
  the sector: NONE. The battle starts within `DEF_SUPER_POINT_RADIUS` (24 px).
- The point: the field sends candidates (`fieldstg_super_points` in `src/fieldstg/fieldstg_80087DB0.c`: a flood fill of 8
  neighbours over the collision layer in 16 px cells, seeded at the walkable floor nearest the player, encounter tiles
  only); the chosen point is the one at 2/3 of the distance.
- Battle: one enemy, the HP that is left, 10% less damage taken per re-meeting (`DEF_SUPER_BUFF_PCT` in `def_super_damage`, capped at 10 meetings), flee
  after losing 25% of the bar in one fight (counted in battle units, Super Hard included); the party's flee always works.
- Win: a crystal (cap `DEF_SUPER_CRYSTAL_CAP` 99), the hunt ends, `def_super_won_take` feeds the panel.
  `def_super_crystal_sell` returns the row's price.
- Rare chain inside the territory starts at 2 wins, sure at 6; a party flee against a regional Rare there is 40%.
- **Pace** (the hit of the player on a Super Rare, not on the tutorial's Ogremon while the tutorial is still under way, passes through `def_super_damage`, hooked
  after `wfightmn_cap_damage` in `fightstg_8008D3B4.c`; constants in `definitive.h`). The enemy's stats are flat
  across levels 29 to 61 (DEF ~750) while the player's grow until about level 36, so what makes the hunts last the same is
  the target's own `damage_pct` (221% to 468% of the player's damage), not its stats; the table was calibrated to a
  player of the recommended level (best attack stat from the cloud saves: ~480 at level 29, ~800 at 35-37, ~900 from 46) who
  needs ~5.5 hits on a weakness to make the first target flee, up to 10 for the last. Then, in order:
  - **Level**: the damage of the striking partner under the hunt's recommended level keeps `DEF_SUPER_UNDER_LEVEL_PCT`
    (85%) per missing level, never under `DEF_SUPER_UNDER_FLOOR_PCT` (5%); level above it adds nothing (the stats of the
    level are the bonus).
  - **No artificial damage cap**: there is no per-action or per-battle damage cap (only the game's standard 9999 per-hit
    ceiling), so strategic setups (buffs, debuffs, weaknesses, stagger, One More, Blast) deal their full scaled damage;
    the target still flees on its turn once it has lost `DEF_SUPER_FLEE_PCT` (25%) of its bar in that battle.
  - **Its blows**: the game's enemy damage counts `stat_scale` twice (the technique's power and the Attack), so a high
    scale made a target fell a partner in two blows and a low one harmless. Each target's `atk_pct` (38% to 175%) sets
    its strongest action at ~3.5 blows to fell a typical partner of the recommended level. The meeting buff is on the
    damage it takes, not on its stats, for the same reason (on the stats it grew its blows by its square).
  - **The three glass cannons**: WaruMonzaemon, Kimeramon and GrapLeomon (their personas already act 3x and have their
    Defense at 60%) take ~4 hits on a weakness to flee instead of 7.5 to 9 (`damage_pct` 367% to 468%), and their action
    fells a partner in ~4.5 blows, three of them per turn of the party: they hit hard and often and break fast.
  - **Their AI** (`def_super_ai_rows` in `definitive_hunt_targets.c`, applied by `def_super_ai` from `def_enemy_override`
    in the hunt's battle only, the disc's rules back everywhere else): one readable sign per target instead of the disc's
    coin flips. MasterTyrannomon's Master Fire every 3rd turn; Pharaohmon's Necro Mist on a partner that comes in whole
    and every 4th turn; Knightmon charges every 3rd turn and releases Berserk Sword on the next (the disc's first rule,
    "battle 30: basic attack", kept the hunt's battle 30 from ever charging); Whamon's Grand Wave every 2nd turn;
    WaruMonzaemon's HeartBreakAttack and GrapLeomon's Cyclone Turbine once a salvo; BK Seraphimon's Giga Heal every
    5th turn and Seven Heavens every 2nd; Kimeramon's Dark Elemental every second salvo (no "asleep: bomb" rule, it
    would sleep and bomb a partner twice in one salvo); Gryphonmon's Sylph Storm every 2nd turn and every turn under a
    quarter of its bar; Kyukimon's Blade Twister finishes a partner under 40/128 of its HP, every 3rd turn, and every
    turn under a quarter of its bar. HiAndromon's Atomic Ray (instant knockout, near certain against its wisdom) every 5th
    turn, at a low `atk_pct` (40%) so that the party has time to revive. Cherrymon and BK Seraphimon heal on a 17800
    bar: vampires that flee and come back. Each heal of a target's own (Giga Heal, a drain) gives back at most
    `DEF_SUPER_HEAL_CAP_PCT` (5%) of its bar (`def_super_heal`): Giga Heal's 8288 is more than the 25% it flees on, and
    uncapped it never fled.
  - The total is always under the cap, so the s16 HP cannot wrap and heal it. Instant knockout (`blocked[4]`) and the item
    0x55 (a fifth of its HP, `blocked[5]`) are blocked by `def_super_scale`; `blocked[5]` also stops the party's drain
    accessories in these battles. Poison, counters and item damage do not pass through the hook.
- **The Blast opens at the Ogremon** (`blast_unlocked` in `definitive.c`): the button and the DV Plug only work in the tutorial
  hunt's battle and for good once it is won. Igor gives the Plug on his Seiryu visit (`TALK05` 20, `def_story_igor_done`).
  **The blessed Blast** (the tutorial's battle while the tutorial is under way, or the first Blast of the game: story bit
  `DEF_STORY_BLAST_FIRST`): the Plug
  costs no TP, the form carries `DEF_SUPER_TUTORIAL_BOOST_PCT` 50% more and a Super Rare target no longer flees from that battle.
- **The Hunter's Mark** (key item 27, a Japanese tag slot the disc never gives; `ITMNAM/ITMINF 27`): the Black Market's replicas
  list ends with it, `DEF_HUNT_MARK_BITS` 300000 and two specific Amaterasu Cores (`BK Imperialdramon Core` from Amaterasu City
  and `Vikemon Core` from Wind Prairie). Holding
  it a Rare Target leaves 2x its item (`rare_won`) and a Super Rare 2x its crystals (`def_hunt_mark_mult`). Tests:
  `tests/port/definitive_market.py`.

### Screen, compass, call (`definitive_superhunt_screen.c`, `def_superhunt_frame` in the field's idle step)

- **Seiryu City call:** the story layer's step-4 hook (Repeating Tom's news on the inn's stairs opens the ways in; Igor
  shows the room, the screen cuts, the Sepikmon calls the player over with `TALK05` 17). `dw3_velvet_pull` has no
  caller. `DEF_SUPER_FLAG_MET` (1) marks the Sepikmon's first meeting.
- **The board:** 13 hunts with level, state (NEW/ACTIVE/DONE/--), where (sector and server, or "Central Park near Asuka
  City"), HP left, crystals and price. Confirm starts; confirming twice cancels the active one; Square sells a crystal;
  Circle/Triangle exits. On the first opening the tutorial starts by itself (`DEF_SUPER_FLAG_TUTORIAL` = 2). R1 and L1
  turn its three pages in a loop (hunts -> skins -> item locations -> hunts, and back), each hint naming the pages the
  shoulders reach; L1 on the hunts opens the item page at its last tab, R1 on it comes around to the hunts.
  (`items_enter`, `items_leave`, `board_input`, `skins_input`, `items_input` in `definitive_superhunt_screen.c`.)
- **Reward panel** after a win: "Hunt reward: <species> Crystal".
- **Compass:** polygons on layer 0x1004 (no heap window), a word and 5 coloured bars; in Portuguese in the PT build.
- **MATERIALS screen** (`definitive_materials.c`): crystals after the Cores, one per hunt, "???" until won; names over 21
  letters cut the species with a dot (`MAT_FIT`, `$MatCut`: "MasterTyrann. Crystal", "Cristal de MasterTyr.").
- Texts: `$Sup*`, `$MatCrystal`, `$MatCut` and TALK05 14/15 in `tools/text_override/en.txt` and `pt.txt`.

### Testing

- Host: `tests/port/definitive_superhunt.py` (+ driver), `definitive_hunt.py`, and the tests that link
  `tests/port/definitive_super_stub.c` (bestiary, dri, market, buffs). All in `scripts/test.sh`.
- A savestate is valid only for the binary that wrote it: after building, make a new one.
- Through the MCP (`mcp__dw2003__*`): `mem_write` on `st` (hunt state; `st+1` = hunts done), `run` (the point), `hunt+1`
  (forces the regional Rare on the next battle), `skin_hero`. In Phoenix Bay: right for 200 frames, down for 250 gives an
  encounter (the Rush question; Confirm fights).
- To play in Portuguese through the MCP: write a settings file with `{"schema": 1, "video": {"window": false}, "mods":
  {"preset_language": {"enabled": true, "language": "portuguese"}}}`, pass its path as `game_start`'s `config`, then
  `state_load` an English state. To see the Super Rare colour without hunting: with a hunt active, `mem_write` `run+6`
  (`run.battle`) = 1 before an ordinary battle, so `def_super_battle_ready` holds for it.
- The 40% flee against a regional Rare in an active hunt's territory is covered by the host test
  (`definitive_hunt_driver.c`: a draw of 39 flees, 40 does not; the call is in `fightstg_8008D3B4.c` before the game's
  escape rule).

### Save

The last 24 bytes of record 2 (`DEF_SUPER_RECORD`, `definitive_bestiary.c`; far from the Blast data that grows from the
start): 0 active+1, 1 hunts done, 2-3 map, 4-5 HP lost, 6 meets, 7 flags, 8-20 crystals. The hero skin uses the byte
just before them (`REC2_SKIN`).

## Recolour (palette swap of rare foes)

`port/game/definitive_recolor.c`: regional Rare 120 degrees, Super Rare 200 degrees (`rc_degrees`, adjustable), and the
Blast dark forms through the same path (`DEF_RECOLOR_DARK`: luminance 40%, slightly purple).

- An enemy enters `fightstg_slots_add` with model id >= 0x10 (0x10 in the opening script, 0x11 on an entrance); the party
  is 0 (1 on an entrance or a Blast form).
- **Why it is done on the CLUT, not at upload:** a battle Digimon's texture is a 16-bit VRAM page holding 4/8-bit texels and
  CLUT rows together, so recolouring at upload turns into noise. So when the texture loads (`fightstg_model_update`) the
  page is remembered (`def_recolor_texture_loaded`), and each CLUT the mesh uses (the texture command,
  `fightstg_model_mesh_set_texture`) is read from VRAM (`psyq_gpu_vram`), rotated and written back once
  (`def_recolor_mesh_clut`).
- Each model has its own VRAM page (`fightstg_slots_vram`), so the party does not change even when it is the same species.
- A boss may be the Rare Target of several regions, with a different
  colour in each. Today the 71 targets are 71 distinct species, so nothing repeats; if one ever does, `rc_degrees` must
  turn the hue per region (for example the target's index times a step, skipping the Super Rare's 200 degrees) instead
  of the fixed 120 degrees every regional Rare uses now.

## Hero skins

`port/game/definitive_skins.c` with the hook `port_girls_reskin` in `girls_power.c`. The choice screen is a page of the
Sepikmon's board.

- Skins are **for the hero only** (Kail, or Junior without Girls Power); the player's Digimon keep their own colours.
  **Each hunt won unlocks one skin**.
- 13 recipes, one per hunt (`DEF_SKIN_COUNT` = `DEF_SUPER_COUNT`): skin n opens when `def_super_done() >= n`, so the Ogremon
  tutorial gives the first. Skin 0 is the hero's own colours, always open. Each recipe has two parts, **hair** (the cap on
  Junior) and **clothes** (everything but skin and transparency). A part is either `ROT` (a hue turn from the hero's own
  colours, with saturation % and light %: used for black, silver and white, which are greys) or `TINT` (every colour of
  the part takes one hue and keeps its lightness, so the shading stays; a near-grey colour gets `TINT_MIN_SAT` first).
  Skin colours never change.
- The set (every skin changes the hair or the clothes visibly; hair hues keep away from pink and light blue): 1 Black
  Hair (the tutorial's), 2 Green Hair, 3 White Outfit, 4 Gold Hair, 5 Red Outfit, 6 All Black, 7 Purple Hair, 8 Navy
  Outfit, 9 Silver Hair, 10 Ocean (hair and clothes), 11 Sunset (orange hair, purple clothes), 12 Wild Colors (lime
  hair, magenta clothes), 13 Silver and Black. PT: Cabelo Preto, Cabelo Verde, Roupa Branca, Cabelo Dourado, Roupa
  Vermelha, Todo Preto, Cabelo Roxo, Roupa Marinho, Cabelo Prateado, Oceano, Pôr do Sol, Cores Malucas, Prata e Preto.
  Names are `$Skin0..$Skin13`; recipes are in `skin_recipes`.
- `def_skin_set_hero` accepts only an open skin; `def_skin_worn` is the one the sprites use (0 in a replay script or when
  the chosen skin is locked, for instance a card with fewer hunts).
- Painting (`girls_power.c`): the hero's field sprites are 4-bit frames, each with its own 16-colour CLUT. The hero files are
  the ones Junior's actors use (0x186, 0x187, 0x3C9..0x3CC); with Girls Power they become Kail when cdload reads them. The
  hair and skin indices come from each person's `GpWho` masks (Kail hair 4/6/14, skin 1/2; Junior cap 2/3/7, skin 8/9).
  `gp_skin` always starts from the hero's original CLUT (`gp_ref_kail.clut` or `gp_ref_junior.clut`), so repainting never
  accumulates and a frame with another CLUT is left alone. `port_girls_reskin` (every field frame, from
  `def_superhunt_frame`) repaints files already in memory when the worn skin changes; no map change is needed (it shows on
  the next animation frame; a standing sprite does not return to VRAM). `port_girls_refresh` (New Game, card read) also
  drops the files when the skin changes.
- Save: 1 byte in record 2 (`REC2_SKIN`), out of range reads as 0; savestate `def_skin_savestate`.
- Test: `tests/port/definitive_skins.py` (+ driver): unlock, worn skin, CLUT (hair and clothes change; skin, transparency
  and STP bit stay; no colour becomes transparent) and save.
- **Skins page:** R1 on the board opens "Hero Skins", R1 again goes on to the item page ("Where to find it"), L1 goes
  back to the hunts; the 14 listed, WORN on the one worn (palette 3, the
  active hunt's colour: the small font's green draws its O oddly), "--" and a dim name on locked ones, the info line
  names the hunt that unlocks a locked one; the confirm button wears an unlocked one (`skins_fill`, `skins_input` in
  `definitive_superhunt_screen.c`; texts `$SupSkinsTitle`, `$SupSkinWorn`, `$SupSkinFrom`, `$SupSkinOwn`,
  `$SupSkinOriginal`, `$SupSkinSet`, `$SupSkinLocked`, `$SupKeysSkins`); the hunt reward panel shows "New skin: <name>"
  under the crystal on a hunt's first win only (`def_super_won_take(&first)`, `$SupSkin`; a hunt won again unlocks
  none), `port_girls_savestate` keeps `gp_painted` and `gp_skinned`; a new skin shows on the next animation frame, so
  after under a second of walking. Portraits, menus (status, Digi-Lab) and the name/card screen keep the unskinned hero
  (other images; `port_girls_tim` swaps Junior's for Kail's, without a skin).
- **Item locations page ("Where to find it", `definitive_itemloc.c`):** the last of the board's three pages; R1 from the
  hunts or skins opens it, L1 returns to the skins and R1 comes around to the hunts. A tab per town and the Black Market
  last, switched with the left and right arrows (wrapping: left on the first town reaches the Black Market); the arrows
  and the tab counter flank the name in the top bar. Up/down picks an item (wrapping); the left panel shows its level,
  sector/server, where it is found and the count held versus needed. Texts: `$IlTitle`, `$IlKeys` and the item
  sub-keys; tabs via `def_il_tab_count`, `def_il_tab_market`, `def_il_tab_town`; test `tests/port/definitive_itemloc.py`.
