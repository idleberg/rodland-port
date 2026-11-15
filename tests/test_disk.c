#undef NDEBUG /* the checks must run in every build type */
#include "disk.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_rejects_bad_input(void)
{
    uint8_t out[64];
    uint8_t in[16] = {'R', 'N', 'C', 2};
    assert(disk_unpack(in, sizeof in, out, sizeof out) == DISK_ERR_FORMAT);

    /* packed size claims more bytes than we have */
    memcpy(in, "RNC\1\0\0\0\x10\0\0\0\x05", 12);
    assert(disk_unpack(in, sizeof in, out, sizeof out) == DISK_ERR_FORMAT);

    /* unpacked size larger than the output buffer */
    memcpy(in, "RNC\1\0\0\1\0\0\0\0\x04", 12);
    assert(disk_unpack(in, sizeof in, out, sizeof out) == DISK_ERR_FORMAT);

    /* bit buffer runs dry before the stream ends */
    memcpy(in, "RNC\1\0\0\0\x10\0\0\0\x01\0", 13);
    assert(disk_unpack(in, 13, out, sizeof out) == DISK_ERR_DATA);
}

/* FNV-1a 64; the reference value was taken from the first good unpack and
   matches the main image's `bra.w $3A6E` at $100. */
static uint64_t fnv1a(const uint8_t *p, size_t n)
{
    uint64_t h = 0xCBF29CE484222325u;
    while (n--)
        h = (h ^ *p++) * 0x100000001B3u;
    return h;
}

/* From a separate decrunch, checked against master1's frame-0 dump at
   $68000: all but the cracktro's own variables matched. */
#define CRACK_FNV 0x7D2D4139B1849BDFu

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    rewind(f);
    uint8_t *buf = malloc(*len);
    size_t got = buf ? fread(buf, 1, *len, f) : 0;
    assert(got == *len);
    fclose(f);
    return buf;
}

static void test_fixture_disk(const char *path)
{
    size_t len;
    uint8_t *adf = read_file(path, &len);
    if (!adf) {
        printf("skip: no ADF at %s\n", path);
        return;
    }

    DiskPack packs[DISK_MAX_PACKS];
    int n = disk_scan(adf, len, packs, DISK_MAX_PACKS);
    assert(n == 46); /* main image + 45 runtime packs */
    assert(packs[0].offset == 0x2C00 && packs[0].unpacked_size == 152164);
    assert(packs[1].offset == 0x25800);
    assert(packs[45].offset == 0x83000);

    for (int i = 0; i < n; i++) {
        uint8_t *out = malloc(packs[i].unpacked_size);
        long r = disk_unpack(adf + packs[i].offset, len - packs[i].offset, out, packs[i].unpacked_size);
        if (r != (long)packs[i].unpacked_size)
            fprintf(stderr, "pack $%X: %ld\n", packs[i].offset, r);
        assert(r == (long)packs[i].unpacked_size);
        if (i == 0) {
            assert(out[0] == 0x60 && out[1] == 0x00 && out[2] == 0x39 && out[3] == 0x6C); /* bra.w $3A6E */
            assert(fnv1a(out, (size_t)r) == 0x603DCE8B634AB455u);
        }
        free(out);
    }

    /* the cracktro: its stub for $C0 starts move.l #$4EB800CC,$43AA.w */
    static uint8_t crack[DISK_CRACK_SIZE];
    assert(disk_crack_unpack(adf, len, crack) == 0);
    assert(crack[DISK_CRACK_STUB] == 0x21 && crack[DISK_CRACK_STUB + 1] == 0xFC);
    assert(fnv1a(crack, sizeof crack) == CRACK_FNV);
    adf[DISK_CRACKTRO_OFFSET + 0x200] ^= 1; /* its eor.l sum catches a flipped bit */
    assert(disk_crack_unpack(adf, len, crack) == DISK_ERR_DATA);
    free(adf);
}

int main(int argc, char **argv)
{
    test_rejects_bad_input();
    test_fixture_disk(argc > 1 ? argv[1] : "rom/Rodland (1991)(Sales Curve)[cr CSL].adf");
    puts("ok");
    return 0;
}
