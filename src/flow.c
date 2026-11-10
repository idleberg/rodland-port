#include "core.h"

/* TaskGameFlow from where master1's frame 0 has it, the title screen's text
   and fade, TaskCodeSum and TaskPlayer's wait to join. */


/* $4C6C: the rest of TitleScreen ($4C5C), after its ScreenClear. */
static void TitleScreenText(void)
{
    wr16(Vars + 0x18AA, 0); /* no delay between characters */
    wr32(Vars + 0x18B8, 0x4C86);
    PrintString(0x4CC6);
    FadeIn();
}

/* $4484..: the banks every screen needs, then the high scores. */
static void GameFlowLoad(void)
{
    static const uint16_t banks[] = {0, 1, 0x11, 0x12, 0x1A};
    for (size_t i = 0; i < sizeof banks / sizeof *banks; i++)
        BankRef(banks[i]);
    BankFreeUnused();
    BankLoadPending();
    ScreenClear();
    Untranslated("HiScoreInit", 0xC7B8);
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
    Untranslated("HiScoreInit", 0xC7B8);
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

/* $B248..: each tick until $3524(a6) is clear and fire is pressed (or a
   demo runs), then joins. */
static void TaskPlayerWait(void)
{
    for (;;) {
        if (!rd8(Vars + 0x3524)) {
            uint32_t p = rd32(CurrentTask + 0x116);
            if (rd8(DemoMode) || PlayerReadInput(p) & 0x80)
                Untranslated("TaskPlayer join", 0xB260);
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
