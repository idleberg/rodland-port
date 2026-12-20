#include "core.h"

/* TaskGameFlow from where master1's frame 0 has it: the title screen, the
   high scores, the attract loop, PlayGame and a level's start up to InGame;
   TaskCodeSum and TaskPlayer's wait to join. Branches master1 never takes
   stop as untranslated. */

#define HiScores (Vars + 0x34C8)     /* list head: +0 next, +4 prev */
#define HiScoreBuf (Vars + 0x34D2)
#define HiScoreReset (Vars + 0x1886)  /* Del: HiScoreInit saves the fresh table */
#define PictureEntry (Vars + 0x34D6)  /* the picture's 16 bytes at $D5BE */
#define PictureSize (Vars + 0x34DC)
#define Picture (Vars + 0x34E0)       /* PictureLoad's block, 0 if none */
#define PictureStrip (Vars + 0x34E4)  /* the next page image */
#define TitlePictureSize (Vars + 0x34E8)
#define TitlePicture (Vars + 0x34EC)

/* $4C6C: the rest of TitleScreen ($4C5C), after its ScreenClear. */
static void TitleScreenText(void)
{
    wr16(PrintDelay, 0); /* no delay between characters */
    wr32(PrintColours, 0x4C86);
    PrintString(0x4CC6);
    FadeIn();
}

/* $C7E4: a new entry at the tail: "Amanda  ", 10000, +$16 = 2. */
uint32_t HiScoreNew(void)
{
    uint32_t e = AllocMemClear(0x18);
    wr32(e + 4, rd32(HiScores + 4));
    wr32(HiScores + 4, e);
    wr32(e, HiScores);
    wr32(rd32(e + 4), e);
    wr32(e + 8, 0x416D616E);
    wr32(e + 0xC, 0x64612020);
    wr32(e + 0x12, 10000);
    wr16(e + 0x16, 2);
    return e;
}

/* $C8E6: sector $6DF over the entries' 16 bytes at +8, if it reads. */
static void HiScoreLoad(void)
{
    uint32_t buf = AllocMemWait(0x200);
    wr32(HiScoreBuf, buf);
    if (!DiskRead(0x6DF, 1, 0x8000, buf))
        for (uint32_t e = rd32(HiScores); e != HiScores; e = rd32(e), buf += 16)
            for (uint32_t i = 0; i < 16; i += 4)
                wr32(e + 8 + i, rd32(buf + i));
    FreeMem(rd32(HiScoreBuf), 0x200);
}

/* $C8CE: the buffer to sector $6DF. $8001: a write, which the port's DiskIo
   hands to DiskWriteHook: live play and the netplay host keep it in
   hiscores.sdf, and both netplay peers for the session's later reads;
   elsewhere it goes nowhere. */
static uint32_t HiScoreWrite(void) { return DiskRead(0x6DF, 1, 0x8001, rd32(HiScoreBuf)); }

/* $C872: the entries' 16 bytes at +8 to sector $6DF. */
static void HiScoreSave(void)
{
    uint32_t buf = AllocMemWait(0x200);
    wr32(HiScoreBuf, buf);
    for (uint32_t e = rd32(HiScores); e != HiScores; e = rd32(e), buf += 16)
        for (uint32_t i = 0; i < 16; i += 4)
            wr32(buf + i, rd32(e + 8 + i));
    uint32_t err = HiScoreWrite();
    if (err && err <= 0x1B) /* the port's DiskIo doesn't fail on $6DF */
        Untranslated("HiScoreSave retry", 0xC8AC);
    FreeMem(rd32(HiScoreBuf), 0x200);
}

/* $C7B8: ten entries, 100000 down to 10000, then the disk's. */
void HiScoreInit(void)
{
    wr32(HiScores, HiScores);
    wr32(HiScores + 4, HiScores);
    for (uint16_t n = 10; n; n--)
        wr32(HiScoreNew() + 0x12, n * 10000u);
    if (rd8(HiScoreReset))
        HiScoreSave();
    HiScoreLoad();
}

#define TableShown (Vars + 0x34D0)    /* set when the table's reveal is done */
#define EntryRunning (Vars + 0x34D1)  /* a name entry is open (ticket 04) */
#define WALK_DX 0x16C                 /* a walker's step, 16.16 */
#define WALK_TARGET 0x170             /* where it stops on the second pass */
#define WALK_DELAY 0x172              /* frames between its passes */

/* $CB50: one line: rank (Top for 1), score, name, level. */
static void HiScoreLine(uint32_t rank, uint32_t e)
{
    if (rank == 1) {
        wr16(PrintCol, (uint16_t)(rd16(PrintCol) - 1));
        PrintString(0xCBAC);
    } else {
        PrintNumber(rank, 2);
    }
    PrintSpace(), PrintSpace();
    PrintNumber(rd32(e + 0x12), 6);
    PrintSpace(), PrintSpace();
    PrintString(e + 8);
    PrintSpace(), PrintSpace();
    PrintNumber((uint16_t)(rd16(e + 0x16) + 1), 2);
}

/* $CAE6: the heading, then a line an entry, 2 rows apart. */
static void HiScoreText(void)
{
    wr16(PrintDelay, 0);
    wr32(PrintColours, 0xCEA2);
    PrintString(0xCB32);
    wr32(PrintColours, 0xCEC2);
    uint32_t rank = 1;
    for (uint32_t e = rd32(HiScores); e != HiScores; e = rd32(e), rank++) {
        wr16(PrintCol, 4);
        HiScoreLine(rank, e);
        wr32(PrintColours, 0xCEE2);
        wr16(PrintRow, (uint16_t)(rd16(PrintRow) + 2));
    }
}

/* $CA92: scrolls the table in from the top, a row a frame, unless cut
   short; then the whole of it, twice, unless only the abort cut it. */
static void TaskHiScoreReveal(void)
{
    uint32_t row = rd32(Screen) + 0x1DC0;
    wr8(AttractAbort, 0);
    for (int n = 0xE0; n; n--) {
        row -= 0x22;
        if (AttractAbortCheck())
            break;
        ScrollDownFrom(1, row);
        WaitFrame();
    }
    if (rd8(EntryRunning) || !rd8(AttractAbort)) {
        PlayAreaRestore();
        WaitFrame();
        PlayAreaRestore();
    }
    wr8(TableShown, 0xFF);
    TaskExit();
}

/* $CA68: the table drawn into the screen, then revealed. */
static void HiScoreTable(void)
{
    TextToScreen();
    HiScoreText();
    TextToLists();
    SyncPoint(0xCA74);
    wr8(TableShown, 0);
    SpawnTaskVblRetry(0, 0x116, TaskHiScoreReveal);
    do
        Yield();
    while (!rd8(TableShown));
}

#define P_RANK 0x30   /* player: its new entry's rank from 0, -1 for none */
#define P_ENTRY 0x32  /* long: that entry, 0 for none */
#define NAME_CHARS 0xCC80u /* the entry's characters: 0 rubs out, $3A ends */
#define NAME_END 0x3A

/* $CA20: unlinks e and puts it back before the first entry it beats or ties. */
static void HiScoreSort(uint32_t e)
{
    uint32_t next = rd32(e), prev = rd32(e + 4);
    wr32(prev, next);
    wr32(next + 4, prev);
    uint32_t at = HiScores;
    do
        at = rd32(at);
    while (at != HiScores && rd32(e + 0x12) < rd32(at + 0x12));
    wr32(e + 4, rd32(at + 4));
    wr32(at + 4, e);
    wr32(e, at);
    wr32(rd32(e + 4), e);
}

/* $C9D0: a best that ties or beats the last entry takes it over, nameless,
   with the level, and is sorted in; the best is cleared. */
static void HiScoreEnter(uint32_t p)
{
    wr32(p + P_ENTRY, 0);
    uint32_t e = rd32(HiScores + 4);
    if (rd32(p + P_HISCORE) < rd32(e + 0x12)) /* $CA06 */
        return;
    wr32(p + P_ENTRY, e);
    wr32(e + 8, 0x20202020u);
    wr32(e + 0xC, 0x20202020u);
    wr32(e + 0x12, rd32(p + P_HISCORE));
    wr16(e + 0x16, rd16(LevelIndex));
    HiScoreSort(e);
    wr32(p + P_HISCORE, 0);
}

/* $C9B0 */
static void HiScoreRank(uint32_t p)
{
    int16_t rank = 0;
    uint32_t e = rd32(HiScores);
    for (; e != HiScores && e != rd32(p + P_ENTRY); e = rd32(e))
        rank++;
    wr16(p + P_RANK, (uint16_t)(e == HiScores ? -1 : rank));
}

/* $CCBC: the cursor on character n of p's entry line. */
static void EntryCursor(uint32_t p, uint16_t n)
{
    wr16(PrintCol, (uint16_t)(n + 0x10));
    wr16(PrintRow, (uint16_t)(rd16(p + P_RANK) * 2 + 8));
}

/* $CC46: character ch (wrapped to 0..$3A) shown at n, and into the name,
   a space for the rub-out and end characters. Returns ch wrapped. */
static int16_t EntryShow(uint32_t p, uint32_t e, uint16_t n, int16_t ch)
{
    if (ch < 0)
        ch = NAME_END;
    if ((uint16_t)ch > NAME_END)
        ch = 0;
    EntryCursor(p, n);
    wr8(e + 8 + n, ch == NAME_END || !ch ? ' ' : rd8(NAME_CHARS + (uint16_t)ch));
    PrintChar(rd8(NAME_CHARS + (uint16_t)ch));
    return ch;
}

/* $CD18: until fire is let go, looked at every 4 yields. */
static void EntryFireRelease(uint32_t joy)
{
    do
        Yield(), Yield(), Yield(), Yield();
    while (rd16(joy) & 0x80);
}

/* $CCD2: until up, down or fire, or the abort flag; the repeat's press in
   *held counts once. Returns the input, and *fire for fire alone. */
static uint16_t EntryWait(uint32_t joy, uint16_t *held, int *fire)
{
    for (;;) {
        uint16_t in = rd16(joy) | *held;
        *held = 0;
        *fire = 0;
        if (rd8(AttractAbort) || (in & 5))
            return in;
        if (in & 0x80) {
            *fire = 1;
            return in;
        }
        Yield();
    }
}

/* $CCFA (up, bit 0), $CCFE (down, bit 2): while the direction is held,
   presses it again after *count yields, then every 5; let go, $19. */
static void EntryRepeat(uint32_t joy, int bit, uint16_t *count, uint16_t *held)
{
    for (;;) {
        if (!--*count) {
            *held |= (uint16_t)(1 << bit);
            *count = 5;
            return;
        }
        Yield();
        if (!(rd16(joy) >> bit & 1)) {
            *count = 0x19;
            return;
        }
    }
}

/* $CBEE: one character at n, from *ch: up and down step through them, fire
   takes it, the abort flag the rub-out. Returns the step to the next: back
   for the rub-out, else on. */
static int16_t EntryChar(uint32_t p, uint32_t joy, uint16_t n, int16_t *ch)
{
    uint32_t e = rd32(p + P_ENTRY);
    *ch = EntryShow(p, e, n, *ch);
    EntryFireRelease(joy);
    uint16_t count = 0x19, held = 0;
    for (;;) {
        int fire;
        uint16_t in = EntryWait(joy, &held, &fire);
        if (fire)
            break;
        if (rd8(AttractAbort)) {
            *ch = 0;
            break;
        }
        int up = in & 1;
        *ch = EntryShow(p, e, n, (int16_t)(*ch + (up ? 1 : -1)));
        EntryRepeat(joy, up ? 0 : 2, &count, &held);
    }
    EntryCursor(p, n);
    PrintChar(rd8(e + 8 + n));
    return *ch ? 1 : -1;
}

/* $CBBA: p's name, up to 8 characters, until the end character or the
   abort flag; then one entry fewer running. */
static void NameEntry(uint32_t p)
{
    wr8(AttractAbort, 0);
    if ((int16_t)rd16(p + P_RANK) >= 0) {
        uint32_t joy = rd32(p + P_JOY);
        int16_t ch = 1, n = 0;
        do {
            int16_t step = EntryChar(p, joy, (uint16_t)n, &ch);
            n = (int16_t)(n + step);
            if (n < 0)
                n = (int16_t)(n - step);
        } while (ch != NAME_END && !rd8(AttractAbort) && n < 8);
    }
    wr8(EntryRunning, (uint8_t)(rd8(EntryRunning) - 1));
    TaskExit();
}

static void TaskNameEntry1(void) { NameEntry(Player1); } /* $CBB0 */
static void TaskNameEntry2(void) { NameEntry(Player2); } /* $CBB6 */

/* $C93A: the players' bests into the table; for any that got in, the
   table and their name entries, then the table saved. */
void GameOver(void)
{
    HiScoreEnter(Player1);
    HiScoreEnter(Player2);
    HiScoreRank(Player1);
    HiScoreRank(Player2);
    if ((int16_t)(rd16(Player1 + P_RANK) & rd16(Player2 + P_RANK)) < 0)
        return;
    PaletteSet(0x4B06);
    ScreenFill();
    wr8(EntryRunning, 2);
    wr16(SongRequest, 6);
    HiScoreTable();
    SpawnTaskVblRetry(0, 0x116, TaskNameEntry1);
    SpawnTaskVblRetry(0, 0x116, TaskNameEntry2);
    do
        Yield();
    while (rd8(EntryRunning));
    wr16(SongRequest, 0);
    HiScoreSave();
    while (FireEdge()) /* $4AD6 */
        WaitFrame();
}

/* $CD38: what walker 2 drops, falling faster each frame to $D1, then
   its landed frame until the epoch moves on. */
static void TaskWalkDrop(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x0201);
    wr32(me + WALK_DX, 0); /* here the fall's speed */
    do {
        wr32(me + WALK_DX, rd32(me + WALK_DX) + 0x4000);
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + WALK_DX));
    } while ((int16_t)rd16(me + OBJ_Y) < 0xD1 && !ObjectStep());
    wr16(me + OBJ_Y, 0xD1);
    ObjectAnimStop();
    wr8(me + OBJ_FRAME + 1, 0xC);
    ObjectStepUntil();
    ObjectExit();
}

/* $CE02: walks across the screen at its first height, then again at the
   top until near WALK_TARGET; with Space the last key, walker 2 drops what
   it carries and goes; else its last animation until the epoch moves on. */
static void Walk(void)
{
    uint32_t me = CurrentTask;
    ObjectAnim(0xCE92, 6);
    uint16_t x0 = rd16(me + OBJ_X);
    do
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + WALK_DX));
    while (!ObjectStep() && (int16_t)rd16(me + OBJ_X) >= -0x10 && (int16_t)rd16(me + OBJ_X) < 0x110);
    wr16(me + OBJ_X, x0);
    wr16(me + OBJ_Y, 0x1C);
    if (rd16(me + WALK_DELAY))
        YieldN(rd16(me + WALK_DELAY));
    for (;;) {
        int16_t d = (int16_t)(rd16(me + OBJ_X) - rd16(me + WALK_TARGET));
        if (d < 0)
            d = (int16_t)-d;
        if (d - 1 <= 0)
            break;
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + WALK_DX));
        if (ObjectStep())
            break;
    }
    if (rd8(me + OBJ_FRAME) == 2 && rd16(LastKeyCode) == 0x40) {
        ObjectSpawnChild(TaskWalkDrop);
        ObjectStep();
        wr16(me + OBJ_WATCHED, (uint16_t)(rd16(me + OBJ_WATCHED) - 1)); /* $50E6: expired */
    }
    ObjectAnim(0xCE97, 10);
    ObjectStepUntil();
    ObjectExit();
}

static void WalkSet(uint16_t x, uint16_t y, uint16_t target, uint32_t dx, uint16_t delay, uint8_t bank)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_X, x);
    wr16(me + OBJ_Y, y);
    wr16(me + WALK_TARGET, target);
    wr32(me + WALK_DX, dx);
    wr16(me + WALK_DELAY, delay);
    wr8(me + OBJ_FRAME, bank);
}

/* $CD7E, $CDAC, $CDD6: the three walkers. */
static void TaskWalker2(void)
{
    YieldN(0x82);
    WalkSet(0x10C, 0xA0, 0x80, 0xFFFE8000u, 0, 2);
    Walk();
}

static void TaskWalker0(void)
{
    WalkSet(0xFFF0, 0x70, 0x60, 0x10000, 0, 0);
    ObjFlags(1, 0);
    Walk();
}

static void TaskWalker1(void)
{
    YieldN(0x14);
    WalkSet(0x110, 0xA0, 0xA0, 0xFFFF0000u, 0x1E, 1);
    Walk();
}

/* $C824: the high score table with the walkers, for $226 ticks or until
   cut short, unless a player is in. */
void HiScoreShow(void)
{
    if (AnyPlayerActive())
        return;
    ScreenClear();
    WaitFrame();
    WaitFrame();
    PaletteSet(0x4B06);
    ScreenFill();
    HiScoreTable();
    if (rd8(AttractAbort))
        return;
    ObjectSpawn(TaskWalker0);
    ObjectSpawn(TaskWalker1);
    ObjectSpawn(TaskWalker2);
    WaitTicksAbortable(0x226);
    wr16(ObjectEpoch, (uint16_t)(rd16(ObjectEpoch) + 1));
}

/* $D29E: pack 37, kept at TitlePicture. */
static void TitlePictureLoad(void)
{
    PackLoad(0x25, TitlePicture, TitlePictureSize);
    DiskMotorOff();
    Unpack(rd32(TitlePicture));
}

/* $D2D0 */
static void TitlePictureFree(void) { FreeMem(rd32(TitlePicture), rd32(TitlePictureSize)); }

/* $D338: the title's text, drawn straight into the screen. */
static void TitleText(void)
{
    wr16(PrintDelay, 0);
    TextToScreen();
    wr32(PrintColours, 0xD350);
    PrintString(0xD370);
}

/* $D2DC: the title picture with its text, for $1F4 ticks or until cut
   short, colour cycling meanwhile. */
static void AttractTitle(void)
{
    if (AnyPlayerActive())
        return;
    wr16(PrintDelay, 0);
    TextToLists();
    ScreenClear();
    BlitQueueWait();
    PaletteSet(0xD400);
    CopperWrite(0xDB72);
    PictureBlit(0, 0x100, 0xE0, 0x1C00, rd32(TitlePicture), TitleText);
    wr16(ColorCycleCount, 0);
    WaitTicksAbortable(0x1F4);
    wr8(ColorCycleCount, 0xFF);
    ScreenClear();
    CopperClear(0xDB72);
}

/* $D440: picture n from the table at $D5BE (16 bytes each), unless cut
   short: by fire in a game ($351D(a6) set), else by a player being in. */
static void PictureLoad(uint16_t n)
{
    BankFreeUnused();
    MapPackFreeStale();
    wr32(Picture, 0);
    uint32_t entry = 0xD5BE + n * 16u;
    wr32(PictureEntry, entry);
    if (rd8(AbortOnFire) ? FireEdge() : AnyPlayerActive())
        return;
    PackLoad(rd16(entry), Picture, PictureSize);
    DiskMotorOff();
    Unpack(rd32(Picture));
}

/* $D4AC */
void PictureFree(void) { FreeMem(rd32(Picture), rd32(PictureSize)); }

/* $D564: the next $C0 x $60 picture of the strip at $34E4(a6). */
static void PictureShowImage(void) { PictureBlit(0x224, 0xC0, 0x60, 0x900, rd32(PictureStrip), NULL); }

/* $D57E: page n's text from table, fire cutting it short, in the first font. */
static void PictureShowText(uint16_t n, uint32_t table)
{
    wr32(PrintColours, 0xD59E);
    uint32_t s = rd32(table + sext16((uint16_t)(n << 2)));
    wr8(PrintFireCuts, 0xFF);
    wr8(FontAlt, 0);
    PrintString(s);
    wr8(FontAlt, 0xFF);
}

/* $D4BC: the loaded picture's pages, each a palette, maybe an image (one
   flag bit a page) and text, 50 ticks apart unless cut short. */
static void PictureShow(void)
{
    if (!rd32(Picture))
        return;
    wr8(AttractAbort, 0);
    wr16(PrintDelay, 4);
    TextToLists();
    wr32(PictureStrip, rd32(Picture));
    uint32_t entry = rd32(PictureEntry);
    uint16_t images = rd16(entry + 4);
    for (uint16_t page = 0;;) {
        wr8(FireReleased, rd8(entry + 6));
        if (rd8(AbortOnFire) ? FireEdge() : AttractAbortCheck())
            break;
        ScreenClear();
        PaletteSet(rd32(rd32(entry + 0xC) + sext16((uint16_t)(page << 2))));
        SyncPoint(0xD516);
        CopperWrite(0xDBBC);
        int image = images & 1;
        images >>= 1;
        if (image) {
            PictureShowImage();
            wr32(PictureStrip, rd32(PictureStrip) + 0x2400);
        }
        PictureShowText(page, rd32(entry + 8));
        if (!rd8(AttractAbort))
            WaitTicksAbortable(50); /* $49F0 */
        if (++page >= rd16(entry + 2))
            break;
    }
    ScreenClear();
    CopperClear(0xDBBC);
}

static void PlayGame(void);

/* $4536: a demo: both players join on their streams for DemoIndex's level;
   their EXTRA letters, scores and the level are put back after. */
void RunDemo(void)
{
    if (AnyPlayerActive())
        return;
    wr32(Vars + 0x3528, 0); /* meaning unknown */
    for (uint32_t i = 0; i < 0xE0; i += 4)
        wr32(Vars + 0x15DE + i, 0); /* the enemies' trails */
    uint8_t extra1 = rd8(Player1 + P_EXTRA), extra2 = rd8(Player2 + P_EXTRA);
    uint32_t score1 = rd32(Player1 + P_SCORE), score2 = rd32(Player2 + P_SCORE);
    uint16_t level = rd16(LevelIndex);
    wr8(DemoMode, 0xFF);
    do
        WaitFrame();
    while (!AnyPlayerActive());
    PlayGame();
    wr16(DemoIndex, (uint16_t)((rd16(DemoIndex) + 1) & 3));
    wr8(JoinBlocked, 0);
    wr8(DemoMode, 0);
    wr16(LevelIndex, level);
    wr32(Player2 + P_SCORE, score2);
    wr32(Player1 + P_SCORE, score1);
    wr8(Player2 + P_EXTRA, extra2);
    wr8(Player1 + P_EXTRA, extra1);
}

/* $44CA: title, pictures and demos until a player joins. */
void Attract(void)
{
    if (AnyPlayerActive())
        return;
    BankRef(2);
    BankFreeUnused();
    BankLoadPending();
    TitlePictureLoad();
    while (!AnyPlayerActive()) {
        SyncPoint(0x44EA);
        wr16(SongRequest, 0);
        if (!rd16(DemoIndex))
            wr16(SongRequest, 4);
        AttractTitle();
        PictureLoad(0);
        HiScoreShow();
        PictureShow();
        PictureFree();
        wr16(SongRequest, 0);
        RunDemo();
    }
    BankUnref(2);
    TitlePictureFree();
}

/* $467E: picture n's pages between fades. */
void PictureScreen(uint16_t n)
{
    PictureLoad(n);
    FadeOut();
    ScreenClear();
    wr16(FadeDark, 0);
    PaletteRefresh();
    PictureShow();
    PictureFree();
}

/* $49A2: the song for the level's tens. */
static void LevelSong(void) { wr16(SongLevel, rd16(0x49B4 + (uint32_t)(rd16(LevelIndex) / 10) * 2)); }

/* $47EA: refs the level record's two banks. */
static void LevelBanksRef(uint32_t rec)
{
    BankRef(rd8(rec + 0x10));
    BankRef(rd8(rec + 0x11));
}

/* $4802 */
static void LevelBanksUnref(uint32_t rec)
{
    BankUnref(rd8(rec + 0x10));
    BankUnref(rd8(rec + 0x11));
}

/* $481E: one level, from loading it to its end. */
void LevelPlay(void)
{
    if (!AnyPlayerActive())
        return;
    LoadingScreen();
    LevelBanksRef(LevelRecordSet());
    uint16_t level = rd16(LevelIndex), first;
    MapPackRequest(LevelMapPack(level, &first));
    wr16(MapFirstLevel, first);
    static const uint16_t banks[] = {0x14, 0xF, 0x15, 0x13, 0x10};
    BankRefList(banks, sizeof banks / sizeof *banks);
    BankFreeUnused();
    MapPackFreeStale();
    BankLoadPending();
    MapPackLoadPending();
    DiskMotorOff();
    BankMirror(0x14);
    BankMirror(0xF);
    wr32(LevelMap, rd32(MapMaps) + (uint16_t)(level - rd16(MapFirstLevel)) * 0xE0u);
    wr16(LevelCount, (uint16_t)(rd16(LevelCount) + 1));
    WaitFrame();
    WaitFrame();
    wr8(LevelOver, 0);
    wr8(GameQuit, 0);
    MapDraw();
    LevelSetup(1);
    wr16(HurryOn, 0); /* and HurryPaused */
    wr32(Vars + 0x189E, 0);
    /* $48E0 is after the spawn: the reference can take a VBL in its allocation
       (master7's $4718), or past linking TaskLevelEnd in (master13's $C81) */
    SyncPointSpawn(0x48E0, TaskLevelEnd);
    SpawnTaskVbl(0, 0x116, TaskHurry);
    if (rd8(ScreenCleared)) {
        FadeOut();
        PaletteSet(rd32(MapPalette));
        QueueClearBoth();
        FadeIn();
    } else { /* $490A: from the level before, slid in */
        PaletteSet(rd32(MapPalette));
        LevelSlideIn(rd16(LevelIndex) >= 2 ? TaskScrollIn : TaskSlideIn);
    }
    wr16(Vars + 0x1882, 0); /* meaning unknown */
    wr8(InGame, 0xFF);
    wr8(RenderInGame, 0xFF);
    if (!rd8(DemoMode)) {
        LevelSong();
        wr16(SongRequest, rd16(SongLevel));
    }
    do
        Yield();
    while (AnyPlayerActive() && !rd8(LevelOver));
    /* $4950: every object, shot, enemy and player ends, and the level's
       banks and map pack are let go */
    WaitTicks(0x1E);
    wr8(InGame, 0);
    wr16(ObjectEpoch, (uint16_t)(rd16(ObjectEpoch) + 1));
    wr16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
    wr16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1));
    wr8(RenderInGame, 0);
    BlitQueueWait();
    wr16(PlayerEpoch, (uint16_t)(rd16(PlayerEpoch) + 1));
    MapPackUnref();
    LevelBanksUnref(rd32(LevelRecord));
    for (size_t i = 0; i < sizeof banks / sizeof *banks; i++)
        BankUnref(banks[i]);
    wr8(ScreenCleared, 0);
}

/* $9896: a spark of bank $1A, one of 8 anims (the second set when the tick
   count's bit 4 is set), thrown up at random, falling $28..$37 frames. */
static void TaskSpark(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FRAME, 0x1A);
    uint32_t anim = rd8(TickCount + 3) & 0x10 ? 0x9923 : 0x9908;
    ObjectAnim(anim + (RandomNext() & 7), 2);
    uint32_t r = RandomNext();
    wr32(me + OBJ_DY, (0xFFFF0000u | (r & 0xFFFF)) << 3);
    wr16(me + OBJ_DY, (uint16_t)(rd16(me + OBJ_DY) + 1));
    wr32(me + OBJ_DX, (uint32_t)(int32_t)(int16_t)(r >> 16) << 3);
    for (uint16_t n = (uint16_t)((RandomNext() & 0xF) + 0x28); n; n--) {
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) + 0x2000);
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
        ObjectStep(); /* expiry ignored */
    }
    ObjectExit();
}

/* $9872: a burst, 8 sparks twice, 10 ticks apart. */
static void TaskBurst(void)
{
    for (int i = 0; i < 2; i++) {
        for (int n = 0; n < 8; n++)
            ObjectAlloc(0, TaskSpark); /* $53EA */
        WaitTicks(0xA);
    }
    ObjectExit();
}

/* $9838: six bursts at random, $28 ticks apart. */
void TaskFireworks(void)
{
    for (int n = 0; n < 6; n++) {
        uint32_t o = ObjectSpawn(TaskBurst), r = RandomNext();
        wr16(o + OBJ_X, (uint16_t)((r & 0x7F) + 0x40));
        wr16(o + OBJ_Y, (uint16_t)((r >> 16 & 0x7F) + 0x20));
        WaitTicks(0x28);
    }
    TaskExit();
}

/* $4B3E: the boss beaten: the two lines of text drawn into both lists and
   then the screen, fireworks, 10000 points each, $122 ticks. */
void BossClear(void)
{
    wr16(SongRequest, 0);
    TextToLists();
    PaletteSet(0x4C1A);
    ScreenClear();
    ColoursWait(0x4BDA, 0x100); /* its blits drained (master14's $2197) */
    wr16(PrintDelay, 0);
    wr32(PrintColours, 0x4BDA);
    PrintString(0x4C3A);
    FadeIn();
    wr16(PrintDelay, 3);
    wr32(PrintColours, 0x4BFA);
    PrintString(0x4C47);
    TextToScreen();
    wr16(PrintDelay, 0);
    wr32(PrintColours, 0x4BDA);
    PrintString(0x4C3A);
    wr32(PrintColours, 0x4BFA);
    PrintString(0x4C47);
    SpawnTaskMain(0, 0x116, TaskFireworks);
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p))
            wr32(p + P_SCORE, rd32(p + P_SCORE) + 0x2710);
    WaitTicks(0x122);
}

/* $46D2: the boss stage after every tenth level: its record and map pack
   ($21 + the tens) and a second screen, song 8, no hurry, no slide-in;
   BossClear if it was won. */
void BossStage(void)
{
    FadeOut();
    ScreenClear();
    LoadingScreen();
    LevelBanksRef(BossRecordSet());
    uint16_t level = rd16(LevelIndex);
    wr16(MapFirstLevel, (uint16_t)-level); /* $5F72's d1, unused here */
    MapPackRequest((uint16_t)(level / 10u + 0x21));
    BankFreeUnused();
    MapPackFreeStale();
    BankLoadPending();
    MapPackLoadPending();
    DiskMotorOff();
    wr32(LevelMap, rd32(MapMaps));
    BossScreenAlloc();
    wr16(LevelCount, (uint16_t)(rd16(LevelCount) + 1));
    WaitFrame();
    WaitFrame();
    FadeOut();
    wr8(LevelOver, 0);
    wr8(GameQuit, 0);
    MapDraw();
    BossSetupWait(0); /* no sync point here, as LevelPlay's $48BA */
    LevelSetup(0);
    wr16(HurryOn, 0); /* and HurryPaused */
    wr8(RenderInGame, 0);
    wr8(Vars + 0x188C, 0); /* meaning unknown */
    SpawnTaskVbl(0, 0x116, TaskLevelEnd);
    PaletteSet(rd32(MapPalette));
    BossSetupWait(1);
    QueueClearBoth();
    FadeIn();
    wr8(Vars + 0x1890, 0x77); /* bits TaskBoss16 takes and gives back */
    wr16(Vars + 0x15D8, 0);   /* meaning unknown */
    wr8(InGame, 0xFF);
    wr8(BossStageOn, 0xFF);
    wr16(SongRequest, 8);
    do
        Yield();
    while (AnyPlayerActive() && !rd8(LevelOver));
    WaitTicks(0x1E);
    wr8(InGame, 0);
    wr8(BossStageOn, 0);
    wr16(ObjectEpoch, (uint16_t)(rd16(ObjectEpoch) + 1));
    wr16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
    wr16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1));
    wr8(RenderInGame, 0);
    BlitQueueWait();
    wr16(PlayerEpoch, (uint16_t)(rd16(PlayerEpoch) + 1));
    MapPackUnref();
    LevelBanksUnref(rd32(LevelRecord));
    FadeOut();
    ScreenClear();
    if (rd8(LevelOver))
        BossClear();
    BossScreenFree();
}

/* The EXTRA bonus screen ($CF34). */
#define ExtraPlayer (Vars + 0x34FEu)  /* long: the player record it's for */
#define ExtraOut (Vars + 0x34FDu)     /* set: the letters spiral away */
#define ExtraPicSize (Vars + 0x34F0u) /* picture 44's block */
#define ExtraPic (Vars + 0x34F4u)
#define XB_ANGLE 0x16C  /* a letter's angle round ($82, $52), low byte */
#define XB_RADIUS 0x16E
#define XB_SPIN 0x170   /* how fast the angle falls, x16 */

/* $D19E: at angle (low byte) and radius round ($82, $52), sine table $5AB8
   ($5A9C), then ObjectStep. Nonzero when the object is to end. */
static int ExtraOrbit(uint16_t angle, uint16_t radius)
{
    uint32_t me = CurrentTask, a = angle & 0xFFu;
    int16_t r = (int16_t)(uint16_t)(radius << 8);
    int16_t sin = (int16_t)rd16(0x5AB8 + a * 2), cos = (int16_t)rd16(0x5AB8 + ((a + 0x40) & 0xFFu) * 2);
    wr32(me + OBJ_X, (uint32_t)(cos * r) + 0x828000u);
    wr32(me + OBJ_Y, (uint32_t)(r * sin) + 0x528000u);
    return ObjectStep();
}

/* $D10A: letter n of EXTRA, from x = $82 + dx, waiting $32 + wait frames,
   then spiralling in, and out once ExtraOut is set. */
static void ExtraLetter(int16_t dx, uint16_t wait, uint8_t n)
{
    uint32_t me = CurrentTask;
    wr16(me + XB_ANGLE, 0x80);
    wr16(me + XB_RADIUS, (uint16_t)-dx);
    wr16(me + XB_SPIN, 0);
    wr16(me + OBJ_X, (uint16_t)(dx + 0x82));
    wr16(me + OBJ_Y, 0x52);
    wr8(me + OBJ_FRAME + 1, n);
    wr8(me + OBJ_FRAME, 0x10);
    ObjectSteps((uint16_t)(0x32 + wait));
    for (;;) {
        int16_t spin = (int16_t)(rd16(me + XB_SPIN) + 1);
        if (spin >= 0x40)
            spin = 0x40;
        wr16(me + XB_SPIN, (uint16_t)spin);
        wr16(me + XB_ANGLE, (uint16_t)(rd16(me + XB_ANGLE) - (spin >> 4)));
        int16_t r = (int16_t)(rd16(me + XB_RADIUS) + 1);
        if (r > 0x64)
            r = 0x64;
        wr16(me + XB_RADIUS, (uint16_t)r);
        if (ExtraOrbit(rd16(me + XB_ANGLE), (uint16_t)r))
            break;
        if (!rd8(ExtraOut))
            continue;
        for (;;) { /* $D176 */
            int16_t s = (int16_t)(rd16(me + XB_SPIN) + 4);
            wr16(me + XB_SPIN, (uint16_t)s);
            wr16(me + XB_ANGLE, (uint16_t)(rd16(me + XB_ANGLE) - (s >> 4)));
            wr16(me + XB_RADIUS, (uint16_t)(rd16(me + XB_RADIUS) - 1));
            if (!rd16(me + XB_RADIUS) || ExtraOrbit(rd16(me + XB_ANGLE), rd16(me + XB_RADIUS)))
                break;
        }
        break;
    }
    ObjectExit(); /* $D19A */
}

static void ExtraLetterE(void) { ExtraLetter(-0x24, 0x28, 0); } /* $D0DA */
static void ExtraLetterX(void) { ExtraLetter(-0x12, 0x1E, 1); } /* $D0E4 */
static void ExtraLetterT(void) { ExtraLetter(0, 0x14, 2); }     /* $D0EE */
static void ExtraLetterR(void) { ExtraLetter(0x12, 0xA, 3); }   /* $D0F8 */
static void ExtraLetterA(void) { ExtraLetter(0x24, 0, 4); }     /* $D102 */

/* $D1BC: frame 5 of bank $10 circling ($82, $52) at radius 5. */
static void ExtraBadge(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FRAME, 0x10);
    wr8(me + OBJ_FRAME + 1, 5);
    wr16(me + OBJ_X, 0x82);
    wr16(me + OBJ_Y, 0x52);
    do
        wr16(me + XB_ANGLE, (uint16_t)(rd16(me + XB_ANGLE) - 2));
    while (!ExtraOrbit(rd16(me + XB_ANGLE), 5));
    ObjectExit();
}

/* $D0B6: a letter flies in, and the HUD's EXTRA loses its first. */
static void ExtraLetterIn(TaskFn letter)
{
    ObjectSpawn(letter);
    wr16(TextCol, 0);
    uint32_t p = rd32(ExtraPlayer);
    wr8(p + P_EXTRA, (uint8_t)((rd8(p + P_EXTRA) << 1) & 0x1F));
    WaitTicks(0x14);
}

/* The image's $635B words from $100 taken from $156A(a6): 0 for an
   untouched image ($CFD6, $D288). */
static void ExtraImageSum(void)
{
    uint16_t sum = 0;
    for (uint32_t a = 0x100, n = 0x635B; n--; a += 2)
        sum = (uint16_t)(sum + rd16(a));
    wr16(MapFirstLevel, (uint16_t)(rd16(MapFirstLevel) - sum));
}

/* $CF02: on the VBL list, three white flashes, then back from white. */
static void TaskExtraFlash(void)
{
    for (int i = 0; i < 3; i++) { /* $CF1C */
        wr16(FadeTint, 0);
        PaletteSet(rd32(PaletteCurrent));
        WaitFrame();
        wr16(FadeTint, 0x100);
        PaletteSet(rd32(PaletteCurrent));
        WaitFrame();
    }
    do {
        PaletteSet(rd32(PaletteCurrent));
        WaitFrame();
        wr16(FadeTint, (uint16_t)(rd16(FadeTint) - 6));
    } while (!(rd16(FadeTint) & 0x8000));
    wr16(FadeTint, 0);
    PaletteSet(rd32(PaletteCurrent));
    WaitFrame();
    TaskExit();
}

/* $CF34: player p's bonus for all of EXTRA: the letters, picture 44, its
   name, 10000 points and a life. */
static void ExtraBonus(uint32_t p)
{
    wr32(ExtraPlayer, p);
    wr8(p + P_EXTRA, 0x1F);
    wr8(ExtraOut, 0);
    wr8(Vars + 0x34FB, 0); /* both: meaning unknown, nothing else reads them */
    wr8(Vars + 0x34FC, 0);
    BankRef(0x10);
    BankFreeUnused();
    MapPackFreeStale();
    BankLoadPending();
    FadeOut();
    ScreenClear();
    BlitQueueWait();
    wr16(FadeDark, 0);
    PaletteRefresh();
    PaletteSet(0x4B06);
    SyncPoint(0xCF78);
    ExtraLetterIn(ExtraLetterE);
    ExtraLetterIn(ExtraLetterX);
    ExtraLetterIn(ExtraLetterT);
    ExtraLetterIn(ExtraLetterR);
    ExtraLetterIn(ExtraLetterA);
    PackLoad(0x2C, ExtraPic, ExtraPicSize); /* $D20A: the motor stays on */
    Unpack(rd32(ExtraPic));
    WaitTicksAbortable(0x96);
    wr8(ExtraOut, 0xFF);
    WaitTicks(0x64);
    SpawnTaskVbl(-0x64, 0x116, TaskExtraFlash);
    wr16(ObjectEpoch, (uint16_t)(rd16(ObjectEpoch) + 1));
    PaletteSet(0xD25A); /* $D23A */
    PictureBlit(0, 0x100, 0xE0, 0x1C00, rd32(ExtraPic), NULL);
    FreeMem(rd32(ExtraPic), rd32(ExtraPicSize)); /* $D27A */
    ExtraImageSum();
    SyncPoint(0xCFD0);
    ObjectSpawn(ExtraBadge);
    ExtraImageSum();
    SyncPoint(0xCFF2);
    WaitTicksAbortable(0x32);
    TextToLists();
    wr32(PrintColours, 0xD096);
    wr16(PrintDelay, 4);
    wr8(PrintFireCuts, 0xFF);
    PrintString(0xDAB4);
    WaitTicksAbortable(0x32);
    BlitQueueAdd(0x610, 2, 0x1540); /* $BA84 */
    WaitTicksAbortable(0x1E);
    wr16(PrintDelay, 0);
    PrintString(rd32(rd32(ExtraPlayer) + 0x40)); /* the player's name */
    PrintString(0xDB14);
    p = rd32(ExtraPlayer);
    wr32(p + P_SCORE, rd32(p + P_SCORE) + 10000);
    WaitTicksAbortable(0x64);
    wr16(ObjectEpoch, (uint16_t)(rd16(ObjectEpoch) + 1));
    p = rd32(ExtraPlayer);
    wr16(p + P_LIVES, (uint16_t)(rd16(p + P_LIVES) + 1));
    FadeOut();
    ScreenClear();
    wr16(FadeDark, 0);
    PaletteRefresh();
    SyncPoint(0xD06E);
    BankUnref(0x10);
}

/* $49BC: a player with all of EXTRA gets the bonus, with song 9. */
void ExtraCheck(void)
{
    if (rd8(DemoMode) || !AnyPlayerActive())
        return;
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p) && rd8(p + P_EXTRA) == 0x1F) {
            wr16(SongRequest, 9);
            ExtraBonus(p);
        }
}

/* $464A: the pictures after levels 1, 13 and 39 (2, 3 and 4), with song 7. */
void LevelPictures(void)
{
    if (rd8(DemoMode) || !AnyPlayerActive())
        return;
    uint16_t next = (uint16_t)(rd16(LevelIndex) + 1);
    uint16_t n;
    switch (next) {
    case 2: n = 2; break;
    case 0xE: n = 3; break;
    case 0x28: n = 4; break;
    default: return;
    }
    wr16(SongRequest, 7);
    PictureScreen(n);
}

/* $52C2: a word of the image from $100 a turn, $635B of them, their sum
   added to its own block's back link before it exits: 0 for an untouched
   image, else the task list breaks. */
void TaskImageSum(void)
{
    /* A word a pass, so the frame it ends in is CPU time: under a log with
       sync lines it sums at once and yields until the frame logged at
       $52E2 (SYNC_BACKGROUND), which the main list doesn't wait for. */
    int logged = SyncLogged();
    uint16_t sum = 0;
    for (uint32_t a = 0x100, n = (uint16_t)(0x64 + rd16(0x52EA)) + 1u; n--; a += 2) {
        if (!logged)
            Yield();
        sum = (uint16_t)(sum + rd16(a));
    }
    if (logged)
        do
            Yield();
        while (!SyncReached(SYNC_BACKGROUND));
    wr32(CurrentTask + TASK_PREV, rd32(CurrentTask + TASK_PREV) + sum);
    TaskExit();
}

/* $4F10: adds SavedVec60 ^ the key, +1, to $149E(a6): 0 with the right key. */
static void CopylockKeyCheck(void)
{
    wr32(Vars + 0x149E, rd32(Vars + 0x149E) + (rd32(SavedVec60) ^ 0x51C4631Cu) + 1);
}

/* $4D00: GAME OVER, and Please Try Again unless every level was played,
   then 50 ticks. Not in a demo. */
void GameOverScreen(void)
{
    if (rd8(DemoMode))
        return;
    CopylockKeyCheck();
    TextToLists();
    PaletteSet(0x4D96);
    ScreenFill();
    wr16(PrintDelay, 6);
    wr32(PrintColours, 0x4D56);
    PrintString(0x4DB6);
    if (rd16(LevelIndex) != 0x28) {
        wr16(PrintDelay, 2);
        wr32(PrintColours, 0x4D76);
        PrintString(0x4DC9);
    }
    WaitTicks(0x32);
}

/* $45A2: levels from 0 until the players are out. */
static void PlayGame(void)
{
    wr16(LevelIndex, 0);
    if (rd8(DemoMode)) /* DemoLevels, $459A */
        wr16(LevelIndex, rd16(0x459A + rd16(DemoIndex) * 2u));
    wr16(Vars + 0x352E, 0); /* both: meaning unknown */
    wr8(GameWon, 0);
    wr8(AbortOnFire, 0xFF);
    while (FireEdge()) /* $4AD6 */
        WaitFrame();
    if (!rd8(DemoMode))
        PictureScreen(1);
    for (;;) {
        LevelPlay();
        ExtraCheck();
        LevelPictures();
        wr8(JoinBlocked, 0xFF);
        if (!rd8(DemoMode) && AnyPlayerActive()) { /* $46A2 */
            SpawnTaskMain(0, 0x116, TaskImageSum);
            if ((rd16(LevelIndex) + 1) % 10 == 0)
                BossStage();
        }
        if (rd8(DemoMode) || !AnyPlayerActive())
            break;
        wr16(LevelIndex, (uint16_t)(rd16(LevelIndex) + 1));
        if (rd16(LevelIndex) >= 0x28)
            break;
    }
    PlayGameEnd();
}

/* $4600: the game's end: faded out and cleared, picture 5 if it was won
   ($4626), then GameOverScreen. */
void PlayGameEnd(void)
{
    wr8(AbortOnFire, 0);
    wr16(SongRequest, 0);
    BankFreeUnused();
    MapPackFreeStale();
    FadeOut();
    ScreenClear();
    wr16(FadeDark, 0);
    PaletteRefresh();
    if (rd8(GameWon))
        PictureScreen(5); /* $4626 */
    GameOverScreen();
}

/* $44AE..: the high scores, then attract and game, forever. */
void GameFlowMain(void)
{
    HiScoreInit();
    for (;;) {
        wr8(JoinBlocked, 0);
        Attract();
        PlayGame();
        GameOver();
        Yield();
    }
}

/* $4484..: the banks every screen needs. */
static void GameFlowLoad(void)
{
    static const uint16_t banks[] = {0, 1, 0x11, 0x12, 0x1A};
    BankRefList(banks, sizeof banks / sizeof *banks);
    BankFreeUnused();
    BankLoadPending();
    ScreenClear();
    GameFlowMain();
}

/* $B19E's setup for each player, in d0..d6 and a0..a3. */
static const struct {
    uint32_t p;
    uint16_t hud_row;
    uint8_t bank, ladder_frame;
    uint16_t start_x;
    uint8_t start_flags;
    uint16_t w3e; /* +$3E: meaning unknown */
    uint16_t life_char;
    uint32_t joy;
    uint32_t l40; /* +$40: meaning unknown */
    uint32_t streams, life_colours;
} PlayerSetup[2] = {
    {Player1, 6, 0, 0, 0x60, 1, 0, 0x5B, JoyPort1, 0xDAE8, 0x22E0C, 0xC59A},
    {Player2, 0x13, 1, 1, 0xA0, 0, 0x20, 0x5D, JoyPort0, 0xDAFE, 0x2320C, 0xC5DA},
};

/* $B19E: each player's record, then $B1EA its TaskPlayer, the record at +$116. */
static void PlayersInit(void)
{
    for (int i = 0; i < 2; i++) {
        uint32_t p = PlayerSetup[i].p;
        wr16(p + P_HUD_ROW, PlayerSetup[i].hud_row);
        wr8(p + P_BANK, PlayerSetup[i].bank);
        wr8(p + P_LADDER_FRAME, PlayerSetup[i].ladder_frame);
        wr16(p + P_START_X, PlayerSetup[i].start_x);
        wr8(p + P_START_FLAGS, PlayerSetup[i].start_flags);
        wr16(p + 0x3E, PlayerSetup[i].w3e);
        wr16(p + P_LIFE_CHAR, PlayerSetup[i].life_char);
        wr32(p + P_JOY, PlayerSetup[i].joy);
        wr32(p + 0x40, PlayerSetup[i].l40);
        wr32(p + P_STREAMS, PlayerSetup[i].streams);
        wr32(p + P_LIFE_COLOURS, PlayerSetup[i].life_colours);
        wr32(p + P_SCORE, 0);
        wr32(p + P_HISCORE, 0);
        wr8(p, 0);
        wr8(p + P_SMASH, 0);
        wr32(SpawnTaskVblRetry(-1, 0x11A, TaskPlayer) + 0x116, p);
    }
}

/* $4C5C */
static void TitleScreen(void)
{
    TextToLists();
    PaletteSet(0x4CA6);
    ScreenClear();
    TitleScreenText();
}

/* $4412, MainInit's one main-list task: the tile masks, the players and
   the frame's tasks, the title, then the game. */
void TaskGameFlow(void)
{
    TileMasksBuild();
    wr8(AbortOnFire, 0);
    wr8(InGame, 0);
    wr8(LevelOver, 0);
    wr8(GameQuit, 0);
    wr8(FontAlt, 0xFF);
    wr16(Vars + 0x3632, 1); /* PlayerMode (player.c) */
    PlayersInit();
    SpawnTaskVbl((int16_t)0x8001, 0x116, TaskRender);
    SpawnTaskVbl(0x7FFF, 0x116, TaskCopperSwap);
    SpawnTaskVbl(0, 0x116, TaskMusic);
    SpawnTaskMain(0, 0x116, TaskHud);
    SpawnTaskVbl(0, 0x116, TaskCodeSum);
    TitleScreen();
    GameFlowLoad();
}

/* TaskGameFlow's stack at frame 0 of master1: BlitQueueWait inside the
   ScreenClear at $4C68, inside TitleScreen, called from $4480. */
void BlitQueueWaitResume(uint32_t sp)
{
    BlitQueueWait();
    Resume(sp + 4);
}

void TitleScreenResume(uint32_t sp)
{
    TitleScreenText();
    Resume(sp + 4);
}

/* $4C84: TitleScreen's rts, after FadeIn */
void TitleScreenEndResume(uint32_t sp) { Resume(sp + 4); }

void GameFlowLoadResume(uint32_t sp)
{
    (void)sp;
    GameFlowLoad();
}

/* $44AE: after GameFlowLoad's ScreenClear */
void GameFlowHiScoreResume(uint32_t sp)
{
    (void)sp;
    GameFlowMain();
}

/* $4EE4..$4F0C from inside the loop: a rol/add sum of $100..$BD04, one word
   every third pass, added to CopperList when done (0 on a genuine disk). */
static void CodeSumFrom(uint16_t sum, uint16_t left, uint32_t at)
{
    for (;;) {
        sum = (uint16_t)((uint16_t)(sum << 1 | sum >> 15) + rd16(at));
        at += 2;
        if (left-- == 0)
            break;
        YieldN(3);
    }
    wr32(CopperList, rd32(CopperList) + sum);
    TaskExit();
}

/* $4EE4, prio 0 */
void TaskCodeSum(void)
{
    YieldN(3);
    CodeSumFrom(0, 0xBC04 >> 1, 0x100);
}

/* $4EFC, after YieldN: d0, d1 and a0 saved above the return. */
void TaskCodeSumResume(uint32_t sp)
{
    CodeSumFrom((uint16_t)rd32(sp + 4), (uint16_t)rd32(sp + 8), rd32(sp + 12));
}

/* TaskPlayer's waits: it yields with its record in a4 ($B23E..$B33A). */
static void PlayerWaitFrame(void)
{
    LeftA4 = rd32(CurrentTask + 0x116);
    WaitFrame();
}

/* $B344 */
static void PlayerStreamsOff(uint32_t p)
{
    wr8(p + P_PLAYBACK, 0);
    wr8(p + P_RECORDING, 0);
}

/* $B34E: in a demo, DemoIndex's stream from the start, played back, or
   recorded if down (4) is held. */
static void DemoStreamStart(uint32_t p)
{
    PlayerStreamsOff(p);
    if (!rd8(DemoMode))
        return;
    wr32(p + P_STREAM_AT, rd32(p + P_STREAMS) - 2 + sext16((uint16_t)(rd16(DemoIndex) * 0x100)));
    wr16(p + P_STREAM_LEFT - 1, 1);
    wr8(p + P_INPUT, 0xFF);
    wr8(p + ((uint8_t)rd16(rd32(p + P_JOY)) == 4 ? P_RECORDING : P_PLAYBACK), 0xFF);
}

/* $B38C: the port word, or in playback the stream's byte, each held for
   the frames after it. */
static uint16_t PlayerReadInput(uint32_t p)
{
    uint16_t in = rd16(rd32(p + P_JOY));
    if (rd8(p + P_PLAYBACK)) {
        uint32_t at = rd32(p + P_STREAM_AT);
        wr8(p + P_STREAM_LEFT, (uint8_t)(rd8(p + P_STREAM_LEFT) - 1));
        if (!rd8(p + P_STREAM_LEFT)) {
            at += 2;
            wr8(p + P_STREAM_LEFT, rd8(at + 1));
        }
        wr32(p + P_STREAM_AT, at);
        return rd8(at);
    }
    if (rd8(p + P_RECORDING)) /* the demo recorder: out of scope */
        Untranslated("PlayerReadInput record", 0xB3BC);
    return in;
}

/* $B2BC: one life, from the level's start. */
static void PlayerLife(void)
{
    do {
        PlayerWaitFrame();
        if (!rd8(AbortOnFire)) { /* $B33A: the game's over: no lives left */
            wr16(rd32(CurrentTask + 0x116) + P_LIVES, 0);
            return;
        }
    } while (!rd8(InGame) || rd8(LevelOver));
    uint32_t p = rd32(CurrentTask + 0x116);
    wr8(p + P_DEAD, 0);
    wr16(p + P_COMBO, 0);
    uint32_t o = ObjectSpawn(TaskPlayerObject);
    p = rd32(CurrentTask + 0x116);
    wr32(o + OBJ_RECORD, p);
    wr16(o + OBJ_X, rd16(p + P_START_X));
    wr8(o + OBJ_FLAGS, rd8(p + P_START_FLAGS));
    wr8(o + OBJ_FRAME, rd8(p + P_BANK));
    DemoStreamStart(p);
    do { /* the input, a frame at a time, until the object ends the life */
        wr8(p + P_INPUT_PREV, rd8(p + P_INPUT));
        wr8(p + P_INPUT, (uint8_t)PlayerReadInput(p));
        PlayerWaitFrame();
        p = rd32(CurrentTask + 0x116);
    } while (!rd8(p + P_DEAD));
    if (rd32(p + P_SCORE) > rd32(p + P_HISCORE))
        wr32(p + P_HISCORE, rd32(p + P_SCORE));
    wr8(p + P_HIT, 0);
    PlayerStreamsOff(p);
}

/* $B266: 3 lives and no score, then lives until they run out (or the game
   is quit, or $3520(a6)); $1888(a6), the cheat, never runs out. */
static void PlayerGame(void)
{
    uint32_t p = rd32(CurrentTask + 0x116);
    wr8(p + P_OUT, 0xFF);
    wr16(p + P_LIVES, 3);
    wr32(p + P_SCORE, 0);
    wr32(p + P_HISCORE, 0);
    wr8(p + P_EXTRA, 0);
    do
        PlayerWaitFrame();
    while (!rd8(AbortOnFire));
    do {
        p = rd32(CurrentTask + 0x116);
        wr16(p + P_LIVES, (uint16_t)(rd16(p + P_LIVES) - 1));
        if (rd16(p + P_LIVES) & 0x8000)
            wr16(p + P_LIVES, 0);
        wr8(p + P_OUT, 0);
        PlayerLife();
        p = rd32(CurrentTask + 0x116);
        if (rd8(AttractAbort) || rd8(GameWon))
            return;
    } while (rd8(Vars + 0x1888) || rd16(p + P_LIVES));
}

/* $B248..: each tick until $3524(a6) is clear and fire is pressed (or a
   demo runs), then joins: active until its game is over. */
static void TaskPlayerWait(void)
{
    for (;;) {
        if (!rd8(JoinBlocked)) {
            uint32_t p = rd32(CurrentTask + 0x116);
            if (rd8(DemoMode) || PlayerReadInput(p) & 0x80) {
                wr8(p, 0xFF);
                PlayerGame();
                wr8(rd32(CurrentTask + 0x116), 0);
            }
        }
        PlayerWaitFrame();
    }
}

/* $B23E: a $11A block, the player record at +$116. */
void TaskPlayer(void)
{
    wr8(rd32(CurrentTask + 0x116), 0);
    WaitFrame();
    TaskPlayerWait();
}

void TaskPlayerResume(uint32_t sp)
{
    (void)sp;
    TaskPlayerWait();
}
