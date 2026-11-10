#include "core.h"

/* TaskGameFlow from where master1's frame 0 has it: the title screen, the
   high scores, the attract loop, PlayGame and a level's start up to InGame;
   TaskCodeSum and TaskPlayer's wait to join. Branches master1 never takes
   stop as untranslated. */

#define HiScores (Vars + 0x34C8) /* list head: +0 next, +4 prev */
#define Picture (Vars + 0x34E0)  /* PictureLoad's block, 0 if none */
#define TitlePicture (Vars + 0x34EC)

/* $4C6C: the rest of TitleScreen ($4C5C), after its ScreenClear. */
static void TitleScreenText(void)
{
    wr16(Vars + 0x18AA, 0); /* no delay between characters */
    wr32(Vars + 0x18B8, 0x4C86);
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
    wr32(Vars + 0x34D2, buf);
    if (!DiskRead(0x6DF, 1, 0x8000, buf))
        for (uint32_t e = rd32(HiScores); e != HiScores; e = rd32(e), buf += 16)
            for (uint32_t i = 0; i < 16; i += 4)
                wr32(e + 8 + i, rd32(buf + i));
    FreeMem(rd32(Vars + 0x34D2), 0x200);
}

/* $C7B8: ten entries, 100000 down to 10000, then the disk's. */
void HiScoreInit(void)
{
    wr32(HiScores, HiScores);
    wr32(HiScores + 4, HiScores);
    for (uint16_t n = 10; n; n--)
        wr32(HiScoreNew() + 0x12, n * 10000u);
    if (rd8(Vars + 0x1886))
        Untranslated("HiScoreSave", 0xC872);
    HiScoreLoad();
}

/* $C824: the high score table, unless a player is in. */
static void HiScoreShow(void)
{
    if (!AnyPlayerActive())
        Untranslated("HiScoreShow", 0xC82A);
}

/* $D29E: pack 37, kept at TitlePicture. */
static void TitlePictureLoad(void)
{
    uint16_t sector, count;
    uint32_t size = PackLookup(0x25, &sector, &count);
    wr32(Vars + 0x34E8, size + 0x110);
    uint32_t pic = AllocMemWait(size + 0x110);
    wr32(TitlePicture, pic);
    DiskReadRetry(sector, count, 0, pic);
    DiskMotorOff();
    Unpack(rd32(TitlePicture));
}

/* $D2D0 */
static void TitlePictureFree(void) { FreeMem(rd32(TitlePicture), rd32(Vars + 0x34E8)); }

/* $D338: the title's text, drawn straight into the screen. */
static void TitleText(void)
{
    wr16(Vars + 0x18AA, 0);
    TextToScreen();
    wr32(Vars + 0x18B8, 0xD350);
    PrintString(0xD370);
}

/* $D2DC: the title picture with its text, for $1F4 ticks or until cut
   short, colour cycling meanwhile. */
static void AttractTitle(void)
{
    if (AnyPlayerActive())
        return;
    wr16(Vars + 0x18AA, 0);
    TextToLists();
    ScreenClear();
    BlitQueueWait();
    PaletteSet(0xD400);
    CopperWrite(0xDB72);
    PictureBlit(0, 0x100, 0xE0, 0x1C00, rd32(TitlePicture), TitleText);
    wr16(Vars + 0x34F8, 0);
    WaitTicksAbortable(0x1F4);
    wr8(Vars + 0x34F8, 0xFF);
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
    wr32(Vars + 0x34D6, entry);
    if (rd8(Vars + 0x351D) ? FireEdge() : AnyPlayerActive())
        return;
    uint16_t sector, count;
    uint32_t size = PackLookup(rd16(entry), &sector, &count);
    wr32(Vars + 0x34DC, size + 0x110);
    wr32(Picture, AllocMemWait(size + 0x110));
    DiskReadRetry(sector, count, 0, rd32(Picture));
    DiskMotorOff();
    Unpack(rd32(Picture));
}

/* $D4AC */
static void PictureFree(void) { FreeMem(rd32(Picture), rd32(Vars + 0x34DC)); }

/* $D564: the next $C0 x $60 picture of the strip at $34E4(a6). */
static void PictureShowImage(void) { PictureBlit(0x224, 0xC0, 0x60, 0x900, rd32(Vars + 0x34E4), NULL); }

/* $D57E: page n's text from table, fire cutting it short, in the first font. */
static void PictureShowText(uint16_t n, uint32_t table)
{
    wr32(Vars + 0x18B8, 0xD59E);
    uint32_t s = rd32(table + (uint32_t)(int16_t)(uint16_t)(n << 2));
    wr8(Vars + 0x3523, 0xFF);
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
    wr8(Vars + 0x351C, 0);
    wr16(Vars + 0x18AA, 4);
    TextToLists();
    wr32(Vars + 0x34E4, rd32(Picture));
    uint32_t entry = rd32(Vars + 0x34D6);
    uint16_t images = rd16(entry + 4);
    for (uint16_t page = 0;;) {
        wr8(FireReleased, rd8(entry + 6));
        if (rd8(Vars + 0x351D) ? FireEdge() : AttractAbortCheck())
            break;
        ScreenClear();
        PaletteSet(rd32(rd32(entry + 0xC) + (uint32_t)(int16_t)(uint16_t)(page << 2)));
        CopperWrite(0xDBBC);
        int image = images & 1;
        images >>= 1;
        if (image) {
            PictureShowImage();
            wr32(Vars + 0x34E4, rd32(Vars + 0x34E4) + 0x2400);
        }
        PictureShowText(page, rd32(entry + 8));
        if (!rd8(Vars + 0x351C))
            WaitTicksAbortable(50); /* $49F0 */
        if (++page >= rd16(entry + 2))
            break;
    }
    ScreenClear();
    CopperClear(0xDBBC);
}

/* $4536 */
static void RunDemo(void)
{
    if (!AnyPlayerActive())
        Untranslated("RunDemo", 0x453C);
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
        wr16(Vars + 0x397C, 0);
        if (!rd16(Vars + 0x3530))
            wr16(Vars + 0x397C, 4);
        AttractTitle();
        PictureLoad(0);
        HiScoreShow();
        PictureShow();
        PictureFree();
        wr16(Vars + 0x397C, 0);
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
    wr16(Vars + 0x3508, 0);
    PaletteRefresh();
    PictureShow();
    PictureFree();
}

/* $49A2: the song for the level's tens. */
static void LevelSong(void) { wr16(Vars + 0x397E, rd16(0x49B4 + (uint32_t)(rd16(Vars + 0x352C) / 10) * 2)); }

/* $47EA: refs the level record's two banks. */
static void LevelBanksRef(uint32_t rec)
{
    BankRef(rd8(rec + 0x10));
    BankRef(rd8(rec + 0x11));
}

/* $481E: one level, from loading it to InGame. */
void LevelPlay(void)
{
    if (!AnyPlayerActive())
        return;
    LoadingScreen();
    LevelBanksRef(LevelRecordSet());
    uint16_t level = rd16(Vars + 0x352C), first;
    MapPackRequest(LevelMapPack(level, &first));
    wr16(Vars + 0x156A, first);
    static const uint16_t banks[] = {0x14, 0xF, 0x15, 0x13, 0x10};
    for (size_t i = 0; i < sizeof banks / sizeof *banks; i++)
        BankRef(banks[i]);
    BankFreeUnused();
    MapPackFreeStale();
    BankLoadPending();
    MapPackLoadPending();
    DiskMotorOff();
    BankMirror(0x14);
    BankMirror(0xF);
    wr32(Vars + 0x15DA, rd32(Vars + 0x1574) + (uint16_t)(level - rd16(Vars + 0x156A)) * 0xE0u);
    wr16(Vars + 0x1414, (uint16_t)(rd16(Vars + 0x1414) + 1));
    WaitFrame();
    WaitFrame();
    wr8(Vars + 0x3521, 0);
    wr8(Vars + 0x3522, 0);
    MapDraw();
    LevelSetup();
    wr16(Vars + 0x1884, 0);
    wr32(Vars + 0x189E, 0);
    SpawnTaskVbl(0, 0x116, TaskLevelEnd);
    SpawnTaskVbl(0, 0x116, TaskHurry);
    if (!rd8(Vars + 0x3526))
        Untranslated("LevelPlay without a fade", 0x490A);
    FadeOut();
    PaletteSet(rd32(Vars + 0x157C));
    QueueClearBoth();
    FadeIn();
    wr16(Vars + 0x1882, 0);
    wr8(InGame, 0xFF);
    wr8(Vars + 0x34FA, 0xFF);
    if (!rd8(DemoMode)) {
        LevelSong();
        wr16(Vars + 0x397C, rd16(Vars + 0x397E));
    }
    do
        Yield();
    while (AnyPlayerActive() && !rd8(Vars + 0x3521));
    Untranslated("LevelPlay end", 0x4950);
}

/* $45A2: levels from 0 until the players are out. */
static void PlayGame(void)
{
    wr16(Vars + 0x352C, 0);
    if (rd8(DemoMode))
        Untranslated("PlayGame demo", 0x45AC);
    wr16(Vars + 0x352E, 0);
    wr8(Vars + 0x3520, 0);
    wr8(Vars + 0x351D, 0xFF);
    while (FireEdge()) /* $4AD6 */
        WaitFrame();
    if (!rd8(DemoMode))
        PictureScreen(1);
    LevelPlay();
    Untranslated("PlayGame", 0x45D8);
}

/* $44AE..: the high scores, then attract and game, forever. */
void GameFlowMain(void)
{
    HiScoreInit();
    for (;;) {
        wr8(Vars + 0x3524, 0);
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
    for (size_t i = 0; i < sizeof banks / sizeof *banks; i++)
        BankRef(banks[i]);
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

/* $B38C: the port byte, or the demo stream's (untranslated). */
static uint16_t PlayerReadInput(uint32_t p)
{
    uint16_t in = rd16(rd32(p + 0x16));
    if (rd8(p + 0xB))
        Untranslated("PlayerReadInput playback", 0xB3A0);
    if (rd8(p + 0xC))
        Untranslated("PlayerReadInput record", 0xB3BC);
    return in;
}

/* $B2BC: one life, from the level's start. */
static void PlayerLife(void)
{
    do {
        WaitFrame();
        if (!rd8(Vars + 0x351D))
            Untranslated("PlayerLife out of a level", 0xB33A);
    } while (!rd8(InGame) || rd8(Vars + 0x3521));
    Untranslated("PlayerLife", 0xB2D4);
}

/* $B266: 3 lives and no score, then lives until they run out. */
static void PlayerGame(void)
{
    uint32_t p = rd32(CurrentTask + 0x116);
    wr8(p + 3, 0xFF);
    wr16(p + 0x44, 3);
    wr32(p + 0x28, 0);
    wr32(p + 0x2C, 0);
    wr8(p + 0xA, 0);
    do
        WaitFrame();
    while (!rd8(Vars + 0x351D));
    p = rd32(CurrentTask + 0x116);
    wr16(p + 0x44, (uint16_t)(rd16(p + 0x44) - 1));
    if (rd16(p + 0x44) & 0x8000)
        Untranslated("PlayerGame no lives", 0xB294);
    wr8(p + 3, 0);
    PlayerLife();
}

/* $B248..: each tick until $3524(a6) is clear and fire is pressed (or a
   demo runs), then joins: active until its game is over. */
static void TaskPlayerWait(void)
{
    for (;;) {
        if (!rd8(Vars + 0x3524)) {
            uint32_t p = rd32(CurrentTask + 0x116);
            if (rd8(DemoMode) || PlayerReadInput(p) & 0x80) {
                wr8(p, 0xFF);
                PlayerGame();
                wr8(rd32(CurrentTask + 0x116), 0);
            }
        }
        WaitFrame();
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
