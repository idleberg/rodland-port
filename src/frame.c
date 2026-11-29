#include "core.h"
#include "disk.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One frame of the original: the level-2 keyboard interrupt, VblHandler,
   then MainLoop in whatever time is left. Hardware the game polls or drives
   directly is replaced by the seams decided in the runtime model. */

Paula paula;
Blitter blitter;
uint32_t Cop1lc;
uint32_t Frame;
int MainPasses;
int16_t Pcm[CORE_PCM_FRAMES][2 * PAULA_FRAME_SAMPLES];
uint32_t PcmFrames;

static InputSource *Input;
static uint32_t KeysTaken = UINT32_MAX; /* the frame whose keys KeysEarly took */
int (*KeysEarlyHook)(uint32_t frame, uint16_t last);
int (*BusyOverHook)(uint32_t frame);
static const uint8_t *Adf;
static uint32_t CopylockKey;

void CoreAttachInput(InputSource *src) { Input = src, KeysTaken = UINT32_MAX; }

#define COP1LCH 0x080
#define COP1LCL 0x082

void CustomWrite(uint16_t reg, uint16_t value)
{
    if (reg == COP1LCH)
        Cop1lc = (uint32_t)value << 16 | (Cop1lc & 0xFFFF);
    else if (reg == COP1LCL)
        Cop1lc = (Cop1lc & 0xFFFF0000u) | value;
    else if (!blit_write(&blitter, ram, reg, value) && !paula_write(&paula, reg, value))
        CoreStop("custom write $%03X = $%04X: no model", reg, value);
}

static const InputFrame *FrameInput(void)
{
    static const InputFrame none;
    const InputFrame *in = Input ? input_frame(Input, Frame) : NULL;
    return in ? in : &none;
}

/* $B8F2, from the decoded code on. The original reads CIAA_SDR, then
   not.b and ror.b #1; the input log holds the result (bit 7 = released). */
static void KeyboardInt(uint8_t code)
{
    int16_t key = (int8_t)code;
    wr16(LastKeyCode, (uint16_t)key);
    if (key < 0)
        key &= 0x7F;
    uint32_t at = KeyMatrix + (uint32_t)(key >> 3);
    uint8_t bit = (uint8_t)(1 << (key & 7));
    wr8(at, (uint8_t)(code & 0x80 ? rd8(at) & ~bit : rd8(at) | bit));
}

/* $B828, replaced: the logged words, high bytes 0 as the original's are. */
static void ReadJoysticks(void)
{
    const InputFrame *in = FrameInput();
    wr16(JoyPort1, in->joy1);
    wr16(JoyPort0, in->joy0);
}

/* $BD8E */
static void VblTick(void)
{
    ReadJoysticks();
    wr32(TickCount, rd32(TickCount) + 1);
}

/* $BE38: fire in a demo, or Esc. */
static void QuitGame(void)
{
    wr8(AttractAbort, 0xFF);
    wr16(Player1 + P_LIVES, 0);
    wr16(Player2 + P_LIVES, 0);
    wr16(Vars + 0x140E, (uint16_t)(rd16(Vars + 0x140E) + 1));
    wr16(Vars + 0x1412, (uint16_t)(rd16(Vars + 0x1412) + 1));
    wr8(Vars + 0x3522, 0xFF);
}

/* $BDBE */
static void VblKeyCommands(void)
{
    if (rd8(DemoMode) && !(rd8(Player1 + P_RECORDING) | rd8(Player2 + P_RECORDING)) &&
        ((rd8(JoyPort1 + 1) | rd8(JoyPort0 + 1)) & 0x80)) {
        QuitGame();
        return;
    }
    uint16_t key = rd16(LastKeyCode);
    if (!key)
        return;
    wr16(LastKeyCode, 0);
    if (rd8(Paused)) {
        if (key == 0x19) { /* P: unpause; Help pressed 5 times while paused sets $1888 */
            wr8(Paused, 0);
            if (rd8(Vars + 0x1889) == 5)
                wr8(Vars + 0x1888, 0xFF);
        } else if (key == 0x5F) { /* Help */
            wr8(Vars + 0x1889, (uint8_t)(rd8(Vars + 0x1889) + 1));
            wr8(Vars + 0x1888, 0);
        }
        return;
    }
    switch (key) {
    case 0x19: /* P */
        wr8(Paused, 0xFF);
        for (uint16_t n = 0; n < 4; n++)
            paula_write(&paula, (uint16_t)(AUD0VOL + n * 0x10), 0);
        wr8(Vars + 0x1889, 0);
        break;
    case 0x46: /* Del */
        wr8(Vars + 0x1886, 0xFF);
        break;
    case 0x37: /* M */
        wr8(MusicOff, (uint8_t)~rd8(MusicOff));
        break;
    case 0x45: /* Esc */
        QuitGame();
        break;
    case 0x40: /* Space, once $1888 is set */
        if (rd8(Vars + 0x1888)) {
            wr16(Vars + 0x1412, (uint16_t)(rd16(Vars + 0x1412) + 1));
            wr8(Vars + 0x3522, 0xFF);
        }
        break;
    }
}

/* The VBL that just ran found the next one already pending: the original
   took it at the rte, and the main list got no time in the frame (master9's
   $4AD7 and $4AD8: the reference's pc stays put after every overrun). */
static int Overran;

/* $BD24 lowers the mask before $BDBE reads LastKeyCode, so a keyboard
   interrupt pending at the VBL comes in and is taken by this VblHandler,
   while capture logs its key with the next frame (master13's $5C5). The
   next frame's keys come in here when KeysEarlyHook says so, and not again. */
static void KeysEarly(void)
{
    /* logged only: live, input_frame would start the next frame's slot */
    const InputFrame *in = KeysEarlyHook && Input && Input->log ? input_frame(Input, Frame + 1) : NULL;
    if (!in || !in->nkeys || !KeysEarlyHook(Frame + 1, (uint16_t)(int8_t)in->keys[in->nkeys - 1]))
        return;
    for (int i = 0; i < in->nkeys; i++)
        KeyboardInt(in->keys[i]);
    KeysTaken = Frame + 1;
}

/* $BD08. The INTREQ ack and INTENA writes are no-op seams. The register
   save at $1458(a6) keeps a5 and the leftover d3 the port models: VBL tasks
   start from the main list's, and the main list gets it back ($BD6A). */
static void VblHandler(void)
{
    uint32_t a5 = CurrentTask, d3 = LeftD3;
    IntsOff();
    KeysEarly();
    VblKeyCommands();
    if (!rd8(Paused)) {
        VblTick();
        RunTaskListVbl();
    }
    Overran = 0;
    if (!rd8(InGame))
        wr8(FrameSkip, 0);
    else if (FrameInput()->ovr) /* $BD44: INTREQR VERTB pending again */
        wr8(FrameSkip, 0xFF), Overran = 1;
    else if (rd8(Vars + 0x188D))
        wr8(FrameSkip, (uint8_t)~rd8(FrameSkip));
    else
        wr8(FrameSkip, 0);
    CurrentTask = a5;
    LeftD3 = d3;
    IntsOn();
}

/* A key event belongs to the frame whose VblHandler entry comes next. */
static void KeysIn(void)
{
    if (Frame == KeysTaken)
        return;
    const InputFrame *in = FrameInput();
    for (int i = 0; i < in->nkeys; i++)
        KeyboardInt(in->keys[i]);
}

static void VblFrame(void)
{
    KeysIn();
    VblHandler();
    /* the audio DMA of the frame VblHandler started, register writes landing
       at its edge (ADR 0007); it reads chip RAM and writes none */
    paula_frame(&paula, ram, PcmFrames < CORE_PCM_FRAMES ? Pcm[PcmFrames] : NULL);
    PcmFrames++;
    Frame++;
}

void (*WaitedFrameHook)(void);
void (*WaitingFrameHook)(void);

/* A frame the main list waits through: VBL tasks and music keep running. */
static void WaitedFrame(void)
{
    if (WaitingFrameHook)
        WaitingFrameHook();
    VblFrame();
    if (WaitedFrameHook)
        WaitedFrameHook();
}

uint32_t (*HudTargetHook)(uint32_t frame);
int (*HudLapHook)(uint32_t frame);
int (*HudPastHook)(uint32_t frame);
int (*SlideInLateHook)(uint32_t frame, uint16_t tasks);
int (*EnemySpawnLateHook)(uint32_t frame, uint16_t spawned);
int (*SetupSpawnLateHook)(uint32_t frame, uint16_t tasks);
int (*BossSetupLateHook)(uint32_t frame, int palette);
int (*PrintLateHook)(uint32_t frame, uint16_t col, uint16_t row);
int (*ColoursLateHook)(uint32_t frame, uint32_t colours, uint16_t dark);
int (*UnpackLateHook)(uint32_t frame);
int StepSettled;
static int LastKnown; /* a step has run since the seed */
static int Splits; /* steps in a row that ended at a split site (hud_split) */

int (*HudBoundHook)(uint32_t frame);
static uint32_t HudStay, HudStayFrame; /* TaskHud's site for the step, short of a bound */

static uint32_t HudTarget(void)
{
    if (HudStay && Frame == HudStayFrame)
        return HudStay;
    return HudTargetHook ? HudTargetHook(Frame) : 0;
}

void HudSplit(uint32_t site)
{
    if (HudTarget() == site)
        YieldHud(site);
}

#define HUD_YIELDS 7 /* TaskHud's bsr Yields, one round of its six draws */

/* $440C: bsr RunTaskListMain; bra MainLoop. The port leaves the loop when a
   pass yields at the same sites as the pass before (ADR 0012). TaskHud yields
   from a new site each pass, so without a reference site it keeps the step
   going to the cap, and every draw runs; with one, its yields don't count
   and the step ends once it is there. The site only places TaskHud within
   its loop, not how many rounds it ran: after a settled step the original's
   main list was idle and TaskHud got round every draw first, unless the
   step goes to another site and HudLapHook says the short way already
   matches the reference's HUD (whether a value changed late in the frame
   is CPU time); after an unsettled one, or across a load or sync wait (Frame moved in the passes),
   it was busy and takes the first time there, or a round more if
   HudLapHook says the HUD differs there; across a load TaskHud is then
   held there (HudHold) while the rest of the list settles. A first pass counts as
   settled only after a settled seed, the reference's frame 0 to 1, where the
   original runs no main-list pass at all and TaskHud yields where it stood.
   A step can end at a split site (HudSplit), TaskHud stopped mid-draw where
   the VBL caught it. After one, the next step takes a yield less than a
   round; after two in a row the main list was busy, and a first pass can
   do: the original's HUD crawled, and may have done no more than finish the
   draw. A site HudPastHook flags is only the least TaskHud got to (the
   reference in Yield after a split): while HudLapHook says the HUD still
   differs there, TaskHud goes on a yield at a time, short of a round.
   Frame is read after each pass: a DiskIo can move it. */
static int MainLoop(void)
{
    int past = 0; /* yields TaskHud may still go past such a site */
    /* a site that only bounds TaskHud from above, and the HUD already
       matches the reference's: it stays where it is (master9's $50CE) */
    HudStay = 0;
    if (HudBoundHook && HudLapHook && HudSite && HudBoundHook(Frame) && !HudLapHook(Frame))
        HudStay = HudSite, HudStayFrame = Frame;
    int need = StepSettled && LastKnown && Splits < 2 ? HUD_YIELDS - Splits : 0, moved = 0;
    int first = (StepSettled && !LastKnown) || Splits >= 2; /* a first pass can end the step */
    /* after a settled step or a split: the short way (a yield to another
       site, none to the same one, TaskHud held there), and a round more
       only if the reference's HUD has drawn it (master7's $228C) */
    int lap = (need || Splits >= 2) && HudLapHook, stay = lap && HudSite == HudTarget();
    if (lap)
        need = !stay;
    HudHold = stay;
    /* busy (an unsettled step before, or a wait in this one): a round more
       if the HUD differs at the site */
    int busy_lap = !!HudLapHook, round = 0;
    uint32_t frame = Frame;
    uint64_t prev = 0;
    uint32_t at = 0;
    for (MainPasses = 1; MainPasses <= STEP_MAX_PASSES; MainPasses++) {
        uint32_t hud = HudSite;
        YieldSites = 0;
        RunTaskListMain();
        if (CoreStopReason()) {
            HudHold = 0;
            return STEP_STOPPED;
        }
        moved += HudSite != hud;
        if (Frame != frame)
            need = 0, stay = 0;
        at = HudTarget();
        /* the short way to another site got there: held while the rest of the
           list settles, so it doesn't run on into the next draw (master8's
           $173C, the level number) */
        if (lap && !stay && Splits < 2 && Frame == frame && at && HudSite == at && moved >= need && !hud_split(at) &&
            !(HudPastHook && HudPastHook(Frame)))
            HudHold = stay = 1;
        /* a split is where the VBL caught it: it doesn't finish the draw in
           this frame (master8's $5007, reached on the first pass). Only once
           the step's moves are made: held short of them, it never settles */
        if (at && hud_split(at) && HudSite == at && Frame == frame && moved >= need)
            HudHold = 1;
        if (at && HudSite == at && moved >= round && !hud_split(at) && !(HudPastHook && HudPastHook(Frame))) {
            int busy = !StepSettled || Frame != frame;
            if (busy_lap && busy && HudLapHook(Frame))
                round = moved + HUD_YIELDS;
            else if (Frame != frame)
                HudHold = 1;
            busy_lap &= !busy;
        }
        /* the least TaskHud got to, and the HUD matches there: held while the
           rest of the list settles, so it doesn't lap into a value that
           changed later in the frame (master6's $2A12) */
        if (at && HudSite == at && !past && HudPastHook && HudLapHook && HudPastHook(Frame) && !HudLapHook(Frame))
            HudHold = 1;
        int same = MainPasses > 1 && YieldSites == prev;
        int repeat = MainPasses > 1 ? same && (at || HudSite == hud) : at && first;
        prev = YieldSites;
        if (past) {
            if (HudSite != hud && same && (!--past || !HudLapHook(Frame)))
                break;
            continue;
        }
        if (repeat && (!at || (HudSite == at && moved >= need && moved >= round))) {
            if (at && HudPastHook && HudLapHook && HudPastHook(Frame) && HudLapHook(Frame)) {
                past = HUD_YIELDS - 1;
                continue;
            }
            if (!(lap && (need || stay) && HudLapHook(Frame)))
                break;
            /* any hold, a split's too: reached on the short way, TaskHud
               held there would never lap (master14's $5687, a score drawn
               on the round between two splits) */
            HudHold = 0, stay = 0;
            lap = 0, need = moved + HUD_YIELDS;
        }
    }
    HudHold = 0;
    HudStay = 0;
    LastKnown = 1;
    Splits = hud_split(at) && HudSite == at ? Splits + 1 : 0;
    if (MainPasses <= STEP_MAX_PASSES)
        return STEP_SETTLED;
    MainPasses = STEP_MAX_PASSES;
    return STEP_CAPPED;
}

int CoreStep(void)
{
    if (CoreStopReason())
        return STEP_STOPPED;
    PcmFrames = 0;
    VblFrame();
    if (CoreStopReason())
        return STEP_STOPPED;
    static int last = STEP_SETTLED;
    if (Overran) /* no passes: TaskHud and the step's state stay put */
        MainPasses = 0;
    int step = Overran ? last : MainLoop(); /* then present: nothing yet */
    last = step;
    StepSettled = step == STEP_SETTLED;
    /* The original's dump at frame N is taken at VblHandler N's entry, after
       the keyboard interrupt: N's keys are in before parity compares it. The
       next VblFrame applies them again, which changes nothing. */
    if (step != STEP_STOPPED)
        KeysIn();
    return step;
}

/* An input log, not live input or none: loads and syncs come from it. */
static int Logged(void) { return Input && Input->log; }

/* Without a log: about 10 frames per track read and 1 per cylinder
   stepped, never 0. */
static long NominalVbls(uint16_t sector, uint16_t count)
{
    int first = sector / 11, last = (sector + count - 1) / 11;
    int at = (int16_t)rd16(DiskHeadPos);
    int seek = at < 0 ? first / 2 : abs(first / 2 - at / 2); /* ponytail: recalibration counted as from track 0 */
    return 10L * (last - first + 1) + seek + (last / 2 - first / 2);
}

void (*DiskWriteHook)(uint16_t sector, uint16_t count, uint32_t src);

uint32_t DiskIo(uint16_t sector, uint16_t count, uint16_t flags, uint32_t dest)
{
    int bad = !count || sector + count > 0x6E0; /* returns $1E before any seek */
    long vbls = Logged() ? input_load_vbls(Input, Frame - 1, sector, count) : bad ? 0 : NominalVbls(sector, count);
    if (vbls == -2) {
        const InputLoad *ld = &Input->log->loads[Input->next_load];
        CoreStop("input log: DiskIo in frame $%X reads sector $%X count $%X, the load logged for frame $%X read sector $%X count $%X",
                 (unsigned)(Frame - 1), sector, count, (unsigned)ld->frame, (unsigned)ld->sector, (unsigned)ld->count);
    }
    if (vbls < 0)
        CoreStop("input log: no DiskIo load logged for frame $%X or later", (unsigned)(Frame - 1));
    long busy = Logged() ? (long)Input->log->loads[Input->next_load - 1].busy : 0;
    if (Input && !Logged())
        input_session_load(Input, Frame - 1, sector, count, (uint32_t)vbls);
    if (!bad) {
        if (!Adf)
            CoreStop("DiskIo: no ADF loaded");
        if ((flags & 0xFF) == 1) {
            /* a write succeeds without touching the ADF, the hook told */
            if (DiskWriteHook)
                DiskWriteHook(sector, count, dest);
        } else
            for (uint32_t i = 0; i < count * 512u; i++)
                wr8(dest + i, Adf[sector * 512u + i]);
        /* the seek leaves the head on the last track; drive 0 only */
        wr16(DiskHeadPos, (uint16_t)((sector + count - 1) / 11));
    }
    /* busy counts up to a settled or TaskHud frame, so it can take in frames
       the main list was already cycling in a wait (master13's $1BB8, in
       WaitFrame after BossScreenAlloc): busy ends at the first */
    while (vbls-- > 0 && !(vbls < busy && BusyOverHook && BusyOverHook(Frame)))
        WaitedFrame();
    return bad ? 0x1E : 0;
}

int SyncLogged(void) { return Logged() && Input->log->nsyncs; }

/* The log ran out mid-wait (live from there): reached. */
int SyncReached(uint32_t addr) { return !Logged() || input_sync_reached(Input, Frame - 1, addr); }

/* VBLs up to the frame the log has the main list at addr, the last one
   that frame's. */
static long SyncVbls(uint32_t addr)
{
    long vbls = Logged() ? input_sync_vbls(Input, Frame - 1, addr) : 0;
    if (vbls < 0)
        CoreStop("input log: sync at $%X in frame $%X out of step", (unsigned)addr, (unsigned)(Frame - 1));
    return vbls;
}

void SyncPoint(uint32_t addr)
{
    for (long vbls = SyncVbls(addr); vbls > 0; vbls--)
        WaitedFrame();
}

int (*SpawnLinkedHook)(uint32_t frame);

uint32_t SyncPointSpawn(uint32_t addr, TaskFn entry)
{
    long vbls = SyncVbls(addr);
    int linked = vbls > 0 && SpawnLinkedHook && SpawnLinkedHook(Frame - 1 + (uint32_t)vbls);
    for (vbls -= linked; vbls > 0; vbls--)
        WaitedFrame();
    uint32_t t = SpawnTaskVbl(0, 0x116, entry);
    if (linked)
        WaitedFrame();
    return t;
}

void SlideInWait(void)
{
    while (SlideInLateHook && SlideInLateHook(Frame, rd16(TaskCount)))
        WaitedFrame();
}

void BossSetupWait(int palette)
{
    while (BossSetupLateHook && BossSetupLateHook(Frame, palette))
        WaitedFrame();
}

void ColoursWait(uint32_t colours, uint16_t dark)
{
    while (ColoursLateHook && ColoursLateHook(Frame, colours, dark))
        WaitedFrame();
}

void UnpackWait(void)
{
    while (UnpackLateHook && UnpackLateHook(Frame))
        WaitedFrame();
}

void PrintLateWait(void)
{
    while (PrintLateHook && PrintLateHook(Frame, rd16(PrintCol), rd16(PrintRow)))
        WaitedFrame();
}

void EnemySpawnWait(void)
{
    while (EnemySpawnLateHook && EnemySpawnLateHook(Frame, rd16(EnemiesLeft)))
        WaitedFrame();
}

void SetupSpawnWait(void)
{
    while (SetupSpawnLateHook && SetupSpawnLateHook(Frame, rd16(TaskCount)))
        WaitedFrame();
}

#define ADF_SIZE 901120u
#define MAIN_BASE 0x100u
#define PACK_TABLE 0xF2EEu
#define PACK_COUNT 45
/* The CSL release: SHA-256 of the unpacked main image, and of all runtime
   packs unpacked back to back. The packs have no CRC and most corrupt bytes
   still unpack to the right size, so the size check alone isn't enough. */
static const char SupportedMain[] = "225a222d1c0c9ffd08c6c6e830b2799e9479c74a124cb91e151fba5d4003f7cd";
static const char SupportedPacks[] = "04ce3cefae4d075d4d694a9c6ba3906763cf9ea7721eef051b7a832065996658";

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

/* The crack's stub at $CC, called from inside Copylock by the jsr $CC.w
   it patches into $43AA: it writes these bytes back into the ciphertext,
   at StubAt, relative to the jsr's return address. The stub is
   41e8fabe 20fc ec9cc785 20fc 989c2115 30fc 7a0e: lea -$542(a0),a0, then
   move.l #,(a0)+ twice and move.w #,(a0)+. Those bytes are Copylock's
   plaintext, so every crack carries the same ones: CSL's unpacked cracktro
   (at $3D0E + $1C) and Storm's sector 11 both hold them. ADR 0002's one
   exception: the 10 bytes and the offset are committed (ADR 0013).
   ponytail: assumes every supported release shares this Copylock; a release
   whose main image hashes the same but whose Copylock differs would fail
   TaskCodeSum at runtime, not at load. */
#define STUB_RETURN 0x43AEu
#define STUB_LEA 0x542u /* lea -$542(a0),a0 */
static const uint8_t StubBytes[10] = {0xEC, 0x9C, 0xC7, 0x85, 0x98, 0x9C, 0x21, 0x15, 0x7A, 0x0E};
static const uint32_t StubAt = STUB_RETURN - STUB_LEA;

static void sha256_hex(const uint8_t *data, size_t len, char hex[65])
{
    uint8_t sum[32];
    sha256(data, len, sum);
    for (int i = 0; i < 32; i++)
        snprintf(hex + 2 * i, 3, "%02x", sum[i]);
}

int CoreLoadAdf(const uint8_t *adf, size_t len, char err[REFLOG_ERR_LEN])
{
    DiskPack main;
    if (len != ADF_SIZE || disk_scan(adf, len, &main, 1) != 1) {
        snprintf(err, REFLOG_ERR_LEN, "not a Rodland disk");
        return -1;
    }
    uint8_t *img = malloc(main.unpacked_size), *packs = NULL;
    int rc = -1;
    long n = img ? disk_unpack(adf + main.offset, len - main.offset, img, main.unpacked_size) : -1;
    char hex[65];
    if (n != (long)main.unpacked_size) {
        snprintf(err, REFLOG_ERR_LEN, "main image doesn't unpack");
        goto done;
    }
    sha256_hex(img, (size_t)n, hex);
    if (strcmp(hex, SupportedMain) != 0) {
        snprintf(err, REFLOG_ERR_LEN, "unsupported release: main image %s", hex);
        goto done;
    }
    const uint8_t *table = img + PACK_TABLE - MAIN_BASE;
    size_t used = 0, cap = 0;
    for (int i = 0; i < PACK_COUNT; i++)
        cap += be32(table + i * 8 + 4) + 2;
    /* ponytail: all packs held at once (about 1 MB) just to hash them */
    if (!(packs = malloc(cap))) {
        snprintf(err, REFLOG_ERR_LEN, "out of memory");
        goto done;
    }
    for (int i = 0; i < PACK_COUNT; i++) {
        const uint8_t *e = table + i * 8;
        uint32_t at = (uint32_t)(e[0] << 8 | e[1]) * 512, max = (uint32_t)(e[2] << 8 | e[3]) * 512;
        uint32_t size = be32(e + 4);
        long got = at + max <= len ? disk_unpack(adf + at, max, packs + used, cap - used) : -1;
        if (got != (long)size && got != (long)size + 2) { /* sizes are rounded down to even */
            snprintf(err, REFLOG_ERR_LEN, "pack %d at $%X doesn't unpack to %u bytes", i, (unsigned)at, (unsigned)size);
            goto done;
        }
        used += (size_t)got;
    }
    sha256_hex(packs, used, hex);
    if (strcmp(hex, SupportedPacks) != 0) {
        snprintf(err, REFLOG_ERR_LEN, "runtime packs don't match the release: %s", hex);
        goto done;
    }
    /* $4F10 checks SavedVec60 against eori.l #$51C4631C */
    CopylockKey = ~be32(img + 0x4F1A - MAIN_BASE);
    Adf = adf;
    rc = 0;
done:
    free(img);
    free(packs);
    return rc;
}

void CoreSeedRam(const uint8_t *chip)
{
    StepSettled = LastKnown = Splits = 0;
    if (chip) {
        memcpy(ram, chip, RAM_SIZE);
        HudSite = hud_site_parked(ram, RAM_SIZE, TaskListMain); /* before TasksResume rewrites the sps */
        TasksResume();
    }
    wr32(0x60, CopylockKey);
    wr32(0x3A6A, CopylockKey);
    wr32(SavedVec60, CopylockKey);
}

/* INTENA and INTREQ writes are no-op seams here, as in IntsOff and IntsOn;
   COLOR00 and the CIAs have no model yet (display, keyboard and the audio
   filter are seams for the playable port). */

/* $4F26: all DMA and interrupts off, then blitter and bitplane DMA on.
   Also COLOR00 = 0 and the CIA-A filter bit set. */
static void HardwareInit(void)
{
    CustomWrite(DMACON, 0x7FFF);
    CustomWrite(DMACON, 0x8640);
}

/* $4B26: $1CC2 words of Vars cleared, then ColorCycleCount's high byte set. */
void VarsClear(void)
{
    for (uint32_t a = Vars; a < Vars + 0x1CC2 * 2; a += 2)
        wr16(a, 0);
    wr8(ColorCycleCount, 0xFF);
}

/* $3A92: Rob Northen's Copylock, a trace-vector decryptor over $3B06..$43B9,
   not translated. In this release it leaves the key at $60, and the crack's
   stub, called from inside it, puts the key at $3A6A and its bytes back into
   the ciphertext. Its exception vectors, stack and registers are boot
   residue that nothing reads (parity_boot). */
static void Copylock(void)
{
    wr32(0x60, CopylockKey);
    wr32(0x3A6A, CopylockKey);
    for (uint32_t i = 0; i < sizeof StubBytes; i++)
        wr8(StubAt + i, StubBytes[i]);
}

/* $B8B2: KeyboardInt at $68. Also CIA-A's serial port and its interrupt on. */
static void KeyboardInit(void) { wr32(0x68, 0xB8F2); }

/* $BD98: VblHandler at $6C, and the Copylock key saved. Also VERTB on and
   the interrupt mask down. */
void InstallVblHandler(void)
{
    wr32(0x6C, 0xBD08);
    wr32(SavedVec60, rd32(0x60));
}

/* $43BA: the inits with interrupts off, then TaskGameFlow. */
static void MainInit(void)
{
    IntsOff();
    MemInit();
    wr32(DiskTrackBuf, 0); /* $E8D2 */
    CopperInit();
    TaskListsInit();
    KeyboardInit();
    TextInit();
    AudioInit();
    InstallVblHandler();
    IntsOn();
    SpawnTaskMain(0, 0x116, TaskGameFlow);
}

/* The bootblock: the cracktro, then the main image unpacked to $100 and
   jmp $C0, the crack's stub, which goes on to $100: bra.w Start. The
   cracktro's code and screens, the stub and the boot stack are boot residue
   too. Then MainLoop up to the first VblHandler entry. */
void CoreBoot(void)
{
    DiskPack main;
    if (!Adf)
        CoreStop("CoreBoot: no ADF loaded");
    disk_scan(Adf, ADF_SIZE, &main, 1);
    disk_unpack(Adf + main.offset, ADF_SIZE - main.offset, ram + MAIN_BASE, RAM_SIZE - MAIN_BASE);
    /* $3A6E: Start */
    HardwareInit();
    VarsClear();
    wr32(DiskHeadPos, 0xFFFFFFFFu); /* every drive's head unknown */
    wr32(DiskHeadPos + 4, 0xFFFFFFFFu);
    Copylock();
    MainInit();
    Frame = PcmFrames = 0;
    StepSettled = MainLoop() == STEP_SETTLED;
}
