#ifndef RETROPLORE_BDM_SETTINGS_H
#define RETROPLORE_BDM_SETTINGS_H

#include <stdint.h>

#define RETROPLORE_BDM_SECTOR_SIZE 512u
#define RETROPLORE_BDM_SECTORS_PER_DISC_SECTOR 4u

/* Included after the profile's cdvdman_settings_common definition. */
struct cdvdman_settings_bdm {
    struct cdvdman_settings_common common;
    uint32_t first_lba;
    uint32_t disc_sectors;
    uint32_t device_id;
    char driver[8];
};

typedef char check_bdm_settings_size[(sizeof(struct cdvdman_settings_bdm) == 36) ? 1 : -1];

#endif
