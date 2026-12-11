#ifndef RETROPLORE_RESOLVERS_H
#define RETROPLORE_RESOLVERS_H

#include "cli.h"
#include "external_driver.h"

#include <stddef.h>

/* Resolve USB ISO or -ul split parts into struct cdvdman_settings_usb.
 * Populates opts->elf, opts->media, and opts->layer1 when auto-probed.
 * Returns 0 on success, nonzero on failure with message in errbuf. */
int retroplore_resolve_usb(
    retroplore_opts_t *opts,
    void *settings_out,
    size_t settings_cap,
    char *errbuf,
    size_t errlen);

/* Stage the external IRX and resolve a contiguous MX4SIO image into BDM settings. */
struct cdvdman_settings_bdm;
int retroplore_resolve_mx4sio(
    retroplore_opts_t *opts,
    struct cdvdman_settings_bdm *settings,
    retroplore_external_driver_t *driver,
    char *errbuf,
    size_t errlen);

/* Resolve HDD APA/HDL partition or -hdpro fast-path into struct cdvdman_settings_hdd.
 * Populates opts->elf, opts->lba48, and opts->layer1 when probed.
 * Returns 0 on success, nonzero on failure with message in errbuf. */
int retroplore_resolve_hdd(
    retroplore_opts_t *opts,
    void *settings_out,
    size_t settings_cap,
    char *errbuf,
    size_t errlen);

/* Resolve SMBv1 ISO or -ul parts into struct cdvdman_settings_smb.
 * Populates opts->elf, opts->media, opts->layer1, and opts->ul_parts when probed.
 * Returns 0 on success, nonzero on failure with message in errbuf. */
int retroplore_resolve_smb(
    retroplore_opts_t *opts,
    void *settings_out,
    size_t settings_cap,
    char *errbuf,
    size_t errlen);

#endif /* RETROPLORE_RESOLVERS_H */
