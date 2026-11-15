/* render <chip dump> <out.bmp> [<cop1lc>]: the frame a reference dump shows,
   through the display model, as a 24-bit BMP. COP1LC defaults to the one
   TaskCopperSwap wrote: CopperList + 8 (a dump is taken at VblHandler's
   entry, before the next swap).

   render --check <refdir>: the screenshot check (playable-level-1 ticket
   02). Renders every tier 2 dump in <refdir> and requires each FS-UAE
   screenshot there (shot_1.png, shot_2.png, ..., as `mise run record`
   names them) to match one exactly. A miss reports the closest dump and
   writes shot_<n>.want.bmp and shot_<n>.got.bmp next to it. Never links SDL. */
#include "display.h"
#include "ram.h"
#include "reflog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

/* Where the frame's top left (beam $81, $2C) sits in FS-UAE 3.2.35's
   unscaled buffer, with low_resolution = 1 and line_doubling = 0 (the "full"
   screenshot, emu/rodland.fs-uae). Measured: re/notes.md, Display. */
#define SHOT_X 37
#define SHOT_Y 18
#define MAX_SHOTS 64

static uint8_t Chip[DISPLAY_RAM];
static uint32_t Frame[DISPLAY_W * DISPLAY_H];

static void le(uint8_t *p, uint32_t v, int n)
{
    for (int i = 0; i < n; i++)
        p[i] = (uint8_t)(v >> 8 * i);
}

static int WriteBmp(const char *path, const uint32_t *px)
{
    enum { ROW = DISPLAY_W * 3, SIZE = 54 + ROW * DISPLAY_H }; /* 960: no row padding */
    uint8_t h[54] = {'B', 'M'};
    le(h + 2, SIZE, 4);
    le(h + 10, 54, 4);
    le(h + 14, 40, 4);
    le(h + 18, DISPLAY_W, 4);
    le(h + 22, DISPLAY_H, 4);
    le(h + 26, 1, 2);
    le(h + 28, 24, 2);
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    fwrite(h, 1, sizeof h, f);
    for (int y = DISPLAY_H - 1; y >= 0; y--) /* bottom-up */
        for (int x = 0; x < DISPLAY_W; x++) {
            uint32_t c = px[y * DISPLAY_W + x];
            uint8_t bgr[3] = {(uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16)};
            fwrite(bgr, 1, 3, f);
        }
    return fclose(f) ? -1 : 0;
}

static int ReadChip(const char *path)
{
    FILE *f = fopen(path, "rb");
    int ok = f && fread(Chip, 1, sizeof Chip, f) == sizeof Chip;
    if (f)
        fclose(f);
    return ok ? 0 : -1;
}

static uint32_t Cop1lc(void)
{
    const uint8_t *c = Chip + CopperList;
    return ((uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 | c[3]) + 8;
}

typedef struct {
    uint32_t px[DISPLAY_W * DISPLAY_H];
    unsigned best;   /* differing pixels at the closest dump */
    uint32_t frame;  /* the closest dump */
} Screenshot;

/* The frame-sized crop of an FS-UAE screenshot. -1 when there's no such
   file; one that won't decode is an error, not the end of the set. */
static int ReadShot(const char *path, Screenshot *s)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    fclose(f);
    int w, h, n;
    uint8_t *img = stbi_load(path, &w, &h, &n, 3);
    if (!img) {
        fprintf(stderr, "render: %s: %s\n", path, stbi_failure_reason());
        exit(1);
    }
    if (w < SHOT_X + DISPLAY_W || h < SHOT_Y + DISPLAY_H) {
        fprintf(stderr, "render: %s is %dx%d, too small for the crop\n", path, w, h);
        exit(1);
    }
    for (int y = 0; y < DISPLAY_H; y++)
        for (int x = 0; x < DISPLAY_W; x++) {
            const uint8_t *p = img + ((size_t)(SHOT_Y + y) * w + SHOT_X + x) * 3;
            s->px[y * DISPLAY_W + x] = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
        }
    stbi_image_free(img);
    s->best = DISPLAY_W * DISPLAY_H + 1;
    return 0;
}

static int Check(const char *dir)
{
    static Screenshot shots[MAX_SHOTS];
    char path[600], err[REFLOG_ERR_LEN > DISPLAY_ERR_LEN ? REFLOG_ERR_LEN : DISPLAY_ERR_LEN];
    int n = 0;
    for (; n < MAX_SHOTS; n++) {
        snprintf(path, sizeof path, "%s/shot_%d.png", dir, n + 1);
        if (ReadShot(path, &shots[n]))
            break;
    }
    if (!n) {
        fprintf(stderr, "render: can't open %s/shot_1.png\n", dir); /* ctest: skipped */
        return 1;
    }
    Trace t;
    if (trace_open(&t, dir, err)) {
        fprintf(stderr, "render: %s\n", err);
        return 1;
    }
    unsigned dumps = 0;
    for (uint32_t f = 0; f < t.nframes; f++) {
        trace_chip_path(dir, f, path, sizeof path);
        if (!trace_has_chip(&t, f) || ReadChip(path))
            continue;
        if (DisplayRender(Chip, Cop1lc(), Frame, err)) {
            printf("chip_%X.bin: %s\n", (unsigned)f, err); /* can't match, but isn't a miss either */
            continue;
        }
        dumps++;
        for (int i = 0; i < n; i++) {
            unsigned diff = 0;
            for (int p = 0; p < DISPLAY_W * DISPLAY_H; p++)
                diff += Frame[p] != shots[i].px[p];
            if (diff < shots[i].best)
                shots[i].best = diff, shots[i].frame = f;
        }
    }
    trace_close(&t);
    int fails = 0;
    for (int i = 0; i < n; i++) {
        Screenshot *s = &shots[i];
        if (!dumps) {
            printf("shot_%d.png: no tier 2 dump renders\n", i + 1);
            fails++;
            continue;
        }
        if (!s->best) {
            printf("shot_%d.png: chip_%X.bin\n", i + 1, (unsigned)s->frame);
            continue;
        }
        fails++;
        trace_chip_path(dir, s->frame, path, sizeof path);
        ReadChip(path);
        DisplayRender(Chip, Cop1lc(), Frame, err);
        char want[620], got[620];
        snprintf(want, sizeof want, "%s/shot_%d.want.bmp", dir, i + 1);
        snprintf(got, sizeof got, "%s/shot_%d.got.bmp", dir, i + 1);
        WriteBmp(want, s->px);
        WriteBmp(got, Frame);
        printf("shot_%d.png: FAIL, closest chip_%X.bin, %u pixels differ; see %s, %s\n", i + 1, (unsigned)s->frame,
               s->best, want, got);
    }
    printf("render: %d of %d screenshots match, %u tier 2 dumps\n", n - fails, n, dumps);
    return fails != 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--check"))
        return Check(argv[2]);
    if (argc < 3 || argc > 4) {
        fputs("usage: render <chip dump> <out.bmp> [<cop1lc>]\n"
              "       render --check <refdir>\n",
              stderr);
        return 2;
    }
    if (ReadChip(argv[1])) {
        fprintf(stderr, "render: can't read %u bytes from %s\n", DISPLAY_RAM, argv[1]);
        return 1;
    }
    uint32_t cop1lc = argc == 4 ? (uint32_t)strtoul(argv[3], NULL, 16) : Cop1lc();
    char err[DISPLAY_ERR_LEN];
    if (DisplayRender(Chip, cop1lc, Frame, err)) {
        fprintf(stderr, "render: %s\n", err);
        return 1;
    }
    if (WriteBmp(argv[2], Frame)) {
        fprintf(stderr, "render: can't write %s\n", argv[2]);
        return 1;
    }
    printf("%s: COP1LC $%05X\n", argv[2], (unsigned)cop1lc);
    return 0;
}
