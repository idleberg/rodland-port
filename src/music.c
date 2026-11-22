#include "core.h"

/* The music driver (ADR 0007), as far as master1 has run it: song changes,
   the tempo loop, notes on the channels the voices win, and the commands
   master1's songs use. Vibrato and the other commands stop as
   untranslated. */

#define SongCurrent (Vars + 0x397A)
#define MusicVolume (Vars + 0x3980)
#define MusicTempoAcc (Vars + 0x366E)
#define MusicTempo (Vars + 0x3670)
#define Voices (Vars + 0x3672) /* 4 x $C2 */
#define VOICE_LEN 0xC2u
#define SONG_TABLE 0xF518u
#define INSTRUMENTS 0x115E8u
#define COMMANDS 0x11424u

/* voice fields */
#define V_ON 0x0
#define V_WAIT 0x8
#define V_TRACK 0xA

/* $F5F6 */
static void VoiceInit(uint32_t v, uint32_t track, uint16_t side, uint16_t id)
{
    wr8(v, 0xFF);
    wr8(v + 1, 0);
    wr8(v + 2, 0);
    wr8(v + 5, 0);
    wr16(v + V_WAIT, 1);
    wr32(v + V_TRACK, track);
    wr16(v + 0x94, 0x100);
    wr16(v + 0x98, 0x40);
    wr16(v + 0x9A, 0x32);
    wr16(v + 0x9C, id);
    wr16(v + 0x9E, side);
    wr16(v + 0xA0, 6);
    wr16(v + 0xA2, 0x40);
    wr16(v + 0xA4, 4);
    wr16(v + 0xA6, 1);
    wr16(v + 0xA8, 0x100);
    wr16(v + 0xAA, 1);
    wr16(v + 0xAC, 0);
    wr16(v + 0xAE, 1);
    wr16(v + 0xB0, 8);
    wr16(v + 0x96, 0);
    wr32(v + 0x10, v + 0x94);
    wr16(v + 0xE, 0x80);
    wr32(v + 0xBA, rd32(INSTRUMENTS));
}

/* $F5B8: voices 0/1 left, 2/3 right */
static void MusicInitVoices(const uint32_t track[4])
{
    static const uint16_t side[4] = {2, 2, 3, 3};
    wr16(MusicTempoAcc, 1);
    wr16(MusicTempo, 0xC);
    for (uint16_t i = 0; i < 4; i++)
        VoiceInit(Voices + i * VOICE_LEN, track[i], side[i], (uint16_t)(i + 1));
}

/* $F4E4 */
static void MusicSetSong(uint16_t song)
{
    if (song == rd16(SongCurrent))
        return;
    wr16(SongCurrent, song);
    uint32_t at = SONG_TABLE + (uint32_t)(uint16_t)(song << 4), track[4];
    for (int i = 0; i < 4; i++)
        track[i] = rd32(at + 4 * (uint32_t)i);
    IntsOff();
    MusicInitVoices(track);
    IntsOn();
}

/* A channel record, $3636(a6) + n * $E: +0 owner, +2 priority, +4 its
   INTREQ bit, +6 its DMACON bit, +$A its registers. Voices: +$94 note (high
   byte) and +$96 transpose (high byte), +$98 volume, +$9A priority, +$9C
   owner, +$9E side, +$B6 the channel, +$BA instrument, +$BE its zone. */
#define V_CHANNEL 0xB6
#define Channel(n) (Vars + 0x3636 + (n) * 0xEu)

/* A word write to channel register base + off, as the original's (a4). */
static void ChannelReg(uint32_t base, uint16_t off, uint16_t value)
{
    CustomWrite((uint16_t)(base - 0xDFF000u + off), value);
}

/* $E84C */
static void ChannelStop(uint32_t ch)
{
    ChannelReg(rd32(ch + 0xA), 8, 0);
    CustomWrite(DMACON, rd16(ch + 6));
    wr16(ch + 2, 0);
    wr16(ch, 0);
}

/* $E80C: each channel's bits and registers, then stopped. Also each
   channel's audio interrupt off. */
void AudioInit(void)
{
    for (uint16_t n = 0, bit = 1; n < 4; n++, bit = (uint16_t)(bit * 2)) {
        uint32_t ch = Channel(n);
        wr16(ch + 6, bit);
        wr16(ch + 8, bit | 0x8000);
        wr16(ch + 4, (uint16_t)(bit << 7));
        wr32(ch + 0xA, 0xDFF0A0u + n * 0x10u);
        ChannelStop(ch);
    }
}

/* $E892: the lower-priority channel of the pair, if prio is at least its. */
static uint32_t ChannelTake(uint32_t a, uint32_t b, uint16_t prio, uint16_t owner)
{
    if (rd16(a + 2) > rd16(b + 2))
        a = b;
    if (prio < rd16(a + 2))
        return 0;
    uint32_t regs = rd32(a + 0xA);
    ChannelReg(regs, 8, 0);
    CustomWrite(DMACON, rd16(a + 6));
    ChannelReg(regs, 6, 1);
    /* then INTREQ = +4: an ack, a no-op seam like IntsOff's INTENA */
    wr16(a + 2, prio);
    wr16(a, owner);
    return a;
}

/* $E866: side 0 left, 1 right, 2 left then right, 3 right then left. */
static uint32_t ChannelAlloc(uint16_t prio, uint16_t owner, uint16_t side)
{
#define LEFT ChannelTake(Channel(0), Channel(3), prio, owner)
#define RIGHT ChannelTake(Channel(1), Channel(2), prio, owner)
    uint32_t ch;
    switch (side) {
    case 0: return LEFT;
    case 1: return RIGHT;
    case 2: return (ch = LEFT) != 0 ? ch : RIGHT;
    default: return (ch = RIGHT) != 0 ? ch : LEFT;
    }
#undef LEFT
#undef RIGHT
}

/* The voice's channel, if it still owns it. */
static uint32_t VoiceChannel(uint32_t v)
{
    uint32_t ch = rd32(v + V_CHANNEL);
    return ch && rd16(v + 0x9C) == rd16(ch) ? ch : 0;
}

/* $1155A: command $82, end of track */
static void MusicCmdEnd(uint32_t v)
{
    wr8(v + V_ON, 0);
    uint32_t ch = VoiceChannel(v);
    if (ch) {
        ChannelStop(ch);
        wr32(v + V_CHANNEL, 0);
    }
}

/* $11524: command $80, a loop of arg passes from here, on the voice's own
   stack at +$10 ($4C4D, count, return). Full, it ends the track. */
static void MusicCmdLoop(uint32_t v, uint8_t arg, uint32_t at)
{
    uint16_t room = (uint16_t)(rd16(v + 0xE) - 8);
    wr16(v + 0xE, room);
    if (room & 0x8000) {
        MusicCmdEnd(v);
        return;
    }
    uint32_t sp = rd32(v + 0x10) - 8;
    wr32(v + 0x10, sp);
    wr16(sp, 0x4C4D);
    wr16(sp + 2, arg);
    wr32(sp + 4, at);
}

/* $1153C: command $81, the end of the innermost loop: back to its start
   while passes are left, else off the stack. No loop open ends the track.
   Returns where the track carries on. */
static uint32_t MusicCmdLoopEnd(uint32_t v, uint32_t at)
{
    uint32_t sp = rd32(v + 0x10);
    if (rd16(sp) != 0x4C4D) {
        MusicCmdEnd(v);
        return at;
    }
    uint16_t n = (uint16_t)(rd16(sp + 2) - 1);
    wr16(sp + 2, n);
    if (n)
        return rd32(sp + 4);
    wr32(v + 0x10, sp + 8);
    wr16(v + 0xE, (uint16_t)(rd16(v + 0xE) + 8));
    return at;
}

/* $10EC2: lets go of the last note's channel, then takes one for the new
   note (0 is a rest) and starts its instrument zone's sample. */
static void VoiceNoteOn(uint32_t v)
{
    uint32_t ch = VoiceChannel(v);
    if (ch) {
        ChannelStop(ch);
        wr32(v + V_CHANNEL, 0);
    }
    if (!rd16(v + 0x94))
        return;
    ch = ChannelAlloc(rd16(v + 0x9A), rd16(v + 0x9C), rd16(v + 0x9E));
    wr32(v + V_CHANNEL, ch);
    if (!ch)
        return;
    uint16_t pitch = (uint16_t)(rd16(v + 0x94) + rd16(v + 0x96));
    uint32_t zone = rd32(v + 0xBA);
    while (pitch < rd16(zone + 8))
        zone = rd32(zone + 0xC);
    wr32(v + 0xBE, zone);
    uint32_t regs = rd32(ch + 0xA);
    ChannelReg(regs, 0, (uint16_t)(rd32(zone) >> 16));
    ChannelReg(regs, 2, (uint16_t)rd32(zone));
    ChannelReg(regs, 4, rd16(zone + 4));
    wr8(v + 6, 0);
    wr16(v + 0xA6, rd16(v + 0xA0));
    wr16(v + 0xA8, rd16(v + 0xA2));
    wr16(v + 0xAA, (uint16_t)((int16_t)rd16(v + 0xA4) >> 1));
    wr16(v + 0xAC, 0);
    uint16_t sh = rd16(v + 0xAE) & 63;
    wr16(v + 0xB2, sh < 16 ? (uint16_t)(rd16(v + V_WAIT) >> sh) : 0);
    wr16(v + 0xB4, 0);
}

/* $10E8C */
static void VoiceSequence(uint32_t v)
{
    uint16_t wait = (uint16_t)(rd16(v + V_WAIT) - 1);
    wr16(v + V_WAIT, wait);
    if (wait)
        return;
    uint32_t a3 = rd32(v + V_TRACK);
    while (rd8(v + V_ON)) {
        uint8_t cmd = rd8(a3++);
        if (cmd < 0x80) {
            wr8(v + 0x94, cmd);
            wr8(v + V_WAIT + 1, rd8(a3++));
            wr32(v + V_TRACK, a3);
            VoiceNoteOn(v);
            return;
        }
        uint32_t fn = rd32(COMMANDS + (uint8_t)(cmd * 4));
        uint8_t arg = rd8(a3++);
        switch (fn) {
        case 0x11524: MusicCmdLoop(v, arg, a3); break;
        case 0x1153C: a3 = MusicCmdLoopEnd(v, a3); break;
        case 0x1155A: MusicCmdEnd(v); break;
        case 0x11576: case 0x1157C: case 0x11582: case 0x11588: case 0x1158E:
            wr8(v + 1 + (fn - 0x11576) / 6, arg ? 0xFF : 0); /* +1..+5: sne, Z from the argument's move.b */
            break;
        case 0x11594: case 0x1159A: case 0x115A0: case 0x115A6: case 0x115AC: case 0x115B2: case 0x115B8:
            wr16(v + 0x98 + (fn - 0x11594) / 3, arg); /* +$98..+$A4, a word each, 6 bytes of code each */
            break;
        case 0x115BE: wr16(v + 0xAE, arg); break;
        case 0x115C4: wr16(v + 0xB0, arg); break;
        case 0x115CA: wr8(v + 0x96, arg); break; /* the transpose, into the high byte */
        case 0x115D0: wr16(MusicTempo, arg); break;
        case 0x115D6: wr32(v + 0xBA, rd32(INSTRUMENTS + (uint32_t)(uint16_t)(arg * 4))); break;
        default: Untranslated("music command", fn);
        }
    }
}

/* $10F4C: the period from the note, the volume with its release, scaled by
   MusicVolume; the sample's loop once the first frame has played. */
static void VoiceUpdate(uint32_t v)
{
    if (!rd8(v + V_ON))
        return;
    uint32_t ch = VoiceChannel(v);
    if (!ch)
        return;
    uint32_t regs = rd32(ch + 0xA), zone = rd32(v + 0xBE);
    uint16_t p = (uint16_t)(rd16(v + 0x94) + rd16(v + 0x96) + rd16(zone + 0xA));
    if (rd8(v + 1)) { /* $10F80: vibrato, after a delay at +$A6: +$A8 a step into +$AC, turned every +$A4 steps */
        if (rd16(v + 0xA6)) {
            wr16(v + 0xA6, (uint16_t)(rd16(v + 0xA6) - 1));
        } else {
            wr16(v + 0xAA, (uint16_t)(rd16(v + 0xAA) - 1));
            if (!rd16(v + 0xAA)) {
                wr16(v + 0xAA, rd16(v + 0xA4));
                wr16(v + 0xA8, (uint16_t)-rd16(v + 0xA8));
            }
            wr16(v + 0xAC, (uint16_t)(rd16(v + 0xAC) + rd16(v + 0xA8)));
            p = (uint16_t)(p + rd16(v + 0xAC));
        }
    }
    p = (uint16_t)(p + 0x300 + 8 - 0x6000);
    uint16_t octave = 0;
    while (p & 0x8000) {
        octave++;
        p = (uint16_t)(p + 0xC00);
    }
    ChannelReg(regs, 6, (uint16_t)(rd16(0x11024 + (uint32_t)(uint16_t)((p >> 4) * 2)) << octave));
    uint16_t vol = rd16(v + 0x98);
    if (rd16(v + V_WAIT) <= rd16(v + 0xB2)) {
        wr16(v + 0xB4, (uint16_t)(rd16(v + 0xB4) + rd16(v + 0xB0)));
        vol = (uint16_t)(vol - rd16(v + 0xB4));
        if (vol & 0x8000)
            vol = 0;
    }
    ChannelReg(regs, 8, (uint16_t)((uint16_t)(vol * rd16(MusicVolume)) >> 8));
    if (rd8(v + 6)) {
        uint16_t loop = rd16(zone + 6);
        uint32_t at = rd32(zone) + sext16((uint16_t)((rd16(zone + 4) - loop) * 2));
        ChannelReg(regs, 4, loop);
        ChannelReg(regs, 0, (uint16_t)(at >> 16));
        ChannelReg(regs, 2, (uint16_t)at);
    } else {
        CustomWrite(DMACON, rd16(ch + 8));
        wr8(v + 6, 0xFF);
    }
}

/* $10E6C */
static void MusicStep(void)
{
    for (uint32_t i = 0; i < 4; i++) {
        VoiceSequence(Voices + i * VOICE_LEN);
        VoiceUpdate(Voices + i * VOICE_LEN);
    }
}

/* $10E56: one step per 12 counts of tempo. */
static void MusicTick(void)
{
    uint16_t acc = (uint16_t)(rd16(MusicTempoAcc) - rd16(MusicTempo));
    wr16(MusicTempoAcc, acc);
    while (acc & 0x8000) {
        MusicStep();
        acc = (uint16_t)(rd16(MusicTempoAcc) + 0xC);
        wr16(MusicTempoAcc, acc);
    }
}

/* $F486: from the top of the loop. MusicOff silences songs 1-4 and 8; a
   new SongRequest fades the current song out by 2 a frame first. */
static void TaskMusicLoop(void)
{
    for (;;) {
        uint16_t req = rd16(SongRequest);
        if (rd8(MusicOff) && (req == 1 || req == 2 || req == 3 || req == 4 || req == 8)) {
            wr16(MusicVolume, 0);
            wr16(SongCurrent, 0);
        } else {
            uint16_t cur = rd16(SongCurrent);
            int switch_now = cur != req && !cur;
            if (cur != req && cur) {
                uint16_t vol = rd16(MusicVolume);
                wr16(MusicVolume, (uint16_t)(vol - 2));
                switch_now = vol < 2; /* subq.w #2; bcc */
            }
            if (cur == req || switch_now) {
                if (switch_now)
                    MusicSetSong(req);
                wr16(MusicVolume, 0x64);
            }
        }
        Yield();
        MusicTick();
    }
}

/* $F45A, prio 0: first adds a checksum of its own code to BankPtrs[0]. */
void TaskMusic(void)
{
    wr16(MusicVolume, 0x64);
    wr16(SongCurrent, 0xFFFF);
    MusicSetSong(0);
    uint32_t at = (uint32_t)(int16_t)rd16(0xF456);
    uint16_t sum = 0;
    for (uint32_t n = (uint32_t)(uint16_t)(rd16(0xF458) + 8) + 1; n--; at += 2)
        sum = (uint16_t)((uint16_t)(sum << 1 | sum >> 15) + rd16(at));
    wr32(BankPtrs, rd32(BankPtrs) + (uint32_t)(int32_t)(int16_t)sum);
    TaskMusicLoop();
}

/* $F4DE, after the loop's Yield */
void TaskMusicResume(uint32_t sp)
{
    (void)sp;
    MusicTick();
    TaskMusicLoop();
}

/* Sound effects: a VBL task per effect, its channel at +$116 and watching
   the channel's owner word, so a stolen channel ends it. a4 in the original
   is the channel's registers. */
#define SfxSerial (Vars + 0x3634)

static uint32_t SfxChannel(void) { return rd32(CurrentTask + 0x116); }

/* $DCB6: the channel's been taken: end at once. */
static void SfxCheck(void)
{
    if (ObjectExpired())
        TaskExit();
}

/* $DCB2 */
static void SfxWaitFrame(void)
{
    Yield();
    SfxCheck();
}

/* $DCCC */
static void SfxEnd(void)
{
    ChannelStop(SfxChannel());
    TaskExit();
}

static void SfxReg(uint16_t off, uint16_t v) { ChannelReg(rd32(SfxChannel() + 0xA), off, v); }
static void SfxDma(void) { CustomWrite(DMACON, rd16(SfxChannel() + 8)); }

/* AUDxLC and AUDxLEN */
static void SfxStart(uint32_t sample, uint16_t len)
{
    SfxReg(0, (uint16_t)(sample >> 16));
    SfxReg(2, (uint16_t)sample);
    SfxReg(4, len);
}

/* $E276: 7 frames down $E29E's notes, periods from $E2B4. */
static void SfxSweep(void)
{
    for (uint16_t n = 7; n; n--) {
        uint16_t note = (uint16_t)(rd16(0xE29Eu + (7u - n) * 2) + 3);
        SfxReg(6, (uint16_t)(rd16(0xE2B4u + sext16((uint16_t)(note * 2))) * 2));
        SfxWaitFrame();
    }
}

/* $E24A: effect 2, a flower picked: the sweep loud, then quiet. */
static void TaskSfxFlower(void)
{
    SfxCheck();
    SfxStart(0xE2AC, 4);
    SfxDma();
    SfxReg(8, 0x40);
    SfxSweep();
    SfxReg(8, 0x10);
    SfxSweep();
    SfxEnd();
}

/* $E32C: effect 4, a ladder: 12 frames, the period falling. */
static void TaskSfxLadder(void)
{
    SfxCheck();
    SfxStart(0xE36A, 0x80);
    SfxReg(8, 0x40);
    SfxDma();
    for (uint16_t n = 0xC; n; n--) {
        SfxReg(6, (uint16_t)(0x7C + n * 0x20));
        SfxWaitFrame();
    }
    SfxEnd();
}

/* $DCD4: effect 0, the rod: 12 frames, the period falling. */
static void TaskSfxRod(void)
{
    SfxCheck();
    SfxStart(0xDD08, 0x100);
    SfxReg(8, 0x10);
    SfxDma();
    for (uint16_t n = 0xC; n; n--) {
        SfxReg(6, (uint16_t)((0x3C + n) << 2));
        SfxWaitFrame();
    }
    SfxEnd();
}

/* $DF08: effect 1, an enemy smashed but not out: 13 frames, the volume falling. */
static void TaskSfxSmash(void)
{
    SfxCheck();
    SfxStart(0xDF40, 0x185);
    SfxReg(6, 0x1DC);
    SfxDma();
    for (uint16_t n = 0xD; n; n--) {
        SfxReg(8, (uint16_t)(n << 3));
        SfxWaitFrame();
    }
    SfxEnd();
}

/* $E2E6: effect 3, a fall: 12 frames, the period rising. */
static void TaskSfxFall(void)
{
    SfxCheck();
    SfxStart(0xE2AC, 4);
    SfxDma();
    for (uint16_t n = 0xC; n; n--) {
        SfxReg(8, 0x10);
        SfxReg(6, (uint16_t)(0x140 + (uint16_t)(0xC - n) * 0x10));
        SfxWaitFrame();
    }
    SfxEnd();
}

/* $E2B4's period for a note */
static uint16_t SfxPeriod(uint16_t note) { return rd16(0xE2B4u + sext16((uint16_t)(note * 2))); }

/* $E498: five notes ($E4D2, up $B), each with its own sample start. */
static void SfxSmashRun(void)
{
    for (uint16_t n = 5; n; n--) {
        SfxReg(6, SfxPeriod((uint16_t)(rd16(0xE4D2u + (5u - n) * 2) + 0xB)));
        uint32_t lc = 0xE4DAu + n * 4u;
        SfxReg(0, (uint16_t)(lc >> 16));
        SfxReg(2, (uint16_t)lc);
        SfxWaitFrame();
    }
}

/* $E46A: effect 5, the last smash: the run twice loud, once quiet. */
static void TaskSfxLastSmash(void)
{
    SfxCheck();
    SfxStart(0xE4DC, 0x10);
    SfxDma();
    SfxReg(8, 0x40);
    SfxSmashRun();
    SfxSmashRun();
    SfxReg(8, 0x18);
    SfxSmashRun();
    SfxEnd();
}

/* $E50C: effect 6, a bonus out: seven notes from $E554. */
static void TaskSfxBonusOut(void)
{
    SfxCheck();
    SfxStart(0xE562, 8);
    SfxReg(8, 0x20);
    SfxDma();
    for (uint16_t n = 7; n; n--) {
        SfxReg(6, SfxPeriod(rd16(0xE554u + (7u - n) * 2)));
        SfxWaitFrame();
    }
    SfxEnd();
}

/* $E5F2: four notes from $E638 at volume vol, each 3 frames, losing a
   quarter of its volume a frame (+$11A; +$11C the start). */
static void SfxTakenRun(uint16_t vol)
{
    uint32_t me = CurrentTask;
    wr16(me + 0x11C, vol);
    for (uint16_t n = 4; n; n--) {
        wr16(me + 0x11A, rd16(me + 0x11C));
        SfxReg(6, SfxPeriod(rd16(0xE638u + (4u - n) * 2)));
        for (int i = 0; i < 3; i++) { /* $E626 */
            uint16_t v = rd16(me + 0x11A);
            SfxReg(8, v);
            wr16(me + 0x11A, (uint16_t)(v - (uint16_t)((int16_t)v >> 2)));
            SfxWaitFrame();
        }
    }
}

/* $E5CE: effect $A, a bonus taken: the notes loud, then quiet. */
static void TaskSfxBonusTaken(void)
{
    SfxCheck();
    SfxStart(0xE640, 4);
    SfxDma();
    SfxTakenRun(0x40);
    SfxTakenRun(0xC);
    SfxEnd();
}

/* $E59E: periods $C8, $190, $320 and $640, a frame each. */
static void SfxReboundRun(void)
{
    for (uint16_t p = 0xC8; p <= 0x640; p <<= 1) {
        SfxReg(6, p);
        SfxWaitFrame();
    }
}

/* $E572: effect $B, a path 4 ball off a wall: the run at volume $20, then
   at $C. */
static void TaskSfxRebound(void)
{
    SfxCheck();
    SfxStart(0xE5C6, 4);
    SfxDma();
    SfxReg(8, 0x20);
    SfxReboundRun();
    SfxReg(8, 0xC);
    SfxReboundRun();
    SfxEnd();
}

/* $E648: effect $C, a boss hit: the sample at $E69E, 27 frames, its
   volume falling by 3 from $51, its length rising, its period a sweep. */
static void TaskSfxBossHit(void)
{
    SfxCheck();
    SfxStart(0xE69E, 0x40);
    SfxDma();
    for (uint16_t n = 0x51; n; n -= 3) {
        uint16_t p = n & 0x10 ? (uint16_t)~n : n;
        SfxReg(6, (uint16_t)(((p & 0xF) << 5) + ((0x64 - n) << 4)));
        SfxReg(4, (uint16_t)((int16_t)(0x80 - n) >> 1));
        SfxReg(8, n);
        SfxWaitFrame();
    }
    SfxEnd();
}

/* $E762: effect 7, a bounce: the rod's sample, 8 frames, its volume and
   period falling. */
static void TaskSfxBounce(void)
{
    SfxCheck();
    SfxStart(0xDD08, 0x80);
    SfxDma();
    for (uint16_t n = 8; n; n--) {
        SfxReg(8, (uint16_t)(n << 3));
        SfxReg(6, (uint16_t)(n * 2 + 0xF0));
        SfxWaitFrame();
    }
    SfxEnd();
}

/* $E7A0: effect $D, a lift shot: the blast's sample, period $7D, 12 frames. */
static void TaskSfxLiftShot(void)
{
    SfxCheck();
    SfxStart(0x2360C, 0xEAC);
    SfxDma();
    SfxReg(8, 0x40);
    SfxReg(6, 0x7D);
    for (uint16_t n = 0xC; n; n--)
        SfxWaitFrame();
    SfxEnd();
}

/* $E7D6: effect 8, a blast: one sample at $2360C, 50 frames. */
static void TaskSfxBlast(void)
{
    SfxCheck();
    SfxStart(0x2360C, 0xEAC);
    SfxDma();
    SfxReg(8, 0x40);
    SfxReg(6, 0x1F4);
    for (uint16_t n = 0x32; n; n--)
        SfxWaitFrame();
    SfxEnd();
}

/* $DC38: effect n on the side of the screen the object is on, unless in a
   demo. $DC00 holds the entries. Returns the d0 it leaves ($6748 spawns at
   that priority). */
uint16_t PlaySfx(uint16_t n)
{
    if (rd8(DemoMode))
        return 0; /* d0 as the caller left it; no caller reads it in a demo */
    LeftD2Hi = 0; /* $DC42: moveq #2,d2, the side */
    uint16_t side = rd16(CurrentTask + OBJ_X) < 0x7F ? 2 : 3;
    if (n >= 0xE)
        return 0x64;
    static const TaskFn fx[0xE] = {[0] = TaskSfxRod, [1] = TaskSfxSmash, [2] = TaskSfxFlower, [3] = TaskSfxFall,
                                   [4] = TaskSfxLadder, [5] = TaskSfxLastSmash, [6] = TaskSfxBonusOut, [7] = TaskSfxBounce, [8] = TaskSfxBlast,
                                   [0xA] = TaskSfxBonusTaken, [0xB] = TaskSfxRebound, [0xC] = TaskSfxBossHit, [0xD] = TaskSfxLiftShot};
    TaskFn entry = fx[n];
    if (!entry)
        Untranslated("sound effect", rd32(0xDC00u + n * 4u));
    IntsOff();
    wr16(SfxSerial, (uint16_t)(rd16(SfxSerial) + 1));
    uint32_t ch = ChannelAlloc(0x64, rd16(SfxSerial) | 0x8000, side);
    uint32_t t = ch ? SpawnTaskVbl(0x7F, 0x122, entry) : 0;
    if (t) {
        wr32(t + 0x116, ch);
        wr32(t + OBJ_WATCH, ch);
        wr16(t + OBJ_WATCHED, rd16(ch));
    }
    IntsOn();
    return ch ? 0x7F : 0x64; /* d0: SpawnTask keeps $7F; ChannelAlloc's failure keeps $64 */
}
