#include "hiscores.h"

#include <stdio.h>
#include <string.h>

int hiscores_load(const char *path, uint8_t *adf, char err[HISCORES_ERR_LEN])
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 1; /* ponytail: any open failure reads as no file */
    uint8_t buf[HISCORES_LEN + 1]; /* one more, to tell a longer file */
    size_t n = fread(buf, 1, sizeof buf, f);
    int bad = ferror(f);
    fclose(f);
    if (bad || n != HISCORES_LEN) {
        snprintf(err, HISCORES_ERR_LEN, bad ? "can't read %s: ignored" : "%s isn't 512 bytes: ignored", path);
        return -1;
    }
    memcpy(adf + HISCORES_SECTOR * 512, buf, HISCORES_LEN);
    return 0;
}

int hiscores_save(const char *path, const uint8_t *adf, char err[HISCORES_ERR_LEN])
{
    /* to a temp file, then over path: a failed write keeps the last table */
    char tmp[HISCORES_ERR_LEN];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    int bad = !f || fwrite(adf + HISCORES_SECTOR * 512, 1, HISCORES_LEN, f) != HISCORES_LEN;
    if ((f && fclose(f)) || bad) {
        remove(tmp);
        snprintf(err, HISCORES_ERR_LEN, "can't save the high scores to %s", path);
        return -1;
    }
#ifdef _WIN32
    remove(path); /* ponytail: Windows' rename won't replace; a crash between loses the file */
#endif
    if (rename(tmp, path)) {
        remove(tmp);
        snprintf(err, HISCORES_ERR_LEN, "can't save the high scores to %s", path);
        return -1;
    }
    return 0;
}
