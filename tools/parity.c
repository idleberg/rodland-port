/* parity [--from <frame>] <log> <refdir>: checks the port against one
   reference run, from chip_<frame>.bin (hex, default 0). A run whose frame 0
   caught the main list mid-routine starts from a later settled frame.
   parity --boot <refdir>: checks the boot path against its frame-0 dump.
   parity --session <log>: replays a rodland session log from boot twice
   (no stop, the same RAM at the end, the log's frame count).
   Run from the repo root: symbols come from re/symbols.txt and the ADF from
   $ADF, else the fixture path. Never shipped. Exit codes in parity.h. */
#include "core.h"
#include "runner.h"

#include <stdlib.h>
#include <string.h>

static int fail(const char *what, const char *detail)
{
    fprintf(stderr, "parity: %s%s\n", what, detail);
    return PARITY_ERROR;
}

/* The session log from boot, from cleared RAM and no tasks, to its end.
   Nonzero, having said why, on a stop or a frame count off the log's. */
static int replay(const InputLog *log, uint8_t *end)
{
    memset(ram, 0, RAM_SIZE);
    TasksResume(); /* drops the last replay's coroutines */
    InputSource src = {.log = log};
    CoreSeedRam(NULL);
    CoreBoot();
    CoreAttachInput(&src);
    while (Frame < log->nframes)
        if (CoreStep() == STEP_STOPPED) {
            printf("frame %X, level %u: %s\n", (unsigned)Frame, (unsigned)rd16(LevelIndex), CoreStopReason());
            return 1;
        }
    if (Frame != log->nframes) {
        printf("ended on frame %X, the log has %X\n", (unsigned)Frame, (unsigned)log->nframes);
        return 1;
    }
    memcpy(end, ram, RAM_SIZE);
    return 0;
}

/* A session log (rodland's), replayed twice: no stop, the same RAM at the
   end of both, and as many frames as the log. */
static int session(const InputLog *log)
{
    static uint8_t first[RAM_SIZE], second[RAM_SIZE];
    if (replay(log, first) || replay(log, second))
        return PARITY_DIFF;
    for (uint32_t a = 0; a < RAM_SIZE; a++)
        if (first[a] != second[a]) {
            printf("replays differ first at $%X: %02X, %02X\n", (unsigned)a, first[a], second[a]);
            return PARITY_DIFF;
        }
    printf("session: %X frames, replayed twice the same, ends on level %u\n", (unsigned)log->nframes,
           (unsigned)rd16(LevelIndex));
    return PARITY_OK;
}

int main(int argc, char **argv)
{
    uint32_t from = 0;
    if (argc > 2 && strcmp(argv[1], "--from") == 0) {
        char *end;
        from = (uint32_t)strtoul(argv[2], &end, 16);
        if (!*argv[2] || *end)
            return fail("--from: a hex frame, not ", argv[2]);
        argc -= 2, argv += 2;
    }
    int boot = argc == 3 && strcmp(argv[1], "--boot") == 0;
    int sess = argc == 3 && strcmp(argv[1], "--session") == 0;
    if (argc != 3)
        return fail("usage: parity [--from <frame>] <log> <refdir> | parity --boot <refdir> | parity --session <log>", "");

    char err[REFLOG_ERR_LEN];
    Symbols syms;
    FILE *f = fopen("re/symbols.txt", "r");
    if (!f)
        return fail("can't open ", "re/symbols.txt");
    int rc = symbols_load(&syms, f, err);
    fclose(f);
    if (rc)
        return fail("re/symbols.txt: ", err);

    const char *path = getenv("ADF") ? getenv("ADF") : "rom/Rodland (1991)(Sales Curve)[cr CSL].adf";
    if (!(f = fopen(path, "rb")))
        return fail("can't open ", path);
    static uint8_t adf[901120 + 1];
    size_t len = fread(adf, 1, sizeof adf, f);
    fclose(f);
    if (CoreLoadAdf(adf, len, err))
        return fail("ADF: ", err);
    if (boot)
        return parity_boot(argv[2], &syms, stdout);

    InputLog log;
    const char *log_path = sess ? argv[2] : argv[1];
    if (!(f = fopen(log_path, "r")))
        return fail("can't open ", log_path);
    rc = inputlog_read(f, &log, err);
    fclose(f);
    if (rc || inputlog_check_adf(&log, adf, len, err))
        return fail("input log: ", err);
    rc = sess ? session(&log) : parity_run(&log, argv[2], from, &syms, stdout);
    inputlog_free(&log);
    symbols_free(&syms);
    return rc;
}
