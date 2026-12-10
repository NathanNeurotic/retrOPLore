#ifndef RETROPLORE_RESOLVE_VMC_H
#define RETROPLORE_RESOLVE_VMC_H

#include "cli.h"

#include <stddef.h>
#include <stdint.h>

#define RETROPLORE_VMC_MARKER_SLOT0 0xC0DEFAC0u
#define RETROPLORE_VMC_MARKER_SLOT1 0xC0DEFAC1u

#define RETROPLORE_VMC_MAGIC        "Sony PS2 Memory Card Format "
#define RETROPLORE_VMC_MAGIC_LEN    28u

#define RETROPLORE_VMC_MAX_HDD_PARTS  5
#define RETROPLORE_VMC_MAX_HDD_BLOCKS 10

typedef struct {
    uint16_t page_size;
    uint16_t block_size;
    uint32_t card_size;
} retroplore_vmc_spec_t;

typedef struct {
    uint8_t magic[40];
    uint16_t page_size;
    uint16_t pages_per_cluster;
    uint16_t pages_per_block;
    uint16_t unused0;
    uint32_t clusters_per_card;
    uint32_t first_allocatable;
    uint32_t last_allocatable;
    uint32_t root_cluster;
    uint32_t backup_block1;
    uint32_t backup_block2;
    uint8_t unused1[8];
    uint32_t indir_fat_clusters[32];
    uint32_t bad_block_list[32];
    uint8_t mc_type;
    uint8_t mc_flag;
    uint16_t unused2;
    uint32_t cluster_size;
    uint32_t unused3;
    uint32_t size_in_megs;
    uint32_t unused4;
    uint8_t unused5[12];
    uint32_t max_used;
    uint8_t unused6[8];
    uint32_t unused7;
    uint8_t unused8[128];
} retroplore_vmc_superblock_t;

typedef struct {
    int32_t active;
    uint32_t start_sector;
    int32_t flags;
    retroplore_vmc_spec_t specs;
} retroplore_usb_vmc_infos_t;

typedef struct {
    uint32_t start;
    uint32_t length;
} retroplore_hdd_apa_part_t;

typedef struct {
    uint32_t number;
    uint16_t subpart;
    uint16_t count;
} retroplore_hdd_pfs_block_t;

typedef struct {
    int32_t active;
    retroplore_hdd_apa_part_t parts[RETROPLORE_VMC_MAX_HDD_PARTS];
    retroplore_hdd_pfs_block_t blocks[RETROPLORE_VMC_MAX_HDD_BLOCKS];
    int32_t flags;
    retroplore_vmc_spec_t specs;
} retroplore_hdd_vmc_infos_t;

typedef struct {
    int32_t active;
    char fname[64];
    uint16_t fid;
    int32_t flags;
    retroplore_vmc_spec_t specs;
} retroplore_smb_vmc_infos_t;

/**
 * Return 1 if VMC path targets the same storage backend as bsd, else 0.
 */
int retroplore_vmc_is_same_device(retroplore_bsd_t bsd, const char *path);

/**
 * Validate a 512-byte PS2 Memory Card superblock and file size.
 * Populates out_flags and out_specs and returns 0 on success, or -1 on error.
 */
int retroplore_vmc_validate_superblock(
    const void *buf,
    size_t len,
    uint64_t file_size,
    int32_t *out_flags,
    retroplore_vmc_spec_t *out_specs);

/**
 * Validate HDD PFS extent table (non-empty, within nsub, count > 0, and
 * summed blocks * 16 pages >= card_size) so truncated extents never map to ATA LBA 0.
 * Returns 0 on success, -1 on error.
 */
int retroplore_vmc_validate_hdd_extents(
    const retroplore_hdd_pfs_block_t *blocks,
    size_t num_extents,
    uint32_t nsub,
    uint32_t card_size);

/**
 * Format a USB VMC path into "mass0:/..." form.
 * Returns 0 on success, -1 on invalid/cross-device/oversized path.
 */
int retroplore_vmc_format_usb_path(
    const char *path,
    char *out_path,
    size_t out_cap);

/**
 * Format an SMB VMC path into share-relative backslash path for smb_vmc_infos_t.fname,
 * prepending smb_prefix if non-empty and not already present.
 * Returns 0 on success, -1 on invalid/cross-device/oversized path.
 */
int retroplore_vmc_format_smb_fname(
    const char *path,
    const char *smb_prefix,
    char *out_fname,
    size_t fname_cap);

/**
 * Patch a single VMC slot marker (0xC0DEFAC0 for slot 0, 0xC0DEFAC1 for slot 1)
 * inside mcemu_irx using a 4-byte aligned scan.
 * Returns 0 on success, -1 if marker missing or out of bounds.
 */
int retroplore_patch_mcemu_slot(
    void *mcemu_irx,
    size_t mcemu_size,
    int slot,
    const void *vmc_infos,
    size_t infos_size);

/**
 * Patch both VMC slots inside mcemu_irx.
 * Passing NULL for an inactive slot writes an all-zero struct (active = 0)
 * so the nonzero 0xC0DEFAC0/0xC0DEFAC1 marker is always cleared.
 * Returns 0 on success, -1 on failure.
 */
int retroplore_patch_mcemu(
    void *mcemu_irx,
    size_t mcemu_size,
    const void *slot0_infos,
    const void *slot1_infos,
    size_t infos_size);

/**
 * PS2-side VMC resolver: inspects -mc0= / -mc1= on the active -bsd= backend,
 * validates superblocks and contiguity/extents, and patches mcemu_irx.
 * Missing, fragmented, oversized, or cross-device cards warn and are skipped.
 * Sets *out_active_slots to a bitmask of active slots (bit 0 = slot 0, bit 1 = slot 1).
 * Returns 0 on completion (even if slots were skipped), or -1 on fatal patching/arg error.
 */
int retroplore_resolve_vmc(
    const retroplore_opts_t *opts,
    void *mcemu_irx,
    size_t mcemu_size,
    int *out_active_slots);

#endif /* RETROPLORE_RESOLVE_VMC_H */
