#include "patch_settings.h"

#include <string.h>

/* Verify exact ABI sizes matching compiled 093/093plus IOP cdvdman IRXs. */
typedef char check_common_sz[(sizeof(struct cdvdman_settings_common) == 16) ? 1 : -1];
typedef char check_hdd_sz[(sizeof(struct cdvdman_settings_hdd) == 20) ? 1 : -1];
typedef char check_usb_sz[(sizeof(struct cdvdman_settings_usb) == 56) ? 1 : -1];
typedef char check_smb_sz[(sizeof(struct cdvdman_settings_smb) == 244) ? 1 : -1];

static const uint8_t k_cdvdman_marker[13] = {
    0x69, 0x69,             /* NumParts, media */
    0x34, 0x12,             /* flags = 0x1234 (little-endian) */
    0x39, 0x39, 0x39, 0x39, /* layer1_start = 0x39393939 */
    'B', '0', '0', 'B', 'S' /* DiscID[5] */
};

int retroplore_patch_cdvdman_settings(
    void *irx_buf,
    size_t irx_size,
    const void *settings,
    size_t settings_size)
{
    uint8_t *buf = (uint8_t *)irx_buf;
    size_t i;

    if (!buf || !settings || settings_size == 0u || irx_size < sizeof(k_cdvdman_marker))
        return -1;

    for (i = 0; i <= irx_size - sizeof(k_cdvdman_marker); i++) {
        if (memcmp(buf + i, k_cdvdman_marker, sizeof(k_cdvdman_marker)) == 0) {
            if (settings_size > irx_size - i)
                return -1;
            memcpy(buf + i, settings, settings_size);
            return 0;
        }
    }

    return -1;
}
