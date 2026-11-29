#undef NDEBUG /* the checks must run in every build type */
#include "hiscores.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A stand-in ADF: every byte its offset's low byte, so an overlay shows. */
#define ADF_LEN (0x6E0 * 512)
static uint8_t Adf[ADF_LEN];

static void fresh_adf(void)
{
    for (size_t i = 0; i < ADF_LEN; i++)
        Adf[i] = (uint8_t)i;
}

static void put(const char *path, const uint8_t *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(data, 1, n, f) == n && fclose(f) == 0);
}

static int untouched(void)
{
    for (size_t i = 0; i < ADF_LEN; i++)
        if (Adf[i] != (uint8_t)i)
            return 0;
    return 1;
}

static void test_no_file_leaves_the_disk_table(const char *dir)
{
    char path[512], err[HISCORES_ERR_LEN];
    snprintf(path, sizeof path, "%s/none.sdf", dir);
    remove(path);
    fresh_adf();
    assert(hiscores_load(path, Adf, err) == 1);
    assert(untouched());
}

static void test_a_saved_table_goes_over_the_sector(const char *dir)
{
    char path[512], err[HISCORES_ERR_LEN];
    snprintf(path, sizeof path, "%s/ok.sdf", dir);
    uint8_t sector[512];
    memset(sector, 0xA5, sizeof sector);
    put(path, sector, sizeof sector);
    fresh_adf();
    assert(hiscores_load(path, Adf, err) == 0);
    assert(memcmp(Adf + HISCORES_SECTOR * 512, sector, 512) == 0);
    assert(Adf[HISCORES_SECTOR * 512 - 1] == (uint8_t)(HISCORES_SECTOR * 512 - 1)); /* only that sector */
}

static void test_a_wrong_size_is_ignored(const char *dir)
{
    char path[512], err[HISCORES_ERR_LEN];
    snprintf(path, sizeof path, "%s/bad.sdf", dir);
    uint8_t big[513] = {0};
    size_t sizes[] = {0, 511, 513};
    for (int i = 0; i < 3; i++) {
        put(path, big, sizes[i]);
        fresh_adf();
        err[0] = 0;
        assert(hiscores_load(path, Adf, err) == -1);
        assert(untouched());
        assert(strstr(err, "512"));
        printf("size %zu: %s\n", sizes[i], err);
    }
}

static void test_a_save_reads_back(const char *dir)
{
    char path[512], err[HISCORES_ERR_LEN];
    snprintf(path, sizeof path, "%s/saved.sdf", dir);
    remove(path);
    fresh_adf();
    memset(Adf + HISCORES_SECTOR * 512, 0x5A, 512);
    assert(hiscores_save(path, Adf, err) == 0);
    memset(Adf + HISCORES_SECTOR * 512, 0, 512);
    assert(hiscores_load(path, Adf, err) == 0);
    for (int i = 0; i < 512; i++)
        assert(Adf[HISCORES_SECTOR * 512 + i] == 0x5A);
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    assert(!fopen(tmp, "rb")); /* no temp file left behind */
}

/* A save over an old one replaces it. */
static void test_a_save_replaces_the_last(const char *dir)
{
    char path[512], err[HISCORES_ERR_LEN];
    snprintf(path, sizeof path, "%s/again.sdf", dir);
    fresh_adf();
    memset(Adf + HISCORES_SECTOR * 512, 1, 512);
    assert(hiscores_save(path, Adf, err) == 0);
    memset(Adf + HISCORES_SECTOR * 512, 2, 512);
    assert(hiscores_save(path, Adf, err) == 0);
    memset(Adf + HISCORES_SECTOR * 512, 0, 512);
    assert(hiscores_load(path, Adf, err) == 0);
    assert(Adf[HISCORES_SECTOR * 512] == 2 && Adf[HISCORES_SECTOR * 512 + 511] == 2);
}

static void test_a_failed_save_says_why(const char *dir)
{
    char path[512], err[HISCORES_ERR_LEN];
    snprintf(path, sizeof path, "%s/no such dir/x.sdf", dir);
    fresh_adf();
    err[0] = 0;
    assert(hiscores_save(path, Adf, err) == -1);
    assert(strstr(err, path));
    printf("failed save: %s\n", err);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    test_no_file_leaves_the_disk_table(dir);
    test_a_saved_table_goes_over_the_sector(dir);
    test_a_wrong_size_is_ignored(dir);
    test_a_save_reads_back(dir);
    test_a_save_replaces_the_last(dir);
    test_a_failed_save_says_why(dir);
    puts("ok");
    return 0;
}
