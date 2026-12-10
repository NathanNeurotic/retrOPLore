#ifndef RETROPLORE_ARGV_FMT_H
#define RETROPLORE_ARGV_FMT_H

#include "cli.h"

#include <stddef.h>

/* EE ExecPS2 / crt0.s _args string payload capacity (bytes including NULs). */
#define RETROPLORE_EXECPS2_ARGS_MAX 256u

/**
 * Format ee_core argv for Official OPL 0.9.3 (VMC=1, GSM=1, CHEAT=1).
 * Populates argv_out[0..4] pointing into pool and sets argv_out[5] = NULL.
 * Returns argc (5) on success, or -1 on invalid input or pool overflow.
 */
int retroplore_format_093_argv(
    const retroplore_opts_t *opts,
    unsigned int mod_start,
    unsigned int mod_end,
    char *argv_out[6],
    char *pool,
    size_t pool_cap);

/**
 * Format ee_core argv for OPL 0.9.3+ 3dca735ec (VMC=1, GSM=1, CHEAT=1, no PADEMU).
 * Populates argv_out[0..6] (or 0..7 when opts->logo is set) pointing into pool.
 * Returns argc (7 without -logo, 8 with -logo) on success, or -1 on error.
 */
int retroplore_format_093plus_argv(
    const retroplore_opts_t *opts,
    unsigned int eeload_copy,
    unsigned int init_user_mem,
    unsigned int mod_start,
    unsigned int mod_end,
    char *argv_out[8],
    char *pool,
    size_t pool_cap);

#endif /* RETROPLORE_ARGV_FMT_H */
