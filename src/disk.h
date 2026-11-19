/* Reading the Rodland disk: packs stored on raw tracks. */
#ifndef RODLAND_DISK_H
#define RODLAND_DISK_H

#include <stddef.h>
#include <stdint.h>

enum {
    DISK_ERR_FORMAT = -1, /* no pack header, or sizes don't fit the buffers */
    DISK_ERR_DATA = -2    /* stream doesn't decode to exactly the stated size */
};

/* "RNC\1", unpacked size, packed size; all big-endian. Despite the magic this
   is not ProPack's Huffman method 1, and there are no CRCs. */
#define PACK_HEADER_SIZE 12
#define PACK_MAGIC 0x524E4301u
/* No pack can unpack to more than the 512 KB of chip RAM. */
#define PACK_MAX_UNPACKED 0x80000u
#define DISK_MAX_PACKS 64
/* The CSL cracktro starts here; nothing past it is part of the game. */
#define DISK_CRACKTRO_OFFSET 0xD6800

typedef struct {
    uint32_t offset;        /* byte offset of the pack header on the disk */
    uint32_t packed_size;   /* excluding the header */
    uint32_t unpacked_size;
} DiskPack;

/* Unpacks the pack at `in`. Returns the unpacked size or a DISK_ERR_*. */
long disk_unpack(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap);

/* Finds sector-aligned pack headers before the cracktro, in disk order,
   skipping any whose unpacked size exceeds PACK_MAX_UNPACKED.
   The first is the main image. Returns the number found (at most max). */
int disk_scan(const uint8_t *adf, size_t len, DiskPack *packs, int max);

#endif
