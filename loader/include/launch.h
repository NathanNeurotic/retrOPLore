#ifndef RETROPLORE_LAUNCH_H
#define RETROPLORE_LAUNCH_H

#include "cli.h"
#include "external_driver.h"

#include <stddef.h>

/**
 * Launch Official OPL 0.9.3 (d3cf63262) ee_core and IOP modules.
 * Does not return on success (transfers control via ExecPS2).
 * On failure, populates errbuf and returns nonzero cleanly.
 */
int retroplore_launch_093(
    const retroplore_opts_t *opts,
    const void *cdvdman_settings,
    size_t settings_size,
    const void *mcemu_irx,
    unsigned int mcemu_size,
    const retroplore_external_driver_t *driver,
    char *errbuf,
    size_t errlen);

/**
 * Launch OPL 0.9.3+ (3dca735ec) ee_core and IOP modules.
 * Does not return on success (transfers control via ExecPS2).
 * On failure, populates errbuf and returns nonzero cleanly.
 */
int retroplore_launch_093plus(
    const retroplore_opts_t *opts,
    const void *cdvdman_settings,
    size_t settings_size,
    const void *mcemu_irx,
    unsigned int mcemu_size,
    const retroplore_external_driver_t *driver,
    char *errbuf,
    size_t errlen);

#endif /* RETROPLORE_LAUNCH_H */
