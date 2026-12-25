#ifndef RETROPLORE_CLI_H
#define RETROPLORE_CLI_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    CORE_093 = 0,
    CORE_093PLUS = 1
} retroplore_core_t;

typedef enum {
    BSD_NONE = 0,
    BSD_USB,
    BSD_ATA,
    BSD_SMB,
    BSD_MX4SIO
} retroplore_bsd_t;

/* ATA DMA modes matching PS2 libhdd */
#define RETROPLORE_DMA_MDMA0 0x20u
#define RETROPLORE_DMA_MDMA1 0x21u
#define RETROPLORE_DMA_MDMA2 0x22u
#define RETROPLORE_DMA_UDMA0 0x40u
#define RETROPLORE_DMA_UDMA1 0x41u
#define RETROPLORE_DMA_UDMA2 0x42u
#define RETROPLORE_DMA_UDMA3 0x43u
#define RETROPLORE_DMA_UDMA4 0x44u

/* Compatibility mode bits matching OPL COMPAT_MODE_1..8 */
#define RETROPLORE_COMPAT_MODE_1 0x01u
#define RETROPLORE_COMPAT_MODE_2 0x02u
#define RETROPLORE_COMPAT_MODE_3 0x04u
#define RETROPLORE_COMPAT_MODE_4 0x08u
#define RETROPLORE_COMPAT_MODE_5 0x10u
#define RETROPLORE_COMPAT_MODE_6 0x20u
#define RETROPLORE_COMPAT_MODE_7 0x40u
#define RETROPLORE_COMPAT_MODE_8 0x80u

/* Disc media types matching cdvdman_settings_common.media */
#define RETROPLORE_MEDIA_UNSET 0x00u
#define RETROPLORE_MEDIA_CD    0x12u
#define RETROPLORE_MEDIA_DVD   0x14u

#define RETROPLORE_MAX_LBAS 10

typedef struct {
    int32_t interlace;
    int32_t mode;
    int32_t ffmd;
    uint64_t display;
    uint64_t syncv;
    uint32_t smode2;
    int32_t dx;
    int32_t dy;
    int32_t k576p;
    int32_t dxdy;
    int32_t fieldfix;
} retroplore_gsm_t;

typedef struct {
    retroplore_core_t core;
    retroplore_bsd_t bsd;
    char dvd[256];
    char elf[64];
    uint32_t compat_mask;
    char mc0[256];
    char mc1[256];
    int logo;
    int dbc;
    char exit_path[32];
    char coredir[256];
    char moddir[256];
    uint32_t lbas[RETROPLORE_MAX_LBAS];
    int lba_count;
    int lba48;
    uint8_t dma_mode;
    int hdd_spindown;
    int hdpro;
    uint8_t media;
    int media_explicit;
    uint32_t layer1;
    int has_discid;
    uint8_t discid[5];
    int is_ul;
    int ul_parts;
    char smb_ip[16];
    uint16_t smb_port;
    char smb_share[32];
    char smb_prefix[32];
    char smb_user[32];
    char smb_pass[32];
    char ps2_ip[16];
    char ps2_nm[16];
    char ps2_gw[16];
    uint8_t eth_mode;
    int gsm_enabled;
    retroplore_gsm_t gsm;
    int gsm_count;
} retroplore_opts_t;

int retroplore_parse_cli(int argc, char **argv, retroplore_opts_t *out, char *errbuf, size_t errlen);

/* Return the path relative to the MX4SIO volume and an explicit mass slot, or -1 for auto selection. */
const char *retroplore_mx4sio_path(const char *dvd, int *slot);

int retroplore_parse_smb_dvd_path(
    const char *dvd,
    int is_ul,
    const char *cli_prefix,
    char *out_prefix,
    size_t prefix_cap,
    uint8_t *out_media,
    char *out_filename,
    size_t fn_cap,
    char *errbuf,
    size_t errlen);

int retroplore_parse_pfs_path(
    const char *path,
    char *out_part,
    size_t part_cap,
    char *out_rel,
    size_t rel_cap);

#endif /* RETROPLORE_CLI_H */
