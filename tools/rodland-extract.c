/* rodland-extract <adf> <outdir>: unpack every pack on the disk.
   The main image goes to main.bin (load at $100), runtime packs to
   <disk offset>.bin. outdir must exist. */
#include "disk.h"

#include <stdio.h>
#include <stdlib.h>

#define ADF_SIZE 901120

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: rodland-extract <adf> <outdir>\n");
        return 2;
    }
    static uint8_t adf[ADF_SIZE];
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(adf, 1, ADF_SIZE, f) != ADF_SIZE) {
        fprintf(stderr, "%s: not a readable 880 KB ADF\n", argv[1]);
        return 1;
    }
    fclose(f);

    DiskPack packs[DISK_MAX_PACKS];
    int n = disk_scan(adf, ADF_SIZE, packs, DISK_MAX_PACKS);
    if (n == 0) {
        fprintf(stderr, "%s: no packs found\n", argv[1]);
        return 1;
    }
    for (int i = 0; i < n; i++) {
        uint8_t *out = malloc(packs[i].unpacked_size ? packs[i].unpacked_size : 1);
        long r = out ? disk_unpack(adf + packs[i].offset, ADF_SIZE - packs[i].offset, out, packs[i].unpacked_size)
                     : DISK_ERR_FORMAT;
        if (r < 0) {
            fprintf(stderr, "pack at $%X: unpack failed (%ld)\n", (unsigned)packs[i].offset, r);
            return 1;
        }
        char path[4096];
        if (i == 0)
            snprintf(path, sizeof path, "%s/main.bin", argv[2]);
        else
            snprintf(path, sizeof path, "%s/%05X.bin", argv[2], (unsigned)packs[i].offset);
        FILE *w = fopen(path, "wb");
        if (!w || fwrite(out, 1, (size_t)r, w) != (size_t)r || fclose(w) != 0) {
            fprintf(stderr, "%s: write failed\n", path);
            return 1;
        }
        printf("$%05X  %6u -> %6ld  %s\n", (unsigned)packs[i].offset, (unsigned)packs[i].packed_size, r, path);
        free(out);
    }
    return 0;
}
