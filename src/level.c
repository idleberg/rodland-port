#include "core.h"

/* A level's setup, up to InGame: its record, map pack, map and tile blits,
   and the enemies it spawns. The record is $74 bytes, one per level from
   $267A: +$10/$11 its banks, +$12 six enemy entries, then three cell
   bitmaps, one word a row, bit 15 the leftmost column: +$2A (13 rows), +$44
   (13) and +$5E (11). What the three are is read from how they're used:
   probably floors, flower spots and ladder tops. Branches master1's level 0
   doesn't take stop as untranslated. */

#define TileMasks (Vars + 0x3502)
#define TILE_GFX 0x1E808u

/* $5EBC: a mask word for each word of the 25 tiles at TILE_GFX, 16 rows
   of 4 planes $20 bytes apart: clear where all 4 planes are set. */
void TileMasksBuild(void)
{
    uint32_t to = AllocMemWait(0x320), from = TILE_GFX;
    wr32(TileMasks, to);
    for (int tile = 0; tile < 25; tile++, from += 0x60)
        for (int row = 0; row < 16; row++, from += 2, to += 2)
            wr16(to, (uint16_t)~(rd16(from + 0x60) & rd16(from + 0x40) & rd16(from + 0x20) & rd16(from)));
}

/* $4DE6: "Loading" in the level picture's palette, if the screen's been
   cleared. */
void LoadingScreen(void)
{
    if (!rd8(ScreenCleared))
        return;
    TextToLists();
    PaletteSet(0x4E22);
    ScreenClear();
    ColoursWait(0xCEC2, 0); /* its blits drained */
    wr16(FadeDark, 0);
    PaletteRefresh();
    wr16(PrintDelay, 0);
    wr32(PrintColours, 0xCEC2);
    PrintString(0x4E42);
    SyncPoint(0x4E18);
    ObjectSpawn(TaskLoading);
}

/* $5D20 */
uint32_t LevelRecordSet(void)
{
    uint32_t rec = 0x267A + sext16((uint16_t)(rd16(LevelIndex) * 0x74));
    wr32(LevelRecord, rec);
    return rec;
}

/* $5D06: the boss record for the level's tens, from $389A. */
uint32_t BossRecordSet(void)
{
    uint32_t rec = 0x389Au + (uint16_t)(rd16(LevelIndex) / 10u * 0x74u);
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
void MapPackRequest(uint16_t pack) { wr16(MapPackWanted, pack); }

/* $5FB8 */
void MapPackUnref(void) { wr16(MapPackWanted, 0); }

/* $5FE0: the loaded map pack's block, its unpacked size plus $110. */
static void MapPackFree(void)
{
    uint16_t sector, count, pack = rd16(MapPackLoaded);
    wr16(MapPackLoaded, 0);
    FreeMem(rd32(MapPack), PackLookup(pack, &sector, &count) + 0x110);
}

/* $5FBE: frees the loaded map pack if another one is asked for. */
void MapPackFreeStale(void)
{
    uint16_t loaded = rd16(MapPackLoaded);
    if (loaded && loaded != rd16(MapPackWanted))
        MapPackFree();
}

/* $5EF4: +0 the number of maps, the palette at +$C, then the maps from
   +$2C, then the tiles. */
static void MapPackLoad(void)
{
    uint16_t pack = rd16(MapPackWanted);
    wr16(MapPackLoaded, pack);
    uint32_t at = PackLoad(pack, MapPack, 0);
    Unpack(at);
    wr32(MapPalette, at + 0xC);
    wr32(MapMaps, at + 0x2C);
    wr32(MapTiles, at + 0x2C + rd16(at) * 0xE0u);
}

/* $5FCE: loads the map pack asked for, if it isn't the one loaded. */
void MapPackLoadPending(void)
{
    uint16_t pack = rd16(MapPackWanted);
    if (pack && pack != rd16(MapPackLoaded))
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

/* The tile graphics map cell (col, row) shows. */
static uint32_t CellTile(uint16_t cell) { return rd32(MapTiles) + sext16((uint16_t)(rd8(rd32(LevelMap) + sext16(cell)) << 7)); }

/* $BE9E: the 16 x 14 map into a copper list struct's bitplanes. */
static void MapDrawList(uint32_t list)
{
    uint32_t to = rd32(list);
    for (uint16_t row = 0; row < 14; row++, to += 0x200)
        for (uint16_t col = 0; col < 16; col++, to += 2)
            TileCopy(CellTile((uint16_t)(row * 16 + col)), to);
}

/* $BE8E: into both blit sources, once if they're the same. */
void MapDraw(void)
{
    MapDrawList(rd32(BlitSource));
    if (rd32(BlitSource2) != rd32(BlitSource))
        MapDrawList(rd32(BlitSource2));
}

/* $C006: tile gfx through mask over the map tile bg, into the screen. */
static void TileBlit(uint32_t to, uint32_t bg, uint32_t gfx, uint32_t mask)
{
    LeftD2Hi = 0xFFFF; /* $C00E: moveq #-1,d2 */
    for (int plane = 0; plane < 4; plane++, bg += 0x20, gfx += 0x20, to += 0x1DC0)
        BlitStart(0x0FCA0000u, 0xFFFFFFFFu, bg, gfx, mask, to, 0, 0, 0, 0x20, 0x401);
}

/* $BF5E: tile (graphics at TILE_GFX, masks at TileMasks) over map cell
   (col, row) of the screen. queue (d7) also queues the cell for both lists'
   restore. */
void TileDraw(uint16_t col, uint16_t row, uint16_t tile, int queue)
{
    uint32_t bg = CellTile((uint16_t)((row << 4) + col));
    uint16_t off = (uint16_t)((col + (uint16_t)((uint16_t)((row << 4) + row) << 4)) * 2);
    IntsOff();
    if (queue)
        BlitQueueAdd(0x401, 0x20, off); /* $BFD0 twice, inside this IntsOff */
    uint32_t to = rd32(Screen) + sext16(off);
    tile = (uint16_t)(tile << 5);
    if (tile & 0x8000) /* a negative tile: the map cell alone, through $BFE6's zero mask */
        TileBlit(to, bg, 0xBFE6, 0xBFE6);
    else
        TileBlit(to, bg, TILE_GFX + sext16((uint16_t)(tile << 2)), rd32(TileMasks) + sext16(tile));
    IntsOn();
}

/* $60E0: tiles $12..$14 down from the cell, rows counted from the bottom. */
static void LadderDraw(uint16_t col, uint16_t row)
{
    row = (uint16_t)(10 - row);
    for (uint16_t i = 0; i < 3; i++)
        TileDraw(col, (uint16_t)(row + i), (uint16_t)(0x12 + i), 0);
}

/* $BF24, from TaskRender in game: one of the 16 flower cells a frame, by
   the tick, redrawn in one of FlowerKind's three frames, if the cell still
   has its flower. */
void FlowersAnimate(void)
{
    uint16_t t = rd16(TickCount + 2), i = t & 0xF;
    int16_t f = (int16_t)((((t >> 4) + i) & 3) - 1);
    if (f < 0) {
        f = 1;
        LeftD2Hi = 0; /* $BF38: moveq #1,d2 */
    }
    uint32_t cell = FlowerCells + i * 4u;
    uint16_t col = rd16(cell), row = rd16(cell + 2);
    if (rd16(FlowerMap + row * 2u) >> (col & 15) & 1)
        TileDraw(col, row, (uint16_t)(f + rd16(FlowerKind)), 1);
}

/* 13 words from the record to Vars, and an end word. */
static void RowsCopy(uint32_t from, uint32_t to, uint16_t end)
{
    for (uint32_t i = 0; i < 13 * 2; i += 2)
        wr16(to + i, rd16(from + i));
    wr16(to + 26, end);
}

/* $6002 */
static void LevelFloors(uint32_t rec) { RowsCopy(rec + 0x2A, FloorMap, 0xFFFF); }

/* $601E: the bitmap at +$44, and its set cells as (col, row) pairs,
   shuffled. */
static void LevelFlowers(uint32_t rec)
{
    wr16(FlowerCount, 0x10);
    wr16(FlowerKind, (uint16_t)(rd16(LevelIndex) % 6 * 3));
    RowsCopy(rec + 0x44, FlowerMap, 0);
    uint32_t to = FlowerCells, bits = rec + 0x44;
    for (int16_t row = 12; row >= 0; row--, bits += 2) {
        uint16_t w = rd16(bits);
        for (int16_t col = 15; col >= 0; col--, w = (uint16_t)(w << 1))
            if (w & 0x8000) {
                wr16(to, (uint16_t)col);
                wr16(to + 2, (uint16_t)(12 - row));
                to += 4;
            }
    }
    for (uint32_t a = FlowerCells, i = 0; i < 16; i++, a += 4) {
        uint32_t b = FlowerCells + (RandomNext() & 0x3C), t = rd32(a);
        wr32(a, rd32(b));
        wr32(b, t);
    }
}

/* $6090: the bitmap at +$5E drawn as ladders, three cells tall, and each
   row ORed with the two above. */
static void LevelLadders(uint32_t rec)
{
    uint32_t bits = rec + 0x5E;
    for (int16_t row = 10; row >= 0; row--, bits += 2) {
        uint16_t w = rd16(bits);
        for (int16_t col = 15; col >= 0; col--, w = (uint16_t)(w << 1))
            if (w & 0x8000)
                LadderDraw((uint16_t)col, (uint16_t)row);
    }
    uint16_t a = 0, b = 0;
    uint32_t to = LadderMap;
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

/* $5D90: an end from w's bytes (column, row): its x and y, the middle of
   the 2x2 cells' bottom, into to; then tiles $15..$18 drawn there ($5DB4). */
static void CellPairEnd(uint16_t w, uint32_t to)
{
    uint16_t col = (uint16_t)(int8_t)(w >> 8), row = (uint16_t)(int8_t)w;
    wr16(to, (uint16_t)((col + 1) << 4));
    wr16(to + 2, (uint16_t)((row + 1) << 4));
    TileDraw(col, row, 0x15, 0);
    TileDraw(col, (uint16_t)(row + 1), 0x17, 0);
    TileDraw((uint16_t)(col + 1), row, 0x16, 0);
    TileDraw((uint16_t)(col + 1), (uint16_t)(row + 1), 0x18, 0);
}

/* $5D82: a pair of cells, the low word's end first, or none when negative. */
static void LevelCellPair(uint32_t from, uint32_t to)
{
    uint32_t d = rd32(from);
    if (d & 0x80000000u) {
        wr32(to, 0);
        wr32(to + 4, 0);
        return;
    }
    CellPairEnd((uint16_t)d, to);
    CellPairEnd((uint16_t)(d >> 16), to + 4);
}

/* $5D6C */
void LevelCellPairs(uint32_t rec)
{
    LevelCellPair(rec + 8, CellPairs);
    LevelCellPair(rec + 0xC, CellPairs + 8);
}

#define LIFT_SLOT 0x16C /* long: its entry in Lifts */
#define BOB_LEFT 0x136  /* frames to the turn */
#define BOB_SPAN 0x16C  /* frames between turns */

/* $9BAC: a shot lift's pieces, until the epoch moves on. */
void TaskLiftPieces(void)
{
    ObjectAnim(0x9BC4, 5);
    wr8(CurrentTask + OBJ_FRAME, 0x12);
    ObjectStepUntil();
    ObjectExit();
}

/* $9CAC: a rod held on it shoots it: pieces, 50 points, sound $D. */
static int LiftShot(void)
{
    if (!PlayerHolding(0x14, 0x10))
        return 0;
    ObjectAlloc(0, TaskLiftPieces); /* $53EA */
    ScorePopup(0x32);
    PlaySfx(0xD);
    return 1;
}

/* $9C24: once in game, rises from the bottom at a random speed with a
   random frame, its Lifts entry holding its x and its top a frame ahead;
   from the bottom again once off the top or shot. */
static void TaskLift(void)
{
    uint32_t me = CurrentTask;
    do
        Yield();
    while (!rd8(InGame));
    for (;;) {
        ObjFlags(2, 0);
        wr16(me + TASK_PRIO, 0xFF);
        wr16(me + OBJ_Y, 0xF0);
        wr8(me + OBJ_FRAME, 0x10);
        wr8(me + OBJ_FRAME + 1, (uint8_t)((RandomNext() & 3) + 0xC));
        wr32(me + OBJ_DY, (uint32_t)-(int32_t)((RandomNext() & 0x3FFF) + 0x4001));
        wr8(me + LIFT_SLOT, 0);
        do {
            uint32_t slot = rd32(me + LIFT_SLOT), dy = rd32(me + OBJ_DY);
            wr8(slot, 0xFF);
            wr32(me + OBJ_Y, rd32(me + OBJ_Y) + dy);
            wr16(slot + 4, (uint16_t)((dy + rd32(me + OBJ_Y)) >> 16));
            wr16(slot + 2, rd16(me + OBJ_X));
            if (ObjectStep()) {
                wr8(rd32(me + LIFT_SLOT), 0);
                ObjectExit();
            }
        } while (!LiftShot() && ObjY() >= -0x10);
    }
}

/* $9D52: the bobbing hazard's mount, until the epoch moves on. */
static void TaskBobberMount(void)
{
    ObjFlags(2, 0);
    wr16(CurrentTask + TASK_PRIO, 0xFE);
    wr8(CurrentTask + OBJ_FRAME, 0x10);
    wr8(CurrentTask + OBJ_FRAME + 1, 0x1C);
    ObjectStepUntil();
    ObjectExit();
}

/* $9CCE: once in game, a hazard over its mount bobbing up and down, a
   span set by its column, resting near each end; a player it touches
   dies. */
static void TaskBobber(void)
{
    uint32_t me = CurrentTask;
    do
        Yield();
    while (!rd8(InGame));
    ObjectAlloc(0, TaskBobberMount); /* $53EA */
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0xFF);
    wr8(me + OBJ_FRAME, 0x10);
    wr8(me + OBJ_FRAME + 1, 0x10);
    wr16(me + OBJ_Y + 2, 0x8000);
    wr32(me + OBJ_DY, 0x4000);
    uint16_t span = (uint16_t)((rd16(me + OBJ_X) >> 5) + 0x50);
    wr16(me + BOB_LEFT, span);
    wr16(me + BOB_SPAN, (uint16_t)(span * 2));
    do {
        if (rd16(me + BOB_LEFT) >= 0xC)
            wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
        wr16(me + BOB_LEFT, (uint16_t)(rd16(me + BOB_LEFT) - 1));
        if (!rd16(me + BOB_LEFT)) {
            wr16(me + BOB_LEFT, rd16(me + BOB_SPAN));
            wr32(me + OBJ_DY, (uint32_t)-(int32_t)rd32(me + OBJ_DY));
        }
        uint32_t p = PlayerTouching(0xC, 0x18);
        if (p)
            wr8(p + P_DYING, 0xFF);
    } while (!ObjectStep());
    ObjectExit();
}

/* $5D4A: a lift in column d (none when negative), with its Lifts entry. */
static void LiftSpawn(uint8_t d, uint32_t slot)
{
    if (d & 0x80)
        return;
    SetupSpawnWait(); /* the reference's VBL can come between spawns */
    uint32_t o = ObjectSpawn(TaskLift);
    wr32(o + LIFT_SLOT, slot);
    wr16(o + OBJ_X, (uint16_t)((int16_t)(int8_t)d << 4));
}

/* $5DEE: a bobber at the cell in w's bytes (column, row; none when
   negative). */
static void BobberSpawn(uint16_t w)
{
    if (w & 0x8000)
        return;
    SetupSpawnWait();
    uint32_t o = ObjectSpawn(TaskBobber);
    wr16(o + OBJ_X, (uint16_t)((int16_t)(int8_t)(w >> 8) << 4));
    wr16(o + OBJ_Y, (uint16_t)(((int16_t)(int8_t)w << 4) + 8));
}

/* $5D34 (+2/+3), $5DE0 (+4/+6) */
static void LevelLifts(uint32_t rec)
{
    LiftSpawn(rd8(rec + 2), Lifts);
    LiftSpawn(rd8(rec + 3), Lifts + 6);
}

static void LevelBobbers(uint32_t rec)
{
    BobberSpawn(rd16(rec + 4));
    BobberSpawn(rd16(rec + 6));
}

/* $5E3C: one enemy entry: x, y, kind, path. */
static void EnemySpawn(uint32_t e)
{
    if (rd8(e) & 0x80)
        return;
    IntsOff();
    uint8_t kind = rd8(e + 2);
    uint32_t o = ObjectSpawn(TaskEnemy);
    wr8(o + OBJ_FRAME, kind);
    wr32(o + OBJ_PATH, 0x266C + sext16(rd16(0x266C + rd8(e + 3) * 2u)));
    uint16_t x = (uint16_t)((int16_t)(int8_t)rd8(e) << 4);
    wr16(o + OBJ_X, x);
    wr16(o + OBJ_HOME_X, x);
    if (x <= 0x80)
        wr8(o + OBJ_FLAGS, rd8(o + OBJ_FLAGS) | 1);
    uint16_t y = (uint16_t)((int16_t)(int8_t)rd8(e + 1) << 4);
    wr16(o + OBJ_Y, y);
    wr16(o + OBJ_HOME_Y, y);
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) + 1));
    IntsOn();
}

/* $5E1A */
static void EnemiesSpawn(uint32_t rec)
{
    SetupSpawnWait();
    wr16(EnemiesLeft, 0);
    wr16(Vars + 0x15D6, 0); /* meaning unknown */
    for (uint32_t e = rec + 0x12, n = 0; n < 6; n++, e += 4) {
        EnemySpawnWait(); /* the reference's VBL can come between spawns */
        EnemySpawn(e);
    }
}

/* $48AE..$48C6, and the boss stage's $4732..$474A */
void LevelSetup(int sync)
{
    uint32_t rec = rd32(LevelRecord);
    LevelFloors(rec);
    LevelFlowers(rec);
    LevelLadders(rec);
    if (sync)
        SyncPoint(0x48BA);
    LevelCellPairs(rec);
    LevelLifts(rec);
    LevelBobbers(rec);
    EnemiesSpawn(rec);
}
