/* The Rare Target of each region (one enemy slot of an
 * existing battle, the level it fights at, its rare item's numeral: 0 when its species is no other region's),
 * the Super Rares in the hunts' order, then each bestiary species' common material.
 * Hand-maintained. */
#include "definitive.h"

const DefHuntTarget def_hunt_targets[] = {
    { 0x01, 175, 0, 48, 0 }, /* Snimon: Snimon Core */
    { 0x02, 13, 0, 46, 0 }, /* BK MegaGargomon: BK MegaGargomon Core */
    { 0x03, 133, 0, 46, 0 }, /* KingEtemon: KingEtemon Core */
    { 0x04, 126, 0, 46, 0 }, /* Antylamon: Antylamon Core */
    { 0x07, 76, 0, 29, 0 }, /* Guardromon: Guardromon Core */
    { 0x08, 23, 0, 48, 0 }, /* BK WarGrowlmon: BK WarGrowlmon Core */
    { 0x09, 238, 1, 46, 0 }, /* Deltamon: Deltamon Core */
    { 0x0D, 3, 2, 13, 0 }, /* Apemon: Apemon Core */
    { 0x0F, 210, 1, 11, 0 }, /* Tuskmon: Tuskmon Core */
    { 0x10, 233, 1, 27, 0 }, /* Tyrannomon: Tyrannomon Core */
    { 0x11, 214, 1, 15, 0 }, /* Gizamon: Gizamon Core */
    { 0x12, 62, 0, 23, 0 }, /* Gesomon: Gesomon Core */
    { 0x13, 56, 0, 32, 0 }, /* Phantomon: Phantomon Core */
    { 0x14, 215, 1, 14, 0 }, /* Dokugumon: Dokugumon Core */
    { 0x15, 263, 1, 16, 0 }, /* Kuwagamon: Kuwagamon Core */
    { 0x16, 59, 0, 17, 0 }, /* Shellmon: Shellmon Core */
    { 0x17, 156, 0, 21, 0 }, /* Kokatorimon: Kokatorimon Core */
    { 0x18, 152, 0, 11, 0 }, /* Woodmon: Woodmon Core */
    { 0x19, 6, 0, 26, 0 }, /* Flymon: Flymon Core */
    { 0x1A, 67, 0, 25, 0 }, /* Mammothmon: Mammothmon Core */
    { 0x1B, 265, 0, 25, 0 }, /* WarGrowlmon: WarGrowlmon Core */
    { 0x1C, 322, 0, 27, 0 }, /* Vemmon: Vemmon Core */
    { 0x1D, 208, 0, 6, 0 }, /* Betamon: Betamon Core */
    { 0x20, 54, 0, 12, 0 }, /* Coelamon: Coelamon Core */
    { 0x22, 266, 0, 26, 0 }, /* MagnaAngemon: MagnaAngemon Core */
    { 0x23, 10, 2, 38, 0 }, /* Persiamon: Persiamon Core */
    { 0x25, 271, 0, 15, 0 }, /* Paildramon: Paildramon Core */
    { 0x26, 270, 0, 27, 0 }, /* Armormon: Armormon Core */
    { 0x27, 9, 0, 27, 0 }, /* Datamon: Datamon Core */
    { 0x28, 68, 0, 18, 0 }, /* Etemon: Etemon Core */
    { 0x29, 6, 1, 25, 0 }, /* Tortomon: Tortomon Core */
    { 0x2A, 214, 0, 18, 0 }, /* Crabmon: Crabmon Core */
    { 0x2B, 4, 2, 13, 0 }, /* ShogunGekomon: ShogunGekomon Core */
    { 0x2C, 61, 0, 21, 0 }, /* Dolphmon: Dolphmon Core */
    { 0x2D, 3, 0, 13, 0 }, /* Minotarumon: Minotarumon Core */
    { 0x81, 245, 0, 52, 0 }, /* Tapirmon: Tapirmon Core */
    { 0x82, 32, 2, 53, 0 }, /* Raidenmon: Raidenmon Core */
    { 0x83, 33, 1, 52, 0 }, /* Suijinmon: Suijinmon Core */
    { 0x84, 33, 2, 52, 0 }, /* Raijinmon: Raijinmon Core */
    { 0x87, 243, 0, 51, 0 }, /* Thundermon: Thundermon Core */
    { 0x88, 301, 0, 53, 0 }, /* MetalGreymon: MetalGreymon Core */
    { 0x89, 245, 1, 53, 0 }, /* Arukenimon: Arukenimon Core */
    { 0x8D, 92, 0, 28, 0 }, /* Kurisarimon: Kurisarimon Core */
    { 0x8F, 14, 1, 41, 0 }, /* Triceramon: Triceramon Core */
    { 0x90, 144, 0, 50, 0 }, /* Armageddemon: Armageddemon Core */
    { 0x91, 154, 0, 27, 0 }, /* Airdramon: Airdramon Core */
    { 0x92, 222, 2, 42, 0 }, /* Gekomon: Gekomon Core */
    { 0x93, 15, 0, 39, 0 }, /* BK Imperialdramon: BK Imperialdramon Core */
    { 0x94, 202, 0, 35, 0 }, /* Yanmamon: Yanmamon Core */
    { 0x95, 99, 0, 26, 0 }, /* Okuwamon: Okuwamon Core */
    { 0x96, 180, 0, 40, 0 }, /* Ebidramon: Ebidramon Core */
    { 0x97, 117, 0, 43, 0 }, /* Vikemon: Vikemon Core */
    { 0x98, 84, 0, 49, 0 }, /* Roachmon: Roachmon Core */
    { 0x99, 197, 0, 50, 0 }, /* Puppetmon: Puppetmon Core */
    { 0x9A, 118, 0, 49, 0 }, /* Lynxmon: Lynxmon Core */
    { 0x9B, 26, 0, 49, 0 }, /* Boltmon: Boltmon Core */
    { 0x9C, 21, 2, 50, 0 }, /* Vilemon: Vilemon Core */
    { 0x9D, 149, 0, 21, 0 }, /* Goburimon: Goburimon Core */
    { 0xA0, 64, 0, 22, 0 }, /* Divermon: Divermon Core */
    { 0xA2, 195, 1, 50, 0 }, /* Maildramon: Maildramon Core */
    { 0xA3, 170, 0, 44, 0 }, /* Raremon: Raremon Core */
    { 0xA5, 213, 0, 40, 0 }, /* Seadramon: Seadramon Core */
    { 0xA6, 31, 0, 50, 0 }, /* BK WarGreymon: BK WarGreymon Core */
    { 0xA7, 33, 0, 51, 0 }, /* Fujinmon: Fujinmon Core */
    { 0xA8, 94, 0, 42, 0 }, /* Blossomon: Blossomon Core */
    { 0xA9, 16, 1, 42, 0 }, /* Scorpiomon: Scorpiomon Core */
    { 0xAA, 123, 0, 40, 0 }, /* MetalSeadramon: MetalSeadramon Core */
    { 0xAB, 179, 0, 40, 0 }, /* MegaSeadramon: MegaSeadramon Core */
    { 0xAC, 87, 0, 41, 0 }, /* Megadramon: Megadramon Core */
    { 0xAD, 16, 0, 41, 0 }, /* Cherrymon: Cherrymon Core */
    { 0xFF, 315, 0, 44, 0 }, /* Bulbmon: Bulbmon Core */
};
const int def_hunt_target_count = 71;

const DefSuperRare def_super_rares[DEF_SUPER_COUNT] = {
    { 204, 1, 3, 480, 2, 0, 29, 34, 2000, 8, 0, 0 }, /* Ogremon */
    { 305, 1, 29, 15900, 1, 0, -1, 124, 10000, 46, 299, 60 }, /* MasterTyrannomon */
    { 305, 0, 37, 21300, 3, 0, -1, 358, 12500, 71, 299, 63 }, /* Pharaohmon */
    { 306, 0, 40, 17800, 2, 0, -1, 425, 15000, 26, 400, 60 }, /* Cherrymon */
    { 30, 0, 46, 9900, 4, 0, -1, 178, 20000, 21, 301, 38 }, /* Knightmon */
    { 178, 0, 46, 23000, 4, 0, -1, 426, 25000, 29, 300, 54 }, /* Whamon */
    { 308, 1, 47, 30000, 2, 1, -1, 70, 30000, 21, 468, 104 }, /* WaruMonzaemon */
    { 318, 0, 47, 17800, 2, 1, -1, 447, 35000, 32, 300, 52 }, /* BK Seraphimon */
    { 305, 2, 52, 30000, 4, 1, -1, 237, 40000, 19, 418, 51 }, /* Kimeramon */
    { 307, 0, 56, 25900, 0, 0, -1, 193, 45000, 24, 299, 56 }, /* Gryphonmon */
    { 312, 0, 57, 30000, 1, 1, -1, 456, 50000, 24, 367, 109 }, /* GrapLeomon */
    { 307, 2, 59, 30000, 3, 1, -1, 356, 55000, 37, 274, 40 }, /* HiAndromon */
    { 310, 0, 61, 30000, 0, 1, -1, 454, 60000, 31, 221, 175 }, /* Kyukimon */
};

/* The hunts' own AI (definitive.h DefSuperAi): a readable sign per target instead of the disc's coin flips, one lesson a
 * hunt. Empty: the disc's. Knightmon: the disc's first rule is "battle 30: basic attack", and the hunt is battle 30, so it
 * never charged. Cherrymon and BK Seraphimon heal (drain, Giga Heal, each under DEF_SUPER_HEAL_CAP_PCT): vampires that flee and come back. */
#define R(t, c, v) { DEF_AI_##t, DEF_AI_##c, v }
const DefSuperAi def_super_ai_rows[DEF_SUPER_COUNT] = {
    /* MasterTyrannomon: Master Fire on its 3rd, 6th... turn (the first hunt teaches counting) */
    [1] = { { R(TECH2, EVERY, 3), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* Pharaohmon: Necro Mist on a partner that comes in whole, and every 4th turn; the wounded take the basic attack */
    [2] = { { R(TECH2, FOE_HP_OVER, 112), R(TECH2, EVERY, 4), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* Knightmon: charge on its 3rd, 6th... turn, release on the next */
    [4] = { { R(TECH2, CHARGED, 0), R(TECH3, EVERY, 3), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* Whamon: Grand Wave and the basic attack in turn: swap the magic wall in for the wave */
    [5] = { { R(TECH2, EVERY, 2), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* WaruMonzaemon (3 actions a turn): HeartBreakAttack once a salvo, at the same place */
    [6] = { { R(TECH2, EVERY, 3), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* BK Seraphimon: Giga Heal on its 5th, 10th... turn, Seven Heavens every 2nd: B, SH, B, SH, heal */
    [7] = { { R(TECH2, EVERY, 5), R(TECH3, EVERY, 2), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* Kimeramon (3 actions a turn): Dark Elemental every second salvo; its basic attack puts to sleep. No "asleep: bomb"
     * rule: in one salvo it would put a partner to sleep and bomb it twice before the party could answer */
    [8] = { { R(TECH2, EVERY, 6), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* Gryphonmon: Sylph Storm every 2nd turn, every turn once under a quarter of its bar (its last meeting) */
    [9] = { { R(TECH2, EVERY, 2), R(TECH2, OWN_HP_UNDER, 32), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* GrapLeomon (3 actions a turn): Cyclone Turbine once a salvo */
    [10] = { { R(TECH2, EVERY, 3), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* HiAndromon: Atomic Ray (instant knockout) every 5th turn while its MP lasts. Its wisdom puts the knockout near 99%
     * on a typical partner: every 3rd turn (the disc's) was 4 revives a battle, 16 a hunt */
    [11] = { { R(BASIC, MP_UNDER, 70), R(TECH2, EVERY, 5), R(BASIC, ALWAYS, 0), R(BASIC, ALWAYS, 0) } },
    /* Kyukimon, the last: Blade Twister finishes a partner under 40/128 of its HP, comes every 3rd turn, and every turn
     * once under a quarter of its bar */
    [12] = { { R(TECH2, FOE_HP_UNDER, 40), R(TECH2, EVERY, 3), R(TECH2, OWN_HP_UNDER, 32), R(BASIC, ALWAYS, 0) } },
};
#undef R

/* The sector of each world map area (0..0x2D; the second server's are the same), -1: none. */
const signed char def_hunt_sector_of[DEF_HUNT_AREAS] = {
    /* 0x00 */  0,  0,  0,  0,  0,  0, -1,  3,  0,  0,  0,  2,  4,  2,  1,  1,
    /* 0x10 */  3,  2,  4,  2,  2,  2,  1,  1,  1,  3,  3,  3,  3,  2,  1,  4,
    /* 0x20 */  2,  3,  3,  4,  4,  4,  3,  3,  4,  4,  4,  4,  4,  4,
};

const unsigned char def_hunt_commons[DEF_BESTIARY_SPECIES] = {
    /*   0 */ 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x01, 0x02, 0x01,
    /*  16 */ 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x06, 0x02, 0x02, 0x02, 0x05, 0x03, 0x05, 0x09, 0x04, 0x03,
    /*  32 */ 0x02, 0x04, 0x03, 0x03, 0x03, 0x0B, 0x0C, 0x03, 0x03, 0x04, 0x05, 0x04, 0x04, 0x04, 0x04, 0x05,
    /*  48 */ 0x05, 0x0D, 0x0D, 0x05, 0x05, 0x0D, 0x05, 0x06, 0x05, 0x06, 0x07, 0x0A, 0x06, 0x08, 0x07, 0x07,
    /*  64 */ 0x0C, 0x06, 0x07, 0x07, 0x0C, 0x08, 0x0B, 0x07, 0x07, 0x07, 0x08, 0x08, 0x09, 0x09, 0x09, 0x09,
    /*  80 */ 0x09, 0x0A, 0x0D, 0x0A, 0x0E, 0x0A, 0x0A, 0x0B, 0x0B, 0x0B, 0x0A, 0x0A, 0x0B, 0x0B, 0x0F, 0x0E,
    /*  96 */ 0x0C, 0x0C, 0x0B, 0x0C, 0x0C, 0x0F, 0x0D, 0x0E, 0x0F, 0x0D, 0x0F, 0x0F, 0x0F, 0x0F, 0xFF, 0x02,
    /* 112 */ 0x06, 0x02, 0x03, 0x04, 0x06, 0x06, 0x03, 0x09, 0x03, 0x08, 0x04, 0x08, 0x08, 0x07, 0x0E, 0x09,
    /* 128 */ 0x0D, 0x0E, 0x0D, 0x06, 0x08, 0x0A, 0x0A, 0x0C, 0x09, 0x0B, 0x0D, 0x06, 0x09, 0xFF, 0x08, 0xFF,
    /* 144 */ 0x0E, 0x0C, 0xFF, 0x0E, 0x0C, 0x0E, 0x0E, 0x0F, 0xFF, 0x0F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    /* 160 */ 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    /* 176 */ 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    /* 192 */ 0xFF,
};
