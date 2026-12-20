#ifndef HISCORES_H
#define HISCORES_H

#include <stdint.h>

/* The high-score table between sessions, as FS-UAE's .sdf overlay keeps it
   for the original: the 512 bytes of the sector the game saves it to, in a
   file of their own (the playable frontend's hiscores.sdf). The ADF file is
   never written; its bytes in memory are, so the session's later reads see
   the save. No SDL: stdio only. */

#define HISCORES_SECTOR 0x6DF
#define HISCORES_LEN 512 /* the sector's bytes */
#define HISCORES_ERR_LEN 512

/* path's 512 bytes over adf's sector. 0, or 1 with no file (adf as it was),
   or -1 if it isn't 512 bytes or can't be read (adf as it was, err says). */
int hiscores_load(const char *path, uint8_t *adf, char err[HISCORES_ERR_LEN]);
/* adf's sector to path. 0, or -1 with the reason in err. */
int hiscores_save(const char *path, const uint8_t *adf, char err[HISCORES_ERR_LEN]);

#endif
