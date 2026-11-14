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

/* $C7B8: ten entries, 100000 down to 10000, then the disk's. */
void HiScoreInit(void)
{
    wr32(HiScores, HiScores);
    wr32(HiScores + 4, HiScores);
    for (uint16_t n = 10; n; n--)
        wr32(HiScoreNew() + 0x12, n * 10000u);
    if (rd8(HiScoreReset))
        Untranslated("HiScoreSave", 0xC872);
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

/* $CE02: walks across the screen at its first height, then again at the
   top until near WALK_TARGET, then its last animation until the epoch
   moves on. */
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
    if (rd8(me + OBJ_FRAME) == 2 && rd16(LastKeyCode) == 0x40)
        Untranslated("Walk key", 0xCE70);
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
        SyncPoint(0xD4FC);
        ScreenClear();
        PaletteSet(rd32(rd32(entry + 0xC) + sext16((uint16_t)(page << 2))));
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
    SyncPoint(0x4684);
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
    LevelSetup();
    wr16(Vars + 0x1884, 0); /* the hurry's freeze and HurryPaused */
    wr32(Vars + 0x189E, 0);
    SpawnTaskVbl(0, 0x116, TaskLevelEnd);
    SpawnTaskVbl(0, 0x116, TaskHurry);
    if (rd8(ScreenCleared)) {
        FadeOut();
        PaletteSet(rd32(MapPalette));
        QueueClearBoth();
        FadeIn();
    } else { /* $490A: from the level before, slid in */
        PaletteSet(rd32(MapPalette));
        if (rd16(LevelIndex) >= 2)
            Untranslated("LevelPlay scrolled in", 0xC050);
        LevelSlideIn();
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

/* $49BC: a player with all of EXTRA gets the bonus game (untranslated). */
static void ExtraCheck(void)
{
    if (rd8(DemoMode) || !AnyPlayerActive())
        return;
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p) && rd8(p + P_EXTRA) == 0x1F)
            Untranslated("ExtraCheck bonus game", 0x49E2);
}

/* $464A: the pictures after levels 1, 13 and 39 (untranslated). */
static void LevelPictures(void)
{
    if (rd8(DemoMode) || !AnyPlayerActive())
        return;
    uint16_t next = (uint16_t)(rd16(LevelIndex) + 1);
    if (next == 2 || next == 0xE || next == 0x28)
        Untranslated("LevelPictures", 0x4674);
}

/* $52C2: a word of the image from $100 a turn, $635B of them, their sum
   added to its own block's back link before it exits: 0 for an untouched
   image, else the task list breaks. */
void TaskImageSum(void)
{
    uint16_t sum = 0;
    for (uint32_t a = 0x100, n = (uint16_t)(0x64 + rd16(0x52EA)) + 1u; n--; a += 2) {
        Yield();
        sum = (uint16_t)(sum + rd16(a));
    }
    wr32(CurrentTask + TASK_PREV, rd32(CurrentTask + TASK_PREV) + sum);
    TaskExit();
}

/* $45A2: levels from 0 until the players are out. */
static void PlayGame(void)
{
    wr16(LevelIndex, 0);
    if (rd8(DemoMode)) /* DemoLevels, $459A */
        wr16(LevelIndex, rd16(0x459A + rd16(DemoIndex) * 2u));
    wr16(Vars + 0x352E, 0); /* both: meaning unknown */
    wr8(Vars + 0x3520, 0);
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
                Untranslated("PlayGame every tenth level", 0x46D2);
        }
        if (rd8(DemoMode) || !AnyPlayerActive())
            break;
        wr16(LevelIndex, (uint16_t)(rd16(LevelIndex) + 1));
        if (rd16(LevelIndex) >= 0x28)
            break;
    }
    /* $4600 */
    wr8(AbortOnFire, 0);
    wr16(SongRequest, 0);
    BankFreeUnused();
    MapPackFreeStale();
    FadeOut();
    ScreenClear();
    wr16(FadeDark, 0);
    PaletteRefresh();
    if (rd8(Vars + 0x3520))
        Untranslated("PlayGame picture 5", 0x4626);
    if (!rd8(DemoMode)) /* $4D00 */
        Untranslated("GameOverScreen", 0x4D06);
}

/* $44AE..: the high scores, then attract and game, forever. */
void GameFlowMain(void)
{
    HiScoreInit();
    for (;;) {
        wr8(JoinBlocked, 0);
        Attract();
        PlayGame();
        Untranslated("GameOver", 0xC93A);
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
        if (rd8(AttractAbort) || rd8(Vars + 0x3520))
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
