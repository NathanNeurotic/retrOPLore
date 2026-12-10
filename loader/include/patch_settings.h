#ifndef RETROPLORE_PATCH_SETTINGS_H
#define RETROPLORE_PATCH_SETTINGS_H

#include <stddef.h>
#include <stdint.h>

#define IOPCORE_COMPAT_ALT_READ  0x0001u
#define IOPCORE_COMPAT_0_PSS     0x0002u
#define IOPCORE_COMPAT_EMU_DVDDL 0x0004u
#define IOPCORE_COMPAT_ACCU_READS 0x0008u
#define IOPCORE_ENABLE_POFF      0x0100u
#define IOPCORE_SMB_FORMAT_USBLD 0x0200u

#define RETROPLORE_ISO_MAX_PARTS 10

struct cdvdman_settings_common {
    uint8_t NumParts;
    uint8_t media;
    uint16_t flags;
    uint32_t layer1_start;
    uint8_t DiscID[5];
    uint8_t padding[3];
};

#include "bdm_settings.h"

struct cdvdman_settings_hdd {
    struct cdvdman_settings_common common;
    uint32_t lba_start;
};

struct cdvdman_settings_smb {
    struct cdvdman_settings_common common;
    char filename[80];
    union {
        struct {
            char smb_ip[16];
            uint16_t smb_port;
            char smb_share[32];
            char smb_prefix[32];
            char smb_user[32];
            char smb_password[32];
        } smb;
        uint16_t FIDs[RETROPLORE_ISO_MAX_PARTS];
    } u;
};

struct cdvdman_settings_usb {
    struct cdvdman_settings_common common;
    uint32_t LBAs[RETROPLORE_ISO_MAX_PARTS];
};

/**
 * Scan irx_buf for the 13-byte cdvdman_settings marker and overwrite it with
 * settings (settings_size bytes) if the full struct fits within irx_size.
 *
 * Returns 0 on success, or -1 if arguments are invalid, marker is missing,
 * or match_offset + settings_size exceeds irx_size.
 */
int retroplore_patch_cdvdman_settings(
    void *irx_buf,
    size_t irx_size,
    const void *settings,
    size_t settings_size);

#endif /* RETROPLORE_PATCH_SETTINGS_H */
