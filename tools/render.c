/* render <chip dump> <out.bmp> [<cop1lc>]: the frame a reference dump shows,
   through the display model, as a 24-bit BMP. COP1LC defaults to the one
   TaskCopperSwap wrote: CopperList + 8 (a dump is taken at VblHandler's
   entry, before the next swap). Never links SDL. */
#include "display.h"
#include "ram.h"

#include <stdio.h>
#include <stdlib.h>

static uint8_t Chip[DISPLAY_RAM];
static uint32_t Frame[DISPLAY_W * DISPLAY_H];

static void le(uint8_t *p, uint32_t v, int n)
{
    for (int i = 0; i < n; i++)
        p[i] = (uint8_t)(v >> 8 * i);
}

static int WriteBmp(const char *path)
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
            uint32_t c = Frame[y * DISPLAY_W + x];
            uint8_t bgr[3] = {(uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16)};
            fwrite(bgr, 1, 3, f);
        }
    return fclose(f) ? -1 : 0;
}

int main(int argc, char **argv)
{
    if (argc < 3 || argc > 4) {
        fputs("usage: render <chip dump> <out.bmp> [<cop1lc>]\n", stderr);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(Chip, 1, sizeof Chip, f) != sizeof Chip) {
        fprintf(stderr, "render: can't read %u bytes from %s\n", DISPLAY_RAM, argv[1]);
        return 1;
    }
    fclose(f);
    const uint8_t *c = Chip + CopperList;
    uint32_t cop1lc = argc == 4 ? (uint32_t)strtoul(argv[3], NULL, 16)
                                : ((uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 | c[3]) + 8;
    char err[DISPLAY_ERR_LEN];
    if (DisplayRender(Chip, cop1lc, Frame, err)) {
        fprintf(stderr, "render: %s\n", err);
        return 1;
    }
    if (WriteBmp(argv[2])) {
        fprintf(stderr, "render: can't write %s\n", argv[2]);
        return 1;
    }
    printf("%s: COP1LC $%05X\n", argv[2], (unsigned)cop1lc);
    return 0;
}
