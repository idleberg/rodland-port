#include "core.h"

/* The music driver (ADR 0007), as far as master1 has run it: song changes,
   the tempo loop and the track byte stream's end command. Notes, the other
   commands and the voice update stop as untranslated. */

#define SongCurrent (Vars + 0x397A)
#define SongRequest (Vars + 0x397C)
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

/* $1155A: command $82, end of track */
static void MusicCmdEnd(uint32_t v)
{
    wr8(v + V_ON, 0);
    if (rd32(v + 0xB6))
        Untranslated("MusicCmdEnd channel release", 0x11562);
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
        if (cmd < 0x80)
            Untranslated("VoiceSequence note", 0x10EB2);
        uint32_t fn = rd32(COMMANDS + (uint8_t)(cmd * 4));
        a3++; /* its argument byte */
        if (fn == 0x1155A)
            MusicCmdEnd(v);
        else
            Untranslated("music command", fn);
    }
}

/* $10F4C */
static void VoiceUpdate(uint32_t v)
{
    if (rd8(v + V_ON))
        Untranslated("VoiceUpdate", 0x10F52);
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
