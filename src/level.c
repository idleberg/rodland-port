#include "core.h"

/* A level's setup, up to InGame: its record, map pack, map and tile blits,
   and the enemies it spawns. The record is $74 bytes, one per level from
   $267A: +$10/$11 its banks, +$12 six enemy entries, +$2A and +$44 13-word
   bitmaps, +$5E 11 more. Branches master1's level 0 doesn't take stop as
   untranslated. */

#define LevelRecord (Vars + 0x1566)
#define MapPack (Vars + 0x1570)
#define MapTiles (Vars + 0x1578) /* 128 bytes a tile, 4 planes of 16 x 16 */
#define LevelMap (Vars + 0x15DA) /* 16 x 14 tile numbers */

/* $4DE6: "Loading" in the level picture's palette, while $3526(a6) is set. */
void LoadingScreen(void)
{
    if (!rd8(Vars + 0x3526))
        return;
    TextToLists();
    PaletteSet(0x4E22);
    ScreenClear();
    wr16(Vars + 0x3508, 0);
    PaletteRefresh();
    wr16(Vars + 0x18AA, 0);
    wr32(Vars + 0x18B8, 0xCEC2);
    PrintString(0x4E42);
    ObjectSpawn(TaskLoading);
}

/* $5D20 */
uint32_t LevelRecordSet(void)
{
    uint32_t rec = 0x267A + (uint32_t)(int16_t)(uint16_t)(rd16(Vars + 0x352C) * 0x74);
    wr32(LevelRecord, rec);
    return rec;
}

/* $5F82: the map pack of level's group of ten (two for the first), and the
   group's first level. */
uint16_t LevelMapPack(uint16_t level, uint16_t *first)
{
    static const uint16_t from[] = {2, 0xA, 0x14, 0x1E};
    uint16_t pack = 0x1C;
    *first = 0;
    for (int i = 0; i < 4 && level >= from[i]; i++)
        pack++, *first = from[i];
    return pack;
}

/* $5FB2 */
void MapPackRequest(uint16_t pack) { wr16(Vars + 0x156E, pack); }

/* $5FBE: frees the loaded map pack if another one is asked for. */
void MapPackFreeStale(void)
{
    uint16_t loaded = rd16(Vars + 0x156C);
    if (loaded && loaded != rd16(Vars + 0x156E))
        Untranslated("MapPackFree", 0x5FE0);
}

/* $5EF4: +0 the number of maps, the palette at +$C, then the maps ($E0
   bytes each) from +$2C, then the tiles. */
static void MapPackLoad(void)
{
    uint16_t pack = rd16(Vars + 0x156E), sector, count;
    wr16(Vars + 0x156C, pack);
    uint32_t size = PackLookup(pack, &sector, &count);
    uint32_t at = AllocMemWait(size + 0x110);
    wr32(MapPack, at);
    DiskReadRetry(sector, count, 0, at);
    Unpack(at);
    wr32(Vars + 0x157C, at + 0xC);
    wr32(Vars + 0x1574, at + 0x2C);
    wr32(MapTiles, at + 0x2C + rd16(at) * 0xE0u);
}

/* $5FCE: loads the map pack asked for, if it isn't the one loaded. */
void MapPackLoadPending(void)
{
    uint16_t pack = rd16(Vars + 0x156E);
    if (pack && pack != rd16(Vars + 0x156C))
        MapPackLoad();
}

/* $BECE: one 16 x 16 tile, 4 planes, from the tiles to a bitplane struct.
   The C and B modulos are its step registers; the port passes 0 for the
   unused C and B pointers. */
static void TileCopy(uint32_t tile, uint32_t to)
{
    IntsOff();
    for (int plane = 0; plane < 4; plane++, tile += 0x20, to += 0x1DC0)
        BlitStart(0x09F00000u, 0xFFFFFFFFu, 0, 0, tile, to, 0x20, 0x1DC0, 0, 0x20, 0x401);
    IntsOn();
}

/* $BE9E: the 16 x 14 map into a copper list struct's bitplanes. */
static void MapDrawList(uint32_t list)
{
    uint32_t to = rd32(list), map = rd32(LevelMap);
    for (int row = 0; row < 14; row++, to += 0x200)
        for (int col = 0; col < 16; col++, to += 2)
            TileCopy(rd32(MapTiles) + (uint32_t)(int16_t)(uint16_t)(rd8(map++) << 7), to);
}

/* $BE8E: into both blit sources, once if they're the same. */
void MapDraw(void)
{
    MapDrawList(rd32(Vars + 0x10B8));
    if (rd32(Vars + 0x10BC) != rd32(Vars + 0x10B8))
        MapDrawList(rd32(Vars + 0x10BC));
}

/* $C006: tile gfx through mask over the map tile bg, into the screen. */
static void TileBlit(uint32_t to, uint32_t bg, uint32_t gfx, uint32_t mask)
{
    for (int plane = 0; plane < 4; plane++, bg += 0x20, gfx += 0x20, to += 0x1DC0)
        BlitStart(0x0FCA0000u, 0xFFFFFFFFu, bg, gfx, mask, to, 0, 0, 0, 0x20, 0x401);
}

/* $BF5E: tile (from the gfx at $1E808, masks at $3502(a6)) over map cell
   (col, row) of the screen at $89C(a6). */
static void TileDraw(uint16_t col, uint16_t row, uint16_t tile)
{
    uint16_t cell = (uint16_t)((row << 4) + col);
    uint32_t bg = rd32(MapTiles) +
                  (uint32_t)(int16_t)(uint16_t)(rd8(rd32(LevelMap) + (uint32_t)(int16_t)cell) << 7);
    uint16_t off = (uint16_t)((col + (uint16_t)((uint16_t)((row << 4) + row) << 4)) * 2);
    IntsOff();
    uint32_t to = rd32(Vars + 0x89C) + (uint32_t)(int16_t)off;
    tile = (uint16_t)(tile << 5);
    if (tile & 0x8000)
        Untranslated("TileDraw blank", 0xBFB8);
    uint32_t mask = rd32(Vars + 0x3502) + (uint32_t)(int16_t)tile;
    uint32_t gfx = 0x1E808 + (uint32_t)(int16_t)(uint16_t)(tile << 2);
    TileBlit(to, bg, gfx, mask);
    IntsOn();
}

/* $60E0: tiles $12..$14 down the column, rows counted from the bottom. */
static void TileColumn(uint16_t col, uint16_t row)
{
    row = (uint16_t)(10 - row);
    for (uint16_t i = 0; i < 3; i++)
        TileDraw(col, (uint16_t)(row + i), (uint16_t)(0x12 + i));
}

/* $6002: the record's 13 words at +$2A to $3E(a6), ended by $FFFF. */
static void LevelCopyA(uint32_t rec)
{
    for (uint32_t i = 0; i < 13 * 2; i += 2)
        wr16(Vars + 0x3E + i, rd16(rec + 0x2A + i));
    wr16(Vars + 0x3E + 26, 0xFFFF);
}

/* $601E: the bitmap at +$44 to $20(a6), and its set cells as (col, row)
   pairs at $1590(a6), shuffled. */
static void LevelCopyB(uint32_t rec)
{
    wr16(Vars + 0x15D2, 0x10);
    wr16(Vars + 0x15D0, (uint16_t)(rd16(Vars + 0x352C) % 6 * 3));
    for (uint32_t i = 0; i < 13 * 2; i += 2)
        wr16(Vars + 0x20 + i, rd16(rec + 0x44 + i));
    wr16(Vars + 0x20 + 26, 0);
    uint32_t to = Vars + 0x1590, bits = rec + 0x44;
    for (int16_t row = 12; row >= 0; row--, bits += 2) {
        uint16_t w = rd16(bits);
        for (int16_t col = 15; col >= 0; col--, w = (uint16_t)(w << 1))
            if (w & 0x8000) {
                wr16(to, (uint16_t)col);
                wr16(to + 2, (uint16_t)(12 - row));
                to += 4;
            }
    }
    for (uint32_t a = Vars + 0x1590, i = 0; i < 16; i++, a += 4) {
        uint32_t b = Vars + 0x1590 + (RandomNext() & 0x3C), t = rd32(a);
        wr32(a, rd32(b));
        wr32(b, t);
    }
}

/* $6090: the bitmap at +$5E drawn as tile columns, and each row ORed with
   its two neighbours above into 2(a6). */
static void LevelCopyC(uint32_t rec)
{
    uint32_t bits = rec + 0x5E;
    for (int16_t row = 10; row >= 0; row--, bits += 2) {
        uint16_t w = rd16(bits);
        for (int16_t col = 15; col >= 0; col--, w = (uint16_t)(w << 1))
            if (w & 0x8000)
                TileColumn((uint16_t)col, (uint16_t)row);
    }
    uint16_t a = 0, b = 0;
    uint32_t to = Vars + 2;
    for (int i = 0; i < 11; i++, to += 2) {
        uint16_t w = rd16(rec + 0x5E + 2u * (uint32_t)i);
        wr16(to, (uint16_t)(w | a | b));
        b = a;
        a = w;
    }
    wr16(to, (uint16_t)(b | a));
    wr16(to + 2, a);
    wr16(to + 4, 0);
}

/* $5D6C: the record's longs at +8 and +$C, each a pair of cells or
   negative for none. */
static void LevelPairs(uint32_t rec)
{
    static const uint16_t from[] = {8, 0xC}, to[] = {0x1580, 0x1588};
    for (int i = 0; i < 2; i++) {
        if (!(rd32(rec + from[i]) & 0x80000000u))
            Untranslated("LevelPairs", 0x5D84);
        wr32(Vars + to[i], 0);
        wr32(Vars + to[i] + 4, 0);
    }
}

/* $5D34: optional objects at +2/+3; master1's level 0 has none. */
static void LevelOptional(uint32_t rec)
{
    if (!(rd8(rec + 2) & 0x80) || !(rd8(rec + 3) & 0x80))
        Untranslated("LevelOptional", 0x5D4C);
}

/* $5DE0: optional objects at +4/+6; none in level 0 either. */
static void LevelOptional2(uint32_t rec)
{
    if (!(rd16(rec + 4) & 0x8000) || !(rd16(rec + 6) & 0x8000))
        Untranslated("LevelOptional2", 0x5DF0);
}

/* $5E3C: one enemy entry: x, y, type, path. */
static void EnemySpawn(uint32_t e)
{
    if (rd8(e) & 0x80)
        return;
    IntsOff();
    uint8_t type = rd8(e + 2);
    uint32_t o = ObjectSpawn(TaskEnemy);
    wr8(o + 0x146, type);
    uint16_t path = (uint16_t)(rd8(e + 3) * 2);
    wr32(o + 0x158, 0x266C + (uint32_t)(int16_t)rd16(0x266C + path));
    uint16_t x = (uint16_t)((int16_t)(int8_t)rd8(e) << 4);
    wr16(o + 0x122, x);
    wr16(o + 0x164, x);
    if (x <= 0x80)
        wr8(o + 0x145, rd8(o + 0x145) | 1);
    uint16_t y = (uint16_t)((int16_t)(int8_t)rd8(e + 1) << 4);
    wr16(o + 0x126, y);
    wr16(o + 0x166, y);
    wr16(Vars + 0x15D4, (uint16_t)(rd16(Vars + 0x15D4) + 1));
    IntsOn();
}

/* $5E1A */
static void EnemiesSpawn(uint32_t rec)
{
    wr16(Vars + 0x15D4, 0);
    wr16(Vars + 0x15D6, 0);
    for (uint32_t e = rec + 0x12, n = 0; n < 6; n++, e += 4)
        EnemySpawn(e);
}

/* $48AE..$48C6 */
void LevelSetup(void)
{
    uint32_t rec = rd32(LevelRecord);
    LevelCopyA(rec);
    LevelCopyB(rec);
    LevelCopyC(rec);
    LevelPairs(rec);
    LevelOptional(rec);
    LevelOptional2(rec);
    EnemiesSpawn(rec);
}
