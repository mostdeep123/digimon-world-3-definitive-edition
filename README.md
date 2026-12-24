<p align="center"><img src="docs/images/definitive/hero.svg" width="900" alt="Digimon World 3: Definitive Edition. Find the weakness. Stagger. One more. Pass the baton."></p>

<p align="center"><b>English</b> · <a href="README.pt-BR.md">Português (Brasil)</a> · <a href="README.fr.md">Français</a> · <a href="README.de.md">Deutsch</a> · <a href="README.it.md">Italiano</a> · <a href="README.es.md">Español</a></p>

<p align="center"><a href="https://dw3.al4x.dev/">Digimon World 3: Definitive Edition website</a> · <a href="https://discord.gg/6wjUsySXDn">Discord</a></p>

<p align="center">
  <b>Digimon World 3, as it could have been.</b><br>
  A fan remaster that runs natively, with no emulator, on RK3326 handhelds, Android phones and PC.
</p>

<p align="center">
  <sub><b>Free</b> · <b>no emulator</b> · <b>bring your own disc</b> (the European <i>Digimon World 2003</i>) ·
  in English, Portuguese (Brazil), French, German, Italian and Spanish · PortMaster release in testing</sub>
</p>

<p align="center">
  <a href="#get-started">Get started</a> ·
  <a href="#battles-you-think-through">Combat</a> ·
  <a href="#a-journey-that-respects-your-time">Progression</a> ·
  <a href="#the-hunt">The hunt</a> ·
  <a href="#the-velvet-room">Velvet Room</a> ·
  <a href="#a-story-that-listens">Story</a> ·
  <a href="#blast-and-the-chosen-evolution">Blast</a> ·
  <a href="#super-rare-hunts">Super Rares</a> ·
  <a href="#play-anywhere">Platforms</a> ·
  <a href="#whats-left">What's left</a>
</p>

<a href="https://recomplauncher.com/game/digimon-world-3-definitive-edition"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

---

In 2002, *Digimon World 3* gave us a whole Digital World to walk through, a partner team to raise, and a battle
system that mostly asked you to press Fight until the grind was over. Many players stopped around level 40, long before
the late game.

The **Definitive Edition** keeps the journey and rebuilds what surrounds it. Battles turn on elemental weaknesses, in
the spirit of *Persona*: find the gap, stagger the enemy, take one more action, pass the baton. The late game arrives
where players used to give up. Every region hides prey worth hunting, and what you bring back pays for gear no shop
ever sold. A mysterious blue room opens in the inns as the story moves on, with guests, dreams and a choice or two of
your own. You can play as **Kail**. And your old save still works.

<p align="center"><img src="docs/images/definitive/shots/battle-weak.gif" width="640" alt="A Thunder technique hits a weakness: WEAK!, the enemy staggers, and you act again; Inspect now shows the family you found."></p>
<p align="center"><sub>A Thunder technique finds a weakness: <b>WEAK!</b>, the enemy staggers, and the turn is yours again.</sub></p>

<table>
<tr>
<td width="50%" valign="top">

**⚔️ Fights you think through**<br>
Seven elements in five families, carried by magic alone. Hit a weakness, stagger, earn one more action, chain it.

</td>
<td width="50%" valign="top">

**⏳ Less grinding, same journey**<br>
The late game lands around level 40-50. Forms level 14× faster and the whole party grows together.

</td>
</tr>
<tr>
<td valign="top">

**🧭 A reason to roam**<br>
Winning streaks bring out each region's Rare Target. Materials feed the forge, the Black Market and the DRI Gauntlet.

</td>
<td valign="top">

**🚪 The Velvet Room**<br>
A room between worlds that grows with the story: a host who reads your partners' futures, a hunt master, a dealer.

</td>
</tr>
<tr>
<td valign="top">

**🔥 Blast and the Chosen Evolution**<br>
A cursed power with a price, a quest to purify it, and one partner who earns a Mega form of their own.

</td>
<td valign="top">

**🎮 Play anywhere**<br>
Handhelds, Android and PC, 16:9 widescreen, GPU renderer and shaders, and free cross-play cloud saves.

</td>
</tr>
</table>

> [!IMPORTANT]
> **This repository contains no game data.** You need your own copy of *Digimon World 2003 (Europe) (En,Fr,De,Es,It)*,
> raw `.bin` + `.cue`, MODE2/2352, 692,146,560 bytes, SHA-1 `457cb233349ba841e03b33d8060f8fbcadd45cb3`.
> This project is not affiliated with or endorsed by Bandai, Bandai Namco or Sony.

## Get started

**Handhelds (PortMaster)**

> [!NOTE]
> **The PortMaster release is in progress**: the port is in its testing phase on the PortMaster Discord. It is not in
> the PortMaster catalogue yet, but it was already run, under emulation, on every custom firmware of the test matrix.

1. Download `dw3.zip` from the [releases](https://github.com/al4xdev/digimon-world-3-definitive-edition/releases) and
   unpack it into your PortMaster `ports` directory.
2. Copy your disc image into `ports/dw3/game/`.
3. Start *Digimon World 3* from the ports menu.

Tested devices, install details and known issues: [`.ci-cd/portmaster/README.md`](.ci-cd/portmaster/README.md).

**Android (arm64, Android 7 or newer)**

1. Download `dw2003-*-android-arm64-v8a.apk` from the
   [releases](https://github.com/al4xdev/digimon-world-3-definitive-edition/releases) and install it (allow installs
   from your browser or file manager).
2. Tap **PLAY**, then pick your `.bin` (and `.cue`) in the system's file picker: the app copies them in.
3. The arrows in the top right corner move and resize the touch controls; the one in the top left hides them. A
   gamepad works too, and the touch controls step aside while it is connected.

**PC (Linux and Windows)**

1. Unpack the PC release (an AppImage on Linux, a `.zip` on Windows), or run `./launcher/dw3-launcher --sdl` from a
   built checkout.
2. Pick your `.cue` / `.bin` on first launch (change it any time under `GAME > DISC IMAGE`).
3. Open `VIDEO` for **Widescreen** (it follows your screen's shape, up to 16:9), **Fullscreen**, **`FILL` or
   `INTEGER`** scaling, the internal **resolution** (3X by default), the **GPU** or software renderer and the screen
   **filters**. The launcher updates itself when a new release is out.

**Coming from an older version?** Saves from **0.9.1 or newer** open and play: the launcher brings its settings and
the expansion save beside the card (`card1.def.json`) up to date by itself, keeping a backup. Saves from **before
0.9.1** are not migrated (start a fresh save). Original PS1 saves open and play too — run
`tools/convert_save_mp.py card1.mcd` once for the new MP and TP tables (it keeps a backup).

---

## Battles you think through

<p align="center"><img src="docs/images/definitive/combat-loop.svg" width="800" alt="Hit a weakness: WEAK!, the enemy staggers, and you act again. Then hit another weak family, Baton Pass, or any other blow (+0.2, the stagger ends). OVERFINISH: a knocked-out foe pays 10% of each hit in Bits."></p>

Every enemy has weaknesses and resistances across **five element families**: Fire, Water + Ice, Wind,
Thunder + Machine, and Dark. Paired elements always share their value, so a family is either weak, neutral or
resisted as a whole.

**Only magic carries an element.** Physical is purely physical: a physical technique or a basic attack never hits a
weakness and never earns ONE MORE; against a staggered enemy it gets the flat bonus of "any other blow" below (+0.2). If
you know the original game, its elemental physical moves (Hot Head and the like) are elemental magic here. The technique
lists say it at a glance: where the game drew its red (physical) and blue (magic) marks, you now see a fist for a
physical blow and the element's picture for magic.

- **Hit a weakness** with elemental magic: a slanted **WEAK!**, the enemy **staggers**, and you get
  **ONE MORE** action. Each weak family pays out once per round, so two weaknesses chain into several actions in a row.
- **While it is staggered**: hit another weakness, switch partners with a free **Baton Pass** and keep your turn
  (once a round), or land any other blow for a bonus that ends the stagger.
- **OVERFINISH**: knock an enemy out with a blow that earns one more action and it stays down for it. Every hit on it
  pays Bits.
- **You open the fight** unless you are ambushed, and turns alternate. An enemy twice as fast acts twice, and the INFO
  panel's turn queue shows it. Your own Speed lead is a chance of an extra action each time you act (at most 25%); your
  sure extra actions come from One More.
- **Your blows almost never miss**: 5% at Speed 1, down to 1% at 999, whatever the enemy. Each later strike of a
  multi-hit misses a little more.
- **You hear it, too**: a different sound for a weakness, a neutral hit and a resisted one.

<table>
<tr>
<td width="50%" align="center"><img src="docs/images/definitive/shots/battle-baton-pass.gif" alt="While the enemy is staggered, Baton Pass swaps in WarGreymon without losing the turn."><br><sub><b>Baton Pass</b>: a free switch that keeps your turn</sub></td>
<td width="50%" align="center"><img src="docs/images/definitive/shots/battle-overfinish.gif" alt="Hits on a knocked-out enemy show OVERFINISH! and pay Bits."><br><sub><b>OVERFINISH</b>: the enemy stays down, and every hit pays</sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/definitive/shots/battle-tag.png" alt="Tag opens a close-up of your bench partner with its forms in a ring; Switch or Baton Pass, which keeps your turn."><br><sub><b>Tag</b>: your partner's forms, then Switch or Baton Pass</sub></td>
<td width="50%" align="center"><img src="docs/images/definitive/shots/battle-digivolve.gif" alt="Digivolve opens a close-up of your Digimon with its forms in a ring and a live 3D preview; confirm twice and it digivolves."><br><sub><b>Digivolve</b>: the forms in a ring, with a live 3D preview</sub></td>
</tr>
</table>

<p align="center"><img src="docs/images/definitive/weakness-discovery.svg" width="800" alt="INFO starts at ???. A Fire hit shows RESIST, an Ice hit shows Water + Ice WEAK, Resist Down turns neutral Wind into a weakness, and Libra reveals the rest."></p>

**Knowing your enemy.** Nothing is hidden, but you have to find it out. **INFO** (`L2`) shows the enemy's five
families as you learn them, `???` until then, and who acts next; **Libra** (1000 MP) reveals them all at once; the **Bestiary**,
a screen of its own with each Digimon turning in 3D, keeps what you have learnt about every species, Rare Target, Super
Rare and DRI line, with its Hunt Materials. Every technique list marks each technique (a fist, or its element), and every
description was rewritten from what the technique really does ("Fire magic. Sleep chance.").

<p align="center"><img src="docs/images/definitive/shots/bestiary.gif" width="640" alt="The Bestiary: every species, Rare Target, Super Rare, DRI line and dark form, with its weaknesses, Hunt Material and a 3D model."><br><sub>The Bestiary, a screen of its own: tabs by kind, weaknesses as you learn them, each Digimon turning in 3D.</sub></p>

**Your stats changed jobs.** Your Digimon's old elemental "tolerance" stats became **affinity**: they no longer
defend, they power your attacks of that element against a weakness or a staggered foe. **Defense** now guards against
magic, and **Spirit** is purely your magic attack.

<p align="center"><img src="docs/images/definitive/damage-scale.svg" width="800" alt="Multiplier: resisted 0.5, neutral 1.0, no element staggered 1.2, neutral staggered 1.2 to 2.0, weakness 1.5 to 2.3, weakness staggered 1.7 to 3.3. Affinity: your old elemental stats now power your attacks, up to 0.4 for Fire and Wind and 0.8 for the pairs and Dark."></p>

**Buffs that make a plan.** Buffs and debuffs come in three fixed tiers and never stack, so the strongest one wins;
one to three arrows on the HUD show the tier. Debuffs land on bosses in full: **Resist Down** and **Mega Break** can
open a weakness that was not there, one tier deeper with each use, up to three. Four
techniques were remade for this (Libra, Relay, Resist Down, Mega Break), and the rookies that were starved of MP are
not any more.

**Status that is worth a turn.** Poison, Sleep and Confusion land more often the more your **Wisdom** passes the
target's, and much more often on a **staggered** target. Bosses are no longer immune: they take them at a reduced chance
(Paralysis still never lands on one). **Poison** now bites every turn for a set amount built from the technique, your
Wisdom, your Spirit and your Wind affinity, up to 8% of an enemy's max HP a turn. Sleep and Confusion hold an enemy for
two turns: use them to heal or set up the stagger. The rules and a worked example are in
[the combat reference](docs/definitive-edition/combat.md#status-and-poison-for-the-player).

**Enemies with a rule of their own.** Rare Targets, Super Rares, the DRI lines, some story bosses and, from level 10,
about half the common species bring a twist: a **guard** that takes only 30% of your damage until you stagger it, a
**red guard** that only a blow on its weakness gets through, a **SHIFT** that changes its weakness (and its colours)
every few turns, a **speed** two or three times yours, or resistance to everything with a soft Defense. INFO marks them
with a `!` and draws one picture per rule, explained in plain words at its foot. What you learn of one is saved, and
the next time you meet it, INFO remembers. Two story fights are chameleons too: the Oikawa's VenomMyotismon (behind a
guard, a new weakness every 3 turns) and the Time Room's leaders (every 2).

<p align="center"><img src="docs/images/definitive/tempered-by-fire.svg" width="800" alt="Tempered by Fire: from Lv28 to Lv34 enemy elemental hits scale up to 2.5x or 3.1x, and Fire tempers the bonus linearly down to 1.0x at enemy level times 16."></p>

**Tempered by Fire.** From enemy level 28 to 34, enemy elemental hits grow up to **2.5×** (**3.1×** for strong
techniques), less as your five stats outgrow the area. Your **Fire** stat tempers that bonus, down to none at the
enemy's level × 16 (448 at Lv28, 720 at Lv45). The gyms' guide explains it.

<p align="center"><img src="docs/images/definitive/shots/battle-persona.png" width="640" alt="INFO on a Woodmon marked with !: two rules, SHIFT every 2 turns and a guard that takes only 30% until staggered."></p>

<p align="center"><img src="docs/images/definitive/hud.svg" width="800" alt="Battle HUD: Bag L1, Tech R1, Fight A, Run X, Digivolve Y, Tag B, Info L2, Blast R2. Rebindable from BATTLE HUD in the launcher."></p>

**A battle HUD with a button per action**, drawn as your pad and rebindable from the launcher. Tech and Bag unfold
as a sheet beside the enemy's INFO, Tag and Digivolve open a close-up of your partner with a ring of choices and a live
3D preview, the Blast button is the gauge itself, and Run asks before you flee. It remembers your last technique and
item, buffers early presses, and battle text never stops the fight.

<p align="center"><img src="docs/images/definitive/shots/battle-inspect.png" width="640" alt="The direct-button battle HUD and the INFO panel showing the weaknesses found so far."></p>

<details>
<summary><b>The numbers, for the curious</b></summary>

| The hit | Multiplier |
|---|---|
| Resisted element | 0.5 |
| Neutral element | 1.0 |
| Weakness | 1.5 + affinity |
| Neutral element, staggered target | 1.2 + affinity |
| Weakness, staggered target | 1.7 + 2 × affinity |
| No element, staggered target | 1.2 |

Affinity grows with the square of the stat, up to 0.4 for Fire and Wind and up to 0.8 for the pairs and Dark, so the strongest hit is 2.5 or 3.3.
Buff tiers are +20 / +35 / +50% and debuffs −15 / −25 / −35%. The whole calculation, step by step with a worked
example, is in [the combat reference](docs/definitive-edition/combat.md).

<p align="center"><img src="docs/images/definitive/buffs.svg" width="800" alt="Buffs +20/+35/+50%, debuffs -15/-25/-35%, lasting 2 to 4 turns. They never stack: the stronger tier wins, and the opposite sign overwrites."></p>

</details>

## A journey that respects your time

<p align="center"><img src="docs/images/definitive/progression.svg" width="800" alt="Training points added up: the Definitive Edition gives 7, 9, 30 then 0 TP a level, 613 by level 50, against the original's 5 every level, 490 by level 99. Also: guaranteed training after three imperfect sessions, forms level 14x faster, the whole party earns XP, boosters drop 15 at a time."></p>

- **More training points, sooner.** By level 50 a Digimon has earned more TP than the original gave by level 99 (613
  against 490), and levels 41 to 50 are where you shape its stats.
- **Guaranteed training.** Three sessions without a perfect result and the fourth succeeds on every round.
  Resistance training no longer costs a stat.
- **Forms level 14× faster**, so trying a new digivolution is fun instead of a chore.
- **The party grows together**: a partner on the bench earns the same experience, and each Digimon's three chosen
  forms earn form experience whether they fought or not.
- **Requirements on screen**: the Digi-Lab shows what each next form needs and how far you are ("Greymon Lv 5 (3/5)").
  Fast form levels do not skip the journey: a Perfect form waits for your Digimon's level 20, a Mega for level 40.
  The digivolution animation plays in full once, then short; hold a button to skip it.
- **Card boosters drop 15 at a time**, so building a deck does not take a second playthrough.
- **Hard Mode**, chosen on New Game: your party is two Digimon instead of three, for the whole game.
- **Super Hard**, any time: carry the Demon Bell from the Velvet Room and enemies get 50% more speed and hit 25% harder
  while your blows deal half, but pay double Bits and experience and triple the common materials. Hand it back to turn
  it off.

## The hunt

<p align="center"><img src="docs/images/definitive/hunt-chain.svg" width="800" alt="The hunt chain: each random battle won in a region adds one; past 5 wins the Rare Target may come out (20% at 6, certain at 10). It fights alone with its colours turned 120 degrees, and gives its region's rare Core, an R-Booster pack and 10x experience."></p>

Optional, and open all game long. Every random battle you win adds to the **hunt chain** of the region you are in.
Past five wins, the next encounter may be the region's **Rare Target**: a recoloured, tougher boss on its own,
certain by the tenth win. Each of the 71 regions has its own species, and each drops its own **Core** for your
collection.

<p align="center"><img src="docs/images/definitive/economy-flow.svg" width="800" alt="From the hunt to your gear: commons from random battles and rare Cores from Rare Targets go to the forge in every shop, the Black Market and the DRI Gauntlet, which give shop equipment, 16 replicas and the Power accessories."></p>

- **Hunt Materials**: sixteen common ones by level band, from Bit Shard to Obsidian Digizoid, and 71 rare Cores. The
  Bestiary tells you who drops what.
- **The forge**: every shop's weapons, armour and accessories ask for the materials of the regions around it. The
  description shows what you have and what you lack.
- **41 equipment variants** built around a style: Speed weapons, Elemental gear that raises your affinity, Tank armour,
  Trade-off accessories.
- **The Black Market**: trade a Core for twelve commons, or two bosses' Cores for one of 32 **replicas** no shop
  sells, from the Power S accessories to five ultimate weapons (and, at the very end of the list, a mark every hunter
  wants).
- **The DRI Gauntlet**: the DRI Agents replay classic Tamers' battles, sixteen lines in all. One fight, four stages,
  Rookie to Champion to Ultimate to Mega with a **DIGIVOLVE!** between them, and a Power accessory for the Champion,
  the Ultimate and the Mega you fell. A Power accessory raises its element's stat by 60, 120 or 200: more affinity.
- **Prices** of advanced gear went up and resale went down, so a lucky find no longer sells for a fortune and the Bits
  from OVERFINISH have somewhere to go.

<p align="center"><img src="docs/images/definitive/shots/black-market-replicas.png" width="640" alt="Oikawa's Black Market: legendary replicas cost Rare Cores."></p>
<p align="center"><sub>The Black Market's replicas: two bosses' Cores and the Bits, and the gear is yours.</sub></p>

<details>
<summary><b>The DRI Gauntlet's sixteen lines</b></summary>

| Agent | Line | Stages and levels (Rookie to Mega) | Rewards |
|---|---|---|---|
| Ken | Kotemon | Kotemon 21, Dinohumon 24, Kyukimon 27, Marsmon 30 | Wind Power 1, 2, S |
| Yang | Monmon | Monmon 25, Hookmon 28, Armormon 31, GuardiAngemon 34 | Water Power 1, 2, S |
| Yuji | Kumamon | Kumamon 29, Grizzmon 32, GrapLeomon 35, Cannondramon 38 | Metal Power 1, 2, S |
| Bob | Veemon | Veemon 33, ExVeemon 36, Paildramon 39, Imperialdramon 42 | Bolt Power 1, 2, S |
| Kazuki | Patamon | Patamon 37, Angemon 40, MagnaAngemon 43, Seraphimon 46 | Wind Power 1, 2, S |
| Michael | Renamon | Renamon 41, Kyubimon 44, Taomon 47, Sakuyamon 50 | Ice Power 1, 2, S |
| Johann | Agumon | Agumon 45, Greymon 48, MetalGreymon 51, WarGreymon 54 | Fire Power 1, 2, S |
| Jimmy | Guilmon | Guilmon 49, Growlmon 52, WarGrowlmon 55, Gallantmon 58 | Dark Power 1, 2, S |
| Ken | Musyamon | Kotemon 53, Musyamon 56, Knightmon 59, MetalGarurumon 62 | Ice Power 1, 2, S |
| Yang | Terriermon | Hagurumon 57, Guardromon 60, Antylamon 63, MegaGargomon 66 | Metal Power 1, 2, S |
| Yuji | Kuwagamon | Kunemon 61, Kuwagamon 64, Okuwamon 67, GranKuwagamon 70 | Bolt Power 1, 2, S |
| Bob | Wormmon | Kunemon 65, Stingmon 68, Paildramon 71, Imperialdramon-F 74 | Bolt Power 1, 2, S |
| Kazuki | Devimon | DemiDevimon 69, Devimon 72, Myotismon 75, MaloMyotismon 78 | Dark Power 1, 2, S |
| Michael | Angewomon | Kiwimon 73, Angewomon 76, MagnaAngemon 79, Phoenixmon 82 | Water Power 1, 2, S |
| Johann | Agumon (dark) | Agumon 77, Greymon 80, SkullGreymon 83, BK WarGreymon 86 | Fire Power 1, 2, S |
| Jimmy | Impmon | Goburimon 81, Flarerizamon 84, Megadramon 87, Beelzemon 90 | Dark Power 1, 2, S |

Lines are listed from the easiest to the hardest. The Rookie gives no reward; Power 1 comes from the Champion, 2 from
the Ultimate and S from the Mega, each the first time you reach it. Losing is no game over: you are back on the field
as you were, with HP and MP restored (spent items stay spent). Unlock costs, the forge's recipes and every variant are
in [the hunt reference](docs/definitive-edition/hunt-and-economy.md).

</details>

## The Velvet Room

<table>
<tr>
<td width="50%" align="center"><img src="docs/images/definitive/shots/velvet-way-in.gif" alt="A soft blue light in the inn marks the way into the Velvet Room."><br><sub>A soft blue light in an inn, and the way opens</sub></td>
<td width="50%" align="center"><img src="docs/images/definitive/shots/velvet-room.png" alt="The Velvet Room and its guests."><br><sub>The room at its fullest, with Kail as the hero</sub></td>
</tr>
</table>

Somewhere in the Digital World, a blue room waits between the servers. At first its doors are shut. Then a rumour
goes around Seiryu City, and in every inn a soft **blue light** starts to breathe on a piece of the scenery. Stand in
it, press Circle, and you are inside.

<p align="center"><img src="docs/images/definitive/velvet-room.svg" width="800" alt="The Velvet Room grows with the story: Sepikmon at step 4, Igor and Gennai at 10, Guilmon with the Demon Bell at 16, Etemon and the pig at 22, Oikawa's Black Market once he is beaten, and the Time Room before the point of no return."></p>

The room **grows with the story**. Its guests arrive one by one:

| Guest | What they do |
|---|---|
| **Igor**, the host | reads your partners' DNA forms and what they still need; now and then, he dreams with you |
| **The Sepikmon** | the hunts' master: Super Rare hunts, their crystals and the hero skins they unlock |
| **Gennai** | the Blast quest and the Chosen Evolution |
| **Guilmon** | keeps the Demon Bell, Super Hard on demand |
| **Etemon** | at the piano. He has heard this music in another game, and he will play your own MIDI files in random battles, each at its own volume |
| **The pig** | an actor the game shipped and never used, at last on stage; moves 100 points from one stat (or Affinity) of a partner to another, for a price that climbs with each swap (1,000 Bits the first time, 10,000 the second, 100,000 from the third on) |
| **Oikawa** | behind the counter, once you have earned it: the Black Market |

The room plays its own arrangement of *Aria of the Soul*, and a **Guardromon network** ties the inns together: save or teleport
from any Guardromon to the ones you have met.

## A story that listens

The Definitive Edition does not change where the story goes. It changes how it is told, and gives you a voice in it.

<p align="center"><img src="docs/images/definitive/npc-time.svg" width="800" alt="The main quest runs from Asuka to Amaterasu; three people at its side: one you kept visiting ends with a bond, one you saw now and then goes their own way, one you never visited lived their story anyway. You will not bond with everyone, and you are not meant to."></p>

- **Everyone has their own time.** The people you meet live their own stories, and those stories move on with the
  main quest, with or without you. Spend your time with them while you can: you will not bond with everyone, and you
  are not meant to. Whoever you leave behind carries on without you, and you will see where it took them.
- **Igor's dreams.** At a few turning points he pulls you into the room alone and asks you something. There is no
  wrong answer, and he remembers what you said.
- **Your choices, and their echoes.** Over 135 scenes and 27 NPC mini-arcs let the hero answer in their own words, with
  hundreds of later lines changing based on what you chose. Every decision is remembered — shaping bonds, reputation, and
  10 boss battles, which can make the adventure easier or harder.
- **A rewritten script** (written and personally curated in Brazilian Portuguese, with English, French, German, Italian
  and Spanish translated from it): the childish lines grown up, the order and the quests untouched, and the hero
  written for whoever is playing. The script embraces the humor, slang and spirit of classic 80s and 90s Brazilian
  anime dubs.
- **A hooded figure** blocks the way in the Bug Maze, and **a room where time stands still** waits before the point of
  no return, to make sure you are ready.
- **The last battle is not where it used to end.** No more on that here.

## Blast and the Chosen Evolution

<p align="center"><img src="docs/images/definitive/blast.svg" width="800" alt="Blast: fill the gauge with WEAK, stagger, extra actions and OVERFINISH, set it off with R2, take a dark form and pay the price. Purify ten forms to earn the Chosen Evolution."></p>

Win the tutorial Super Rare hunt and a new power wakes up. Fighting well fills the **Blast Gauge**: weaknesses, staggers, OVERFINISH. When it is full, `R2` unleashes your
partner's **dark form**. It is power, and it has a price: the battle ends with HP and MP at 1, stats down until an inn,
and a partner too overheated to digivolve. Someone in the Velvet Room knows how to purify it, if you can trust them.
At the end of that road, one partner earns the **Chosen Evolution**: a Mega form of its own, with no curse.

## Super Rare hunts

<p align="center"><img src="docs/images/definitive/super-rare-compass.svg" width="800" alt="Super Rare hunts: a temperature compass (COLD to BURNING) leads you through the target's territory to its point. After losing 25% of its bar it flees to another map, keeping the damage, and takes 10% less damage at each new meeting. 13 hunts in order; each win gives a crystal and a hero skin."></p>

The Sepikmon's board lists **twelve Super Rare** Digimon (and a tutorial Ogremon to learn on), from level 29 to 61,
unlocked one after another. Each hides on a random map of its territory, and a **temperature compass** tells you when
you are getting warmer. Hurt it and it runs, keeping the damage, and at each new meeting it takes 10% less of yours.
Each one you take down pays a crystal and unlocks a **hero skin**.

**Your level is what counts.** At a hunt's recommended level its target flees after about 5 to 10 weakness hits; below
that level your damage drops to 85% for each missing level, and above it nothing is added (one action never takes more
than 8% of the bar). Every target has a **pattern you can learn** in the first meeting (a charge every few turns, a
heal, a sleep) and use in the next ones. While a hunt is open its territory is busier: the region's Rare Target can
come out from two wins in a row, and escaping it works 4 times in 10.

<p align="center"><img src="docs/images/definitive/shots/super-hunt-dossier.gif" width="640" alt="The Sepikmon's board lists each hunt's level and target; a locked one opens a Target Dossier with where it roams, its crystal's price and the skin it unlocks."><br><sub>The hunt board and a Target Dossier: where the target roams, what its crystal sells for, the skin it unlocks.</sub></p>

## Your hero, your way

**Girls Power**: on New Game, choose **Kail** or **Junior** as the hero. The roles swap across the field sprites,
cutscenes, field actions and menus, with every frame Kail lacked drawn pixel by pixel, and the story's text follows the
swap. Thirteen **hero skins** from the Super Rare hunts recolour your hero's hair and clothes.

## Comfort and quality of life

- **GUIDE**: your current main quest step, the open side missions and all sixteen Asuka auctions, with a jump straight
  to an open one. A banner slides in when an objective changes.
- **Overlevel Rush**: when your strongest Digimon is 3 or more levels above every enemy of a random battle (9 with the
  Demon Bell), the game offers to skip it while you keep walking, and the rewards slide in at the top of the screen.
- **The gyms' guide**: a gym's trainer asks first: train, read the guide, or leave. Nine short topics for a player new
  to the game (weaknesses and ONE MORE, physical and magic, affinity, Speed, Tempered by Fire...), each ticked once
  read and worth 100 BIT the first time.
- **Battle text that does not stop the fight**, a map objective marker, fast-forward (also a button on the Android
  touch pad), button glyphs that match your pad (Xbox, Nintendo, PS1) and full remapping.
- **60 Hz by default**: the European disc runs at 50 Hz; the game's own speed-compensated 60 Hz mode is on from the
  start (`GAME > REFRESH RATE` brings 50 Hz back).

<table>
<tr>
<td width="50%" align="center"><img src="docs/images/definitive/shots/overlevel-rush.gif" alt="Too easy a fight: Rush it, and the rewards slide in while you keep walking."><br><sub><b>Overlevel Rush</b>: skip the easy fight, keep the rewards</sub></td>
<td width="50%" align="center"><img src="docs/images/definitive/shots/guide-quest.png" alt="The in-game Guide shows your current main quest step."><br><sub><b>GUIDE</b>: where to go next, in a sentence</sub></td>
</tr>
</table>

## Play anywhere

| Where | What you get |
|---|---|
| **RK3326 handhelds** through PortMaster (the XF35H, the R36S and similar devices) | tuned end to end on a real XF35H: direct framebuffer present, a GLES renderer, full-speed movies, the LED bar. Every custom firmware of the test matrix was run under emulation; real-device reports are welcome |
| **Linux and Windows PC** | SDL3 GPU renderer (Vulkan, D3D12), **widescreen** in battles and the field that follows your screen (16:10 or 16:9), internal resolution from 1X (PS1) to 8X (3X by default) with smooth 3D vertices, HighDPI fullscreen with `FILL` scaling, `SHARP` / `SCANLINES` / `CRT` / `SMOOTH` filters, fast-forward up to 8×, and a launcher that updates itself |
| **Android** (arm64) | an APK with **16:9 widescreen**, big touch controls you can move and resize on screen (or hide), any USB or Bluetooth gamepad, and a disc picker that copies your image into the app |

<p align="center"><img src="docs/images/definitive/cross-play.svg" width="800" alt="Cross-Play cloud sync: the launcher syncs card1.mcd between handhelds and PC through a free Cloudflare Worker. Pair a device with a 6-digit code the host approves, choose a side when both changed, and keep 1 to 100 rotating local snapshots."></p>

**Cross-play saves.** Free **Cloud Sync** keeps your memory card in step between a handheld, an Android phone and a PC: pair a device
with a 6-digit code, resolve conflicts, revoke a lost device, and keep up to 100 local snapshots with one-button
restore. A console-first launcher handles the disc, video, controls, the battle HUD and the saves, and plays a little
runner game with Kumamon, Guilmon and Agumon while your disc is checked.

If you try it on another device, a report in the
[issue tracker](https://github.com/al4xdev/digimon-world-3-definitive-edition/issues) helps a lot.

## What's left

The game is playable from start to end, and every system described above is implemented. It is also young: some of
it has only been played through a few times, so expect rough edges and frequent hotfixes. What remains:

- **Translation review.** The rewritten narrative was written, revised and personally curated in Brazilian Portuguese
  (with classic 80s/90s anime dub slang and tone), and translated from it into English, French, German, Italian and
  Spanish. The last four have not been read in game by native speakers yet: expect clumsy lines and a few labels too
  wide for their box.
- **Overall game balance.** So far it was balanced by calculation only. I am playing through it in parallel and
  shipping hotfixes as I go, the Chosen Evolution and the endgame's secret battles included.
- **Known crashes.** Some players hit crashes we cannot reproduce yet, mostly on Windows (code `0xC0000005`). If it
  happens to you, set DEBUG > LOGS to HEAVY (or SOFT, to send less), play until it happens again, then DEBUG > SEND
  LOGS: the game's log and its crash report are what makes a fix possible. Sending it is enough; an issue with the
  report code lets us answer you.

Nothing else is planned: from here on the work is hotfixes. Bugs go to the
[issue tracker](https://github.com/al4xdev/digimon-world-3-definitive-edition/issues).

### Release cadence

- **Now (0.9.x): the final stretch of fixes.** 0.9.5 closes what was planned. The next updates (0.9.6, 0.9.7, ...)
  are hotfixes: balance, bugs and translations, released as soon as each is ready instead of on a calendar, and with
  no structural changes (no new systems, nothing that breaks a save). A larger fix goes through a release candidate
  first.
- **1.0**: when the hotfixes run dry and the balance holds up in play.
- **After 1.0**: hotfixes when needed, no new features planned.

**Issue triage:** new issues are normally reviewed within 1 to 4 days and labelled `next-release` when scheduled for the upcoming update window, or `help wanted` when I cannot resolve them on my own. Since this is a solo-maintained project, it is hard to reply across every channel — please track progress mainly through the issues and their labels.

## Under the hood

This is built on the [Digimon World 2003 decompilation](https://github.com/gascarcella/dw2003recomp) and its PC port,
which are the upstream project's work: every game file rebuilds byte-identical from matching C. This fork adds the
handheld path and the Definitive Edition.

- **How the Definitive Edition works**, every rule, number and file:
  [`docs/definitive-edition/`](docs/definitive-edition/README.md).
- **The decompilation and the port**, formats, performance, the GPU work: [`docs/`](docs/README.md).

| For | Command | Details |
|---|---|---|
| The ARM handheld binary and package | `.ci-cd/portmaster/build_arm.sh` | [`docs/HANDHELD.md`](docs/HANDHELD.md#building) |
| The PortMaster zip | `.ci-cd/portmaster/make_release.sh` | [`.ci-cd/portmaster/PUBLISHING.md`](.ci-cd/portmaster/PUBLISHING.md) |
| The PC port and the tests | see the guide | [`docs/BUILDING.md`](docs/BUILDING.md) |

## Contributing and support

Read [`docs/CONTRIBUTING.md`](docs/CONTRIBUTING.md) first. Join the
[Discord community](https://discord.gg/6wjUsySXDn) for questions, art/asset contributions (no GitHub account needed),
or ask in the [issue tracker](https://github.com/al4xdev/digimon-world-3-definitive-edition/issues).

**To report a bug:** in the launcher open DEBUG, set LOGS to HEAVY, reproduce it, then DEBUG > SEND LOGS. It uploads the logs and your save (RPG data) and shows a report code; open a [bug report](https://github.com/al4xdev/digimon-world-3-definitive-edition/issues/new?template=bug_report.yml) and type that code (or photograph it). The form requires it. Details: [`docs/CONTRIBUTING.md`](docs/CONTRIBUTING.md#reporting-issues).

## Credits and license

The decompilation and the PC port are the work of the [upstream project](https://github.com/gascarcella/dw2003recomp).
This fork adds the Definitive Edition and the handheld path: the direct framebuffer present, the Cortex-A35 code
generation, the vector span work, the VRAM row layout, the frame meter and the handheld extras, the GLES renderer, the
audio work and the package. The project's own work is under the [MIT licence](LICENSE); the game remains the property
of its publisher.

Thanks to juandav and [ReGame-Labs/dw3_decomp](https://github.com/ReGame-Labs/dw3_decomp), the other Digimon World 3 decompilation, whose names and function
shapes helped close the last functions; every borrowed idea is listed in [`docs/THIRD_PARTY.md`](docs/THIRD_PARTY.md).

The Velvet Room is a homage to Atlus's *Persona* series, and the hunts (Rare Targets, materials, the forge) to
Capcom's *Monster Hunter*. *Digimon* belongs to Bandai / Bandai Namco, *Persona* to Atlus and *Monster Hunter* to
Capcom; this fan project is not affiliated with or endorsed by any of them.

Ivy's hand-drawn field animations (running, the kick, the ladders, the jumps, fishing and talking, as Kail the
hero) are by **Fiore**, made for this project and shipped with it: [`port/sprites/`](port/sprites/), editable with
[dw3-sprite-kit](https://github.com/al4xdev/dw3-sprite-kit).

The music that is not the game's own comes from two community MIDI arrangements, converted by the port into the PS1's
own sequence format and played on the disc's instruments:

- **The Velvet Room**: *Aria of the Soul* (Shoji Meguro, *Persona*), octet arrangement by **Aragi Shota**
  ([MuseScore](https://musescore.com/user/13123/scores/5098505),
  [XIVMIDI](https://xivmidi.com/files/39e11427-6d8b-43e9-9790-d141f33cb030)).
- **The Digimon Adventure score**: *Butter-Fly* (Kōji Wada, *Digimon Adventure* OP1), octet arrangement by
  **Thymm Rayne** ([MuseScore](https://musescore.com/animeandflute/digimon-butterfly-full),
  [XIVMIDI](https://xivmidi.com/files/05f38f35-7b9d-40ef-9959-dbfe87bde75e)).

The MIDI files are in [`port/music/`](port/music/), as their arrangers shared them; the instruments are the game's,
read from your disc. All credit for the arrangements goes to their authors.
