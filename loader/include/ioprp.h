#ifndef RETROPLORE_IOPRP_H
#define RETROPLORE_IOPRP_H

#include <stddef.h>

/**
 * Patch a base IOPRP.img buffer in memory by replacing CDVDMAN, CDVDFSV, and
 * EESYNC payloads while copying all other entries verbatim and zero-padding
 * 16-byte alignment gaps.
 *
 * Precondition: base_ioprp MUST have at least 16 zero-initialized tail-padding
 * bytes beyond its file size (for example, cores/shared/IOPRP.img is 244 bytes
 * on disk while its EXTINFO ROMDIR entry specifies 136 bytes starting at
 * offset 112). Callers must pad both embedded and external IOPRP.img buffers
 * by >= 16 zero bytes before calling this function.
 *
 * Returns total patched image size in bytes, or 0 on invalid arguments or
 * when out_cap is insufficient.
 */
unsigned int retroplore_patch_ioprp(
    const void *base_ioprp,
    void *out_buf,
    size_t out_cap,
    const void *cdvdman,
    unsigned int cdvdman_size,
    const void *cdvdfsv,
    unsigned int cdvdfsv_size,
    const void *eesync,
    unsigned int eesync_size);

#endif /* RETROPLORE_IOPRP_H */
