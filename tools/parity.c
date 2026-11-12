/* parity [--from <frame>] <log> <refdir>: checks the port against one
   reference run, from chip_<frame>.bin (hex, default 0). A run whose frame 0
   caught the main list mid-routine starts from a later settled frame.
   parity --boot <refdir>: checks the boot path against its frame-0 dump.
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
    if (argc != 3)
        return fail("usage: parity [--from <frame>] <log> <refdir> | parity --boot <refdir>", "");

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
    if (!(f = fopen(argv[1], "r")))
        return fail("can't open ", argv[1]);
    rc = inputlog_read(f, &log, err);
    fclose(f);
    if (rc || inputlog_check_adf(&log, adf, len, err))
        return fail("input log: ", err);
    rc = parity_run(&log, argv[2], from, &syms, stdout);
    inputlog_free(&log);
    symbols_free(&syms);
    return rc;
}
