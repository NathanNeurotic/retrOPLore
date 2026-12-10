#ifndef RETROPLORE_ISO_META_H
#define RETROPLORE_ISO_META_H

#include <stddef.h>
#include <stdint.h>

/* Read `count` 2048-byte sectors starting at `lsn` into `buf`.
 * Returns 0 on success, nonzero on error. */
typedef int (*iso_read_sectors_fn)(void *ctx, uint32_t lsn, uint32_t count, void *buf);

/* Probe ISO9660 PVD (LSN 16), SYSTEM.CNF BOOT2 entry, media type, and DVD9 Layer-1 start.
 * Returns 0 on success, nonzero on error. */
int retroplore_probe_iso_meta(
    iso_read_sectors_fn reader,
    void *ctx,
    uint32_t total_sectors,
    char *out_startup,
    size_t startup_cap,
    uint8_t *out_media,
    uint32_t *out_layer1,
    uint8_t out_discid[5]);

#endif /* RETROPLORE_ISO_META_H */
