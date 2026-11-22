/* oracle [--from <frame>] <log> <refdir> <last frame> [<pcs out> [<ref out>]]:
   runs the original game on Musashi from <refdir>/chip_<frame>.bin (hex,
   default 0, as parity's --from) under the port's frame model, to frame
   <last frame> (hex), and compares it with every chip_<frame>.bin on the way
   like parity does. It answers two questions before translating: what the
   original executes in those frames (<pcs out>: one executed address a line,
   hex, "-" for none), and whether a correct translation could reach parity
   at all, or the harness's timing has to change first.

   <ref out> gets the run as a reference dir parity can replay against:
   trace.txt, vars.bin and chip dumps at <refdir>'s dump frames. A frame is
   settled when a step ended at it, not inside DiskIo.
   Parity against it checks the translations alone: the original's CPU
   time, which the port doesn't model, is out of the picture.

   The port's frame model: a frame is the keyboard events, VblHandler (IRQ 3,
   to its rte), then main-list passes ($440C) until two in a row yield at the
   same sites, at most 64, with TaskHud where <refdir>'s trace has it (ADR
   0012, frame.c's MainLoop). The VBL only comes between steps, or inside
   DiskIo. The seams are the port's: DiskIo copies sectors from the ADF and
   runs input_load_vbls frames, a sync point runs input_sync_vbls frames,
   ReadJoysticks writes the logged bytes, $BD44
   reads the logged overrun, blits go through the port's blitter model.

   Run from the repo root (symbols from re/symbols.txt), the ADF from $ADF,
   else the fixture path. Exit 0 if every compare matched. Never shipped. */
#include "blit.h"
#include "m68k.h"
#include "parity.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MEM 0x80000u
#define ADF_LEN 901120u
#define TRACK_LEN 0x3300u
#define MAIN_LOOP 0x440Cu
#define YIELD 0x5122u
#define DISK_IO 0xE934u
#define READ_JOYSTICKS 0xB828u
#define MAX_PASSES 64
/* An address Musashi reads as bra.s *: where the CPU waits out a load. */
#define PARK 0xF00100u
#define ROM_START 0xF80000u /* to $FFFFFF on the 24-bit bus */

static uint8_t Mem[MEM], Ref[MEM], Mask[MEM], Ran[MEM];
static uint8_t Adf[ADF_LEN];
static Blitter Blit;
static int Intena = 0xC020, Vertb;
static const InputFrame *Cur;
static int Overran; /* the VBL read the logged overrun at $BD44 */
static InputSource Src;
static uint32_t Frame;
static uint64_t Sites;
static uint32_t Track; /* masked, as in runner.c */
static Residue Res;
static const char *OutDir, *RefDir;
static FILE *OutTrace, *OutVars;
static int Boundary; /* the next VBL starts a step, not one inside DiskIo */
static Trace RefTrace;      /* <refdir>'s trace: TaskHud's sites */
static uint32_t HudSite;

static uint32_t reg(m68k_register_t r) { return m68k_get_reg(NULL, r); }

static void die(const char *what, unsigned addr)
{
    fprintf(stderr, "oracle: frame %X: %s $%06X at pc $%X\n", (unsigned)Frame, what, addr, reg(M68K_REG_PPC));
    exit(2);
}

static void irq(void) { m68k_set_irq(Vertb && (Intena & 0x4000) && (Intena & 0x20) ? 3 : 0); }

static unsigned Read(unsigned a, unsigned n)
{
    if (a >= PARK && a < PARK + 4)
        return n == 2 ? 0x60FE : 0x60FE60FE;
    if (a + n <= MEM) {
        unsigned v = 0;
        for (unsigned i = 0; i < n; i++)
            v = v << 8 | Mem[a + i];
        return v;
    }
    if ((a & ~1u) == 0xDFF002) /* DMACONR: BBUSY clear, blits are instant */
        return 0;
    if ((a & ~1u) == 0xDFF01E) /* INTREQR at $BD44 */
        return (Overran = Cur && Cur->ovr) ? 0x20 : 0;
    /* Kickstart ROM: ScorePopup adds to a stale record pointer there (re/notes.md).
       ponytail: no ROM image, so 0; load one if a read's value ever matters */
    if (a >= ROM_START)
        return 0;
    die("read", a);
    return 0;
}

/* Custom registers: the blitter, INTENA and INTREQ; the rest (copper,
   colours, audio) are taken and dropped. CIA writes are dropped too. */
static void Write(unsigned a, unsigned v, unsigned n)
{
    if (a + n <= MEM) {
        for (unsigned i = n; i--; v >>= 8)
            Mem[a + i] = (uint8_t)v;
        return;
    }
    if ((a & 0xFFF000u) == 0xDFF000u && n >= 2) {
        for (unsigned i = 0; i < n; i += 2) {
            uint16_t r = (uint16_t)((a + i) & 0xFFE), w = (uint16_t)(v >> (8 * (n - 2 - i)));
            if (blit_write(&Blit, Mem, r, w))
                continue;
            if (r == 0x09A)
                Intena = w & 0x8000 ? Intena | (w & 0x7FFF) : Intena & ~w;
            else if (r == 0x09C && !(w & 0x8000) && (w & 0x20))
                Vertb = 0;
            irq();
        }
        return;
    }
    if ((a & 0xFFE000u) == 0xBFC000u || a >= ROM_START)
        return;
    die("write", a);
}

unsigned int m68k_read_memory_8(unsigned int a) { return Read(a, 1); }
unsigned int m68k_read_memory_16(unsigned int a) { return Read(a, 2); }
unsigned int m68k_read_memory_32(unsigned int a) { return Read(a, 4); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { Write(a, v, 1); }
void m68k_write_memory_16(unsigned int a, unsigned int v) { Write(a, v, 2); }
void m68k_write_memory_32(unsigned int a, unsigned int v) { Write(a, v, 4); }

static void rts(void)
{
    uint32_t sp = reg(M68K_REG_A7);
    m68k_set_reg(M68K_REG_PC, Read(sp, 4));
    m68k_set_reg(M68K_REG_A7, sp + 4);
}

static void step(uint32_t *budget)
{
    uint32_t pc = reg(M68K_REG_PC);
    if (pc < MEM)
        Ran[pc] = 1;
    if (pc == 0x4FCE) { /* AllocMem takes a0, d0 bytes: no longer the old track buffer */
        uint32_t a = reg(M68K_REG_A0), n = reg(M68K_REG_D0);
        if (Track && a < Track + TRACK_LEN && Track < a + n) {
            residue_take(&Res, Mem, Track, TRACK_LEN);
            Track = 0;
        }
    }
    if (pc == 0x512E) /* TaskExit: its block's stack bytes stay masked while held (ADR 0011), as the runner's TaskExitHook */
        residue_take_task(&Res, Mem, reg(M68K_REG_A5));
    if (!--*budget)
        die("no end in sight", pc);
    m68k_execute(1); /* any count below an instruction's cycles runs exactly one */
}

/* Returns the number of differing bytes, after printing them. */
static uint32_t compare(const char *refdir, const Symbols *syms)
{
    char path[600];
    trace_chip_path(refdir, Frame, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    size_t got = fread(Ref, 1, MEM, f);
    fclose(f);
    if (got != MEM)
        return 0;
    /* the runner's rule: from DiskTrackBuf until an allocation overlaps it */
    if (Read(0x209EA, 4))
        Track = Read(0x209EA, 4);
    parity_mask(Mem, Track, Track ? TRACK_LEN : 0, Mask);
    residue_mask(&Res, Mem, Mask);
    blit_tail_mask(Src.log, Frame, Mem, Ref, Mask);
    printf("frame %X: compare with chip_%X.bin\n", (unsigned)Frame, (unsigned)Frame);
    uint32_t n = parity_diff(stdout, syms, Mem, Ref, 0, MEM, Mask);
    printf("frame %X: %u bytes differ\n", (unsigned)Frame, (unsigned)n);
    return n;
}

/* <ref out>: the frame as it is at VblHandler entry. */
static void record(void)
{
    char path[600];
    if (!OutDir)
        return;
    fwrite(Mem + TIER1_START, 1, TIER1_LEN, OutVars);
    /* where parity's HudTargetHook finds it: a split site only unsettled,
       as the reference has it */
    trace_write_frame(OutTrace, Frame, HudSite, Boundary && !hud_split(HudSite));
    trace_chip_path(RefDir, Frame, path, sizeof path);
    FILE *f = Boundary ? fopen(path, "rb") : NULL;
    if (!f)
        return;
    fclose(f);
    trace_chip_path(OutDir, Frame, path, sizeof path);
    if (!(f = fopen(path, "wb")) || fwrite(Mem, 1, MEM, f) != MEM) {
        fprintf(stderr, "oracle: can't write %s\n", path);
        exit(2);
    }
    fclose(f);
}

/* Frame's key events, KeyboardInt from $B908 on. As in the port, they're in
   before the frame is compared or recorded, and again (no change) at its
   VblHandler. */
static void keys(void)
{
    Cur = input_frame(&Src, Frame);
    for (int i = 0; Cur && i < Cur->nkeys; i++) {
        uint8_t code = Cur->keys[i];
        int16_t key = (int8_t)code;
        Write(0x1F4FE, (uint16_t)key, 2); /* LastKeyCode */
        uint32_t at = 0x1F4E2u + (uint32_t)((key & 0x7F) >> 3); /* KeyMatrix */
        uint8_t bit = (uint8_t)(1 << (key & 7));
        Mem[at] = code & 0x80 ? Mem[at] & ~bit : Mem[at] | bit;
    }
}

/* The port's VblFrame: key events, then VblHandler to its rte. */
static void vbl(void)
{
    keys();
    record();
    Boundary = 0;
    uint32_t pc0 = reg(M68K_REG_PC), sp0 = reg(M68K_REG_A7), budget = 5000000;
    Vertb = 1;
    irq();
    for (int taken = 0;;) {
        uint32_t pc = reg(M68K_REG_PC);
        taken |= !Vertb; /* acked: the handler is running */
        if (taken && pc == pc0 && reg(M68K_REG_A7) == sp0)
            break;
        if (pc == READ_JOYSTICKS) {
            Write(0x1F4FA, Cur ? Cur->joy1 : 0, 2);
            Write(0x1F4FC, Cur ? Cur->joy0 : 0, 2);
            rts();
            continue;
        }
        step(&budget);
    }
    Frame++;
}

/* The port's DiskIo, then its VBLs. */
static void disk_io(void)
{
    uint32_t sector = reg(M68K_REG_D1) & 0xFFFF, count = reg(M68K_REG_D2) & 0xFFFF;
    uint32_t flags = reg(M68K_REG_D3) & 0xFFFF, dest = reg(M68K_REG_A0), bad = !count || sector + count > 0x6E0;
    long vbls = input_load_vbls(&Src, Frame - 1, sector, count);
    printf("frame %X: DiskIo sector %X count %X to $%X flags %X: %ld VBLs\n", (unsigned)(Frame - 1),
           (unsigned)sector, (unsigned)count, (unsigned)dest, (unsigned)flags, vbls);
    if (vbls == -2) {
        const InputLoad *ld = &Src.log->loads[Src.next_load];
        printf("frame %X: the load logged for frame %X read sector %X count %X\n", (unsigned)(Frame - 1),
               (unsigned)ld->frame, (unsigned)ld->sector, (unsigned)ld->count);
        exit(1);
    }
    if (vbls < 0) {
        printf("frame %X: no DiskIo load logged for this frame or later\n", (unsigned)(Frame - 1));
        exit(1);
    }
    if (!bad) {
        if (Track && Track != reg(M68K_REG_A1)) /* runner.c's TrackRead */
            residue_take(&Res, Mem, Track, TRACK_LEN);
        Track = reg(M68K_REG_A1); /* the track buffer, masked as in runner.c */
        for (uint32_t i = 0; i < TRACK_LEN; i++) /* bank.c's DiskRead: zeros' MFM */
            Mem[(Track + i) & (MEM - 1)] = 0xAA;
        if ((flags & 0xFF) != 1)
            for (uint32_t i = 0; i < count * 512; i++)
                Mem[(dest + i) & (MEM - 1)] = Adf[sector * 512 + i];
        Write(0x1F4F2, (sector + count - 1) / 11, 2); /* DiskHeadPos */
    }
    m68k_set_reg(M68K_REG_D0, bad ? 0x1E : 0);
    rts();
    while (vbls--)
        vbl();
}

/* The port's sync points (reflog.h): the main list reached one early, so it
   waits out the frames the original spent getting there. */
static void sync(uint32_t pc)
{
    if (pc == SYNC_BACKGROUND) /* held in pass() instead */
        return;
    if (pc == 0xC05E) /* gfx.c's SlideInWait */
        while (trace_slide_in_late(&RefTrace, Frame, (uint16_t)Read(TASK_COUNT, 2)))
            vbl();
    if (pc == 0x5E2E) /* level.c's EnemySpawnWait, at the bsr EnemySpawn */
        while (trace_enemy_spawn_late(&RefTrace, Frame, (uint16_t)Read(ENEMIES_LEFT, 2)))
            vbl();
    if (pc == 0x5D56 || pc == 0x5DF8 || pc == 0x5E1A) /* level.c's SetupSpawnWait: LiftSpawn's and BobberSpawn's bsr ObjectSpawn, EnemiesSpawn */
        while (trace_setup_spawn_late(&RefTrace, Frame, (uint16_t)Read(TASK_COUNT, 2)))
            vbl();
    if (pc == 0x4732 || pc == BOSS_QUEUE_CLEAR) /* flow.c's BossSetupWait, after the boss stage's MapDraw and PaletteSet */
        while (trace_boss_setup_late(&RefTrace, Frame, pc == BOSS_QUEUE_CLEAR))
            vbl();
    /* level.c's and flow.c's ColoursWait, after ScreenClear: LoadingScreen's, BossClear's */
    static const struct {
        uint32_t pc, colours;
        uint16_t dark;
    } colours_waits[] = {{0x4DFC, 0xCEC2, 0}, {0x4B52, 0x4BDA, 0x100}};
    for (size_t i = 0; i < sizeof colours_waits / sizeof *colours_waits; i++)
        if (pc == colours_waits[i].pc)
            while (trace_colours_late(&RefTrace, Frame, colours_waits[i].colours, colours_waits[i].dark))
                vbl();
    if (pc == 0xC61A || pc == 0xC748) /* gfx.c's PrintLateWait, at BigGlyph's entry and PrintString's loop */
        while (trace_print_late(&RefTrace, Frame, (uint16_t)Read(PRINT_COL, 2), (uint16_t)Read(PRINT_COL + 2, 2)))
            vbl();
    if (pc == 0x48E0) /* waited for at the bsr before it, as flow.c does */
        return;
    if (pc == 0x48DC)
        pc = 0x48E0;
    for (int i = 0; i < NSyncPoints; i++)
        if (SyncPoints[i] == pc) {
            long vbls = input_sync_vbls(&Src, Frame - 1, pc);
            if (vbls < 0) {
                printf("frame %X: sync at $%X out of step with the log\n", (unsigned)(Frame - 1), (unsigned)pc);
                exit(1);
            }
            while (vbls--)
                vbl();
        }
}

/* One main-list pass, from $440C back to it. At a split site that is the
   step's target TaskHud yields, as the port's HudSplit: a bsr Yield there
   (TaskHud sets a4 again at each, and Yield keeps a5 and a6). */
static uint32_t Resumed; /* the split site TaskHud will return to from that Yield */
static int SumGo, SumHeld; /* TaskImageSum's logged frame has come; its d0 is in SumD0 */
static uint32_t SumD0;
static uint32_t Stay, StayFrame; /* frame.c's HudStay */
/* frame.c's HudTarget */
static uint32_t hud_target(void) { return Stay && Frame == StayFrame ? Stay : trace_hud_site(&RefTrace, Frame); }
static int Hold; /* frame.c's HudHold: TaskHud back to its bsr Yield (HudSite) each time it returns */
static void pass(void)
{
    uint32_t budget = 20000000;
    step(&budget);
    for (uint32_t pc; (pc = reg(M68K_REG_PC)) != MAIN_LOOP;) {
        if (Hold && pc == HudSite + 4) {
            m68k_set_reg(M68K_REG_PC, HudSite);
            continue;
        }
        if (pc == Resumed && !(Hold && HudSite == pc)) { /* held at a split: yields there again */
            Resumed = 0;
        } else if (hud_split(pc) && hud_target() == pc) {
            uint32_t sp = reg(M68K_REG_A7) - 4;
            Write(sp, pc, 4);
            m68k_set_reg(M68K_REG_A7, sp);
            m68k_set_reg(M68K_REG_PC, YIELD);
            Resumed = pc;
            continue;
        }
        if (pc == YIELD) {
            uint32_t a5 = reg(M68K_REG_A5), ret = Read(reg(M68K_REG_A7), 4);
            if (hud_site(ret - 4) == ret - 4) /* TaskHud's, as the port's YieldHud */
                HudSite = ret - 4;
            else if (hud_split(ret))
                HudSite = ret;
            else if (a5 != 0x20548 && a5 != 0x2065E && a5 != 0x20774) /* a task's, not the dispatcher's */
                Sites = (Sites ^ ret ^ a5) * 0x100000001B3u;
        }
        if (pc == DISK_IO) {
            disk_io();
            continue;
        }
        /* TaskImageSum under a log (the port's, SYNC_BACKGROUND): a word a
           pass until the frame logged for it, then the rest at once; if
           the words run out first, held at $52E2 with its sum kept aside */
        if (pc == 0x52D4 && Src.log->nsyncs) {
            if (!SumGo)
                SumGo = input_sync_reached(&Src, Frame - 1, SYNC_BACKGROUND);
            if (SumGo) {
                m68k_set_reg(M68K_REG_PC, 0x52D8); /* past its bsr Yield */
                continue;
            }
        }
        if (pc == SYNC_BACKGROUND && Src.log->nsyncs) {
            if (SumHeld)
                m68k_set_reg(M68K_REG_D0, SumD0), SumHeld = 0;
            if (!SumGo && !input_sync_reached(&Src, Frame - 1, pc)) {
                uint32_t sp = reg(M68K_REG_A7) - 4;
                SumD0 = reg(M68K_REG_D0), SumHeld = 1; /* Yield doesn't keep d0 */
                Write(sp, pc, 4);
                m68k_set_reg(M68K_REG_A7, sp);
                m68k_set_reg(M68K_REG_PC, YIELD);
                continue;
            }
            SumGo = 0;
        }
        sync(pc); /* then the instruction runs, so it isn't met again */
        step(&budget);
    }
}

static void read_file(const char *path, uint8_t *to, size_t len)
{
    FILE *f = fopen(path, "rb");
    if (!f || fread(to, 1, len, f) != len) {
        fprintf(stderr, "oracle: can't read %s\n", path);
        exit(2);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    uint32_t from = 0;
    if (argc > 2 && strcmp(argv[1], "--from") == 0)
        from = (uint32_t)strtoul(argv[2], NULL, 16), argc -= 2, argv += 2;
    /* <ref out>'s trace has to start at frame 0 */
    if (argc < 4 || argc > 6 || (argc == 6 && from)) {
        fputs("usage: oracle [--from <frame>] <log> <refdir> <last frame> [<pcs out> [<ref out>]]\n"
              "  (no <ref out> with --from)\n", stderr);
        return 2;
    }
    char err[REFLOG_ERR_LEN], path[600];
    static InputLog log;
    static Symbols syms;
    FILE *f = fopen(argv[1], "r");
    if (!f || inputlog_read(f, &log, err)) {
        fprintf(stderr, "oracle: %s: %s\n", argv[1], f ? err : "can't open");
        return 2;
    }
    fclose(f);
    if (!(f = fopen("re/symbols.txt", "r")) || symbols_load(&syms, f, err)) {
        fputs("oracle: can't load re/symbols.txt (run from the repo root)\n", stderr);
        return 2;
    }
    fclose(f);
    read_file(getenv("ADF") ? getenv("ADF") : "rom/Rodland (1991)(Sales Curve)[cr CSL].adf", Adf, ADF_LEN);
    trace_chip_path(argv[2], from, path, sizeof path);
    read_file(path, Mem, MEM);
    Src = (InputSource){.log = &log};
    input_seek(&Src, from);
    Frame = from;
    uint32_t last = (uint32_t)strtoul(argv[3], NULL, 16), differ = 0;
    RefDir = argv[2];
    if (argc == 6) {
        OutDir = argv[5];
        snprintf(path, sizeof path, "%s/trace.txt", OutDir);
        OutTrace = fopen(path, "w");
        snprintf(path, sizeof path, "%s/vars.bin", OutDir);
        OutVars = fopen(path, "wb");
        if (!OutTrace || !OutVars) {
            fprintf(stderr, "oracle: can't write to %s\n", OutDir);
            return 2;
        }
    }

    if (trace_open(&RefTrace, RefDir, err)) {
        fprintf(stderr, "oracle: %s\n", err);
        return 2;
    }
    HudSite = hud_site_parked(Mem, MEM, 0x20548); /* TaskListMain */
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    /* the start dump is taken at VblHandler entry with every main task parked at a
       yield (or with the stale sp a mid-draw TaskHud leaves), so the main
       loop starts afresh, in supervisor mode on MainInit's stack. */
    m68k_set_reg(M68K_REG_SR, 0x2000);
    m68k_set_reg(M68K_REG_A7, SUPER_SP_TOP);
    m68k_set_reg(M68K_REG_A6, 0x1F488); /* Vars */
    m68k_set_reg(M68K_REG_PC, MAIN_LOOP);
    Boundary = 1; /* the start dump itself */
    int settled = trace_settled(&RefTrace, from), known = 0, splits = 0; /* frame.c's StepSettled, LastKnown, Splits */
    while (Frame <= last) {
        keys();
        differ += compare(argv[2], &syms) != 0;
        Overran = 0;
        vbl();
        if (Overran) { /* frame.c's: the next VBL at the rte, no passes */
            Boundary = 1;
            continue;
        }
        /* frame.c's MainLoop, step for step */
        Stay = 0; /* frame.c's: short of a bound, the HUD matching */
        if (HudSite && trace_hud_bound(&RefTrace, Frame) && !trace_hud_differs(&RefTrace, Frame, Mem))
            Stay = HudSite, StayFrame = Frame;
        int need = settled && known && splits < 2 ? 7 - splits : 0, moved = 0, first = (settled && !known) || splits >= 2, p;
        int lap = need || splits >= 2, stay = lap && HudSite == hud_target(); /* frame.c's */
        if (lap)
            need = !stay;
        Hold = stay;
        int busy_lap = 1, round = 0; /* frame.c's: a round more when busy and the HUD differs */
        uint32_t frame = Frame, at = 0;
        uint64_t prev = 0;
        int past = 0; /* frame.c's: yields TaskHud may still go past a HudPastHook site */
        for (p = 1; p <= MAX_PASSES; p++) {
            uint32_t hud = HudSite;
            Sites = 0;
            pass();
            moved += HudSite != hud;
            if (Frame != frame)
                need = 0, stay = 0;
            at = hud_target();
            /* frame.c's: the short way to another site got there, held */
            if (lap && !stay && splits < 2 && Frame == frame && at && HudSite == at && moved >= need && !hud_split(at) &&
                !trace_hud_past(&RefTrace, Frame))
                Hold = stay = 1;
            if (at && hud_split(at) && HudSite == at && Frame == frame && moved >= need) /* frame.c's: held at a split */
                Hold = 1;
            if (at && HudSite == at && moved >= round && !hud_split(at) && !trace_hud_past(&RefTrace, Frame)) {
                int busy = !settled || Frame != frame;
                if (busy_lap && busy && trace_hud_differs(&RefTrace, Frame, Mem))
                    round = moved + 7;
                else if (Frame != frame)
                    Hold = 1;
                busy_lap &= !busy;
            }
            /* frame.c's: held at the least it got to while the HUD matches there */
            if (at && HudSite == at && !past && trace_hud_past(&RefTrace, Frame) && !trace_hud_differs(&RefTrace, Frame, Mem))
                Hold = 1;
            int same = p > 1 && Sites == prev;
            int repeat = p > 1 ? same && (at || HudSite == hud) : at && first;
            prev = Sites;
            if (past) {
                if (HudSite != hud && same && (!--past || !trace_hud_differs(&RefTrace, Frame, Mem)))
                    break;
                continue;
            }
            if (repeat && (!at || (HudSite == at && moved >= need && moved >= round))) {
                if (at && trace_hud_past(&RefTrace, Frame) && trace_hud_differs(&RefTrace, Frame, Mem)) {
                    past = 6;
                    continue;
                }
                if (!(lap && (need || stay) && trace_hud_differs(&RefTrace, Frame, Mem)))
                    break;
                Hold = 0, stay = 0; /* frame.c's: any hold, a split's too */
                lap = 0, need = moved + 7;
            }
        }
        Hold = 0, Stay = 0;
        settled = p <= MAX_PASSES, known = 1, splits = hud_split(at) && HudSite == at ? splits + 1 : 0;
        Boundary = 1;
    }
    if (OutDir) {
        fclose(OutTrace);
        fclose(OutVars);
    }
    if (argc >= 5 && strcmp(argv[4], "-")) {
        if (!(f = fopen(argv[4], "w")))
            return 2;
        for (uint32_t a = 0; a < MEM; a++)
            if (Ran[a])
                fprintf(f, "%X\n", (unsigned)a);
        fclose(f);
    }
    return differ ? 1 : 0;
}
