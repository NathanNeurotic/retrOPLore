#ifndef RETROPLORE_COREDIR_H
#define RETROPLORE_COREDIR_H

#include "cli.h"

#include <stddef.h>

/**
 * Initialize any storage/filesystem stack needed by opts->coredir
 * (host:, mass:, hdd0:<part>:pfs:, pfs0:, smb:, mc0:/mc1:) without
 * double-loading IRXs already loaded by storage resolvers.
 * No-op returning 0 when opts->coredir is empty.
 */
int retroplore_coredir_init(const retroplore_opts_t *opts, char *errbuf, size_t errlen);

/* Mount a USB or memory-card module directory, or use the active host device. */
int retroplore_moddir_init(const char *path, char *errbuf, size_t errlen);

/**
 * Tear down mounts/shares opened by retroplore_coredir_init (e.g. pfs0: unmount
 * or smb0: share logoff) before handoff. Safe to call when unused.
 */
void retroplore_coredir_shutdown(void);

/**
 * Resolve a core binary from coredir/<filename>, falling back to
 * (fallback_ptr, fallback_size) when coredir is empty or the override file is
 * missing. Loaded override buffers are heap-allocated with >= 16 trailing zero
 * bytes so IOPRP.img tail-padding preconditions hold; *out_owned is set to 1
 * when the caller must free(*out_ptr), or 0 for embedded fallbacks.
 *
 * Returns 0 on success (override loaded or embedded fallback used), nonzero on
 * fatal read/allocation error.
 */
int retroplore_coredir_resolve_blob(
    const char *coredir,
    const char *filename,
    const void *fallback_ptr,
    unsigned int fallback_size,
    void **out_ptr,
    unsigned int *out_size,
    int *out_owned);

#endif /* RETROPLORE_COREDIR_H */
