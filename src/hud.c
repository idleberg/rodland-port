#include "core.h"

/* TaskHud ($AED0) and its six draws. Every draw masks VERTB (IntsOffNest)
   and most switch to the second font for its length. */

#define HUD_COLOURS 0xC55Au

/* The draws that use the second font save and restore its flag. */
static uint8_t FontAltOn(void)
{
    uint8_t was = rd8(FontAlt);
    wr8(FontAlt, 0xFF);
    return was;
}

/* $AF04: level number, or DEMO */
static void HudDrawLevel(void)
{
    IntsOff();
    uint8_t font = FontAltOn();
    wr32(TextColours, HUD_COLOURS);
    wr16(TextCol, 2);
    wr16(TextRow, 2);
    if (rd8(DemoMode))
        TextPrint(0xAF74);
    else if (rd16(LevelIndex) >= 0x28)
        TextPrint(0xAF7B);
    else
        TextNumber((uint32_t)(int32_t)(int16_t)(rd16(LevelIndex) + 1), 5);
    wr8(FontAlt, font);
    IntsOn();
}

/* $AF8C: 6-digit score, or RECORD while recording a demo */
static void HudDrawScore(uint32_t p)
{
    IntsOff();
    uint8_t font = FontAltOn();
    wr32(TextColours, HUD_COLOURS);
    wr16(TextCol, 1); /* bit 0: lead with a space */
    wr16(TextRow, (uint16_t)(rd16(p + P_HUD_ROW) + 2));
    if (rd8(p + P_RECORDING)) {
        wr16(TextCol, 0);
        TextPrint(0xAFF0);
    } else if (!rd8(DemoMode)) {
        TextNumber(rd32(p + P_SCORE), 6);
    }
    wr8(FontAlt, font);
    IntsOn();
}

/* $AF82 */
static void HudDrawScores(void)
{
    HudDrawScore(Player1);
    HudSplit(0xAF88);
    HudDrawScore(Player2);
}

/* $B002: one life character per life, at most 6, in the player's colours */
static void HudDrawLivesOne(uint32_t p)
{
    IntsOff();
    if (!rd8(DemoMode) && !rd8(p + P_OUT)) {
        uint16_t n = rd16(p + P_LIVES);
        if (n > 6)
            n = 6;
        wr32(TextBuf, 0x20202020u);
        wr32(TextBuf + 4, 0x20202020u);
        uint32_t at = TextBuf + 7;
        wr8(at, 0);
        uint8_t c = (uint8_t)rd16(p + P_LIFE_CHAR);
        while (n--)
            wr8(--at, c);
        wr32(TextColours, rd32(p + P_LIFE_COLOURS));
        wr16(TextCol, 0);
        wr16(TextRow, (uint16_t)(rd16(p + P_HUD_ROW) + 4));
        TextPrint(TextBuf);
    }
    IntsOn();
}

/* $AFF8 */
static void HudDrawLives(void)
{
    HudDrawLivesOne(Player1);
    HudSplit(0xAFFE);
    HudDrawLivesOne(Player2);
}

/* $B07A: the collected letters of EXTRA ($B0EA) */
static void HudDrawExtra(uint32_t p)
{
    IntsOff();
    if (!rd8(DemoMode)) {
        uint8_t font = FontAltOn();
        uint32_t to = TextBuf, word = 0xB0EA;
        uint8_t got = rd8(p + P_EXTRA);
        for (int i = 0; i < 5; i++, word++) {
            int bit = got & 1;
            got = (uint8_t)(got >> 1 | got << 7);
            wr8(to++, bit ? rd8(word) : ' ');
        }
        wr8(to, 0);
        wr32(TextColours, HUD_COLOURS);
        wr16(TextCol, 2);
        wr16(TextRow, (uint16_t)(rd16(p + P_HUD_ROW) + 6));
        TextPrint(TextBuf);
        wr8(FontAlt, font);
    }
    IntsOn();
}

/* $B070 */
static void HudDrawExtras(void)
{
    HudDrawExtra(Player1);
    HudSplit(0xB076);
    HudDrawExtra(Player2);
}

/* $B0F0: PAUSED, or blanks */
static void HudDrawPaused(void)
{
    IntsOff();
    uint8_t font = FontAltOn();
    wr32(TextColours, HUD_COLOURS);
    wr16(TextCol, 0);
    wr16(TextRow, 0x1A);
    TextPrint(rd8(Paused) ? 0xB13C : 0xB144);
    wr8(FontAlt, font);
    IntsOn();
}

/* $B14C: # while the Help cheat is on */
static void HudDrawCheat(void)
{
    IntsOff();
    uint8_t font = FontAltOn();
    wr32(TextColours, HUD_COLOURS);
    wr16(TextCol, 0);
    wr16(TextRow, 2);
    TextPrint(rd8(Vars + 0x1888) ? 0xB198 : 0xB19B);
    wr8(FontAlt, font);
    IntsOn();
}

/* The loop from step at on: a Yield before each draw, never a wait. Each
   yield names its bsr Yield's address (YieldHud, ADR 0012). */
static void HudLoop(int at)
{
    for (;; at = 0) {
        switch (at) {
        case 0: YieldHud(0xAED0); /* fall through */
        case 1: HudDrawLevel(); /* fall through */
        case 2: YieldHud(0xAED6); /* fall through */
        case 3: HudDrawLives(); /* fall through */
        case 4: YieldHud(0xAEDE); /* fall through */
        case 5: HudDrawScores(); /* fall through */
        case 6: YieldHud(0xAEE6); /* fall through */
        case 7: HudDrawExtras(); /* fall through */
        case 8: YieldHud(0xAEEE); /* fall through */
        case 9: HudDrawPaused(); /* fall through */
        case 10: YieldHud(0xAEF6); /* fall through */
        case 11: HudDrawCheat(); /* fall through */
        default: YieldHud(0xAEFE);
        }
    }
}

/* $AED0 */
void TaskHud(void) { HudLoop(0); }

/* Returns into the loop: after each Yield, and after each draw ($AED6,
   $AEDE, ...), where a dump taken mid-draw leaves the stale sp of the Yield
   before it. */
void TaskHudResume(uint32_t sp)
{
    static const uint32_t at[][2] = {{0xAED4, 1}, {0xAED6, 2}, {0xAEDA, 3}, {0xAEDE, 4}, {0xAEE2, 5},
                                     {0xAEE6, 6}, {0xAEEA, 7}, {0xAEEE, 8}, {0xAEF2, 9}, {0xAEF6, 10},
                                     {0xAEFA, 11}, {0xAEFE, 12}, {0xAF02, 0}};
    for (size_t i = 0; i < sizeof at / sizeof *at; i++)
        if (at[i][0] == rd32(sp))
            HudLoop((int)at[i][1]);
}
