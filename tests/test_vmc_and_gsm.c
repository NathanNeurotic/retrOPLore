#include "argv_fmt.h"
#include "cli.h"
#include "resolve_vmc.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_tests_run = 0;
static int g_tests_failed = 0;

#define ASSERT_TRUE(cond)                                                       \
    do {                                                                        \
        if (!(cond)) {                                                          \
            fprintf(stderr, "FAIL %s:%d: assertion failed: %s\n",               \
                    __FILE__, __LINE__, #cond);                                 \
            return 1;                                                           \
        }                                                                       \
    } while (0)

#define ASSERT_EQ_INT(expected, actual)                                         \
    do {                                                                        \
        long long _e = (long long)(expected);                                   \
        long long _a = (long long)(actual);                                     \
        if (_e != _a) {                                                         \
            fprintf(stderr, "FAIL %s:%d: expected %lld, got %lld (%s)\n",       \
                    __FILE__, __LINE__, _e, _a, #actual);                       \
            return 1;                                                           \
        }                                                                       \
    } while (0)

#define ASSERT_EQ_U32(expected, actual)                                         \
    do {                                                                        \
        unsigned long _e = (unsigned long)(expected);                           \
        unsigned long _a = (unsigned long)(actual);                             \
        if (_e != _a) {                                                         \
            fprintf(stderr, "FAIL %s:%d: expected 0x%lx, got 0x%lx (%s)\n",     \
                    __FILE__, __LINE__, _e, _a, #actual);                       \
            return 1;                                                           \
        }                                                                       \
    } while (0)

#define ASSERT_STREQ(expected, actual)                                          \
    do {                                                                        \
        const char *_e = (expected);                                            \
        const char *_a = (actual);                                              \
        if (!_a || strcmp(_e, _a) != 0) {                                       \
            fprintf(stderr, "FAIL %s:%d: expected \"%s\", got \"%s\" (%s)\n",   \
                    __FILE__, __LINE__, _e, _a ? _a : "(null)", #actual);       \
            return 1;                                                           \
        }                                                                       \
    } while (0)

#define RUN_TEST(fn)                                                            \
    do {                                                                        \
        g_tests_run++;                                                          \
        if ((fn)() != 0) {                                                      \
            g_tests_failed++;                                                   \
            fprintf(stderr, "  -> in %s\n", #fn);                               \
        }                                                                       \
    } while (0)

static uint8_t *read_file_alloc(const char *path, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;

    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_size = (size_t)sz;
    return buf;
}

static ptrdiff_t find_u32_aligned(const uint8_t *buf, size_t size, uint32_t value)
{
    size_t i;

    for (i = 0u; i + 4u <= size; i += 4u) {
        uint32_t w = (uint32_t)buf[i] |
                     ((uint32_t)buf[i + 1u] << 8) |
                     ((uint32_t)buf[i + 2u] << 16) |
                     ((uint32_t)buf[i + 3u] << 24);
        if (w == value)
            return (ptrdiff_t)i;
    }
    return -1;
}

static int test_vmc_struct_layouts(void)
{
    ASSERT_EQ_INT(8, sizeof(retroplore_vmc_spec_t));
    ASSERT_EQ_INT(512, sizeof(retroplore_vmc_superblock_t));
    ASSERT_EQ_INT(20, sizeof(retroplore_usb_vmc_infos_t));
    ASSERT_EQ_INT(136, sizeof(retroplore_hdd_vmc_infos_t));
    ASSERT_EQ_INT(84, sizeof(retroplore_smb_vmc_infos_t));

    ASSERT_EQ_INT(40, offsetof(retroplore_vmc_superblock_t, page_size));
    ASSERT_EQ_INT(42, offsetof(retroplore_vmc_superblock_t, pages_per_cluster));
    ASSERT_EQ_INT(44, offsetof(retroplore_vmc_superblock_t, pages_per_block));
    ASSERT_EQ_INT(48, offsetof(retroplore_vmc_superblock_t, clusters_per_card));
    ASSERT_EQ_INT(336, offsetof(retroplore_vmc_superblock_t, mc_type));
    ASSERT_EQ_INT(337, offsetof(retroplore_vmc_superblock_t, mc_flag));

    ASSERT_EQ_INT(0, offsetof(retroplore_usb_vmc_infos_t, active));
    ASSERT_EQ_INT(4, offsetof(retroplore_usb_vmc_infos_t, start_sector));
    ASSERT_EQ_INT(8, offsetof(retroplore_usb_vmc_infos_t, flags));
    ASSERT_EQ_INT(12, offsetof(retroplore_usb_vmc_infos_t, specs));

    ASSERT_EQ_INT(0, offsetof(retroplore_hdd_vmc_infos_t, active));
    ASSERT_EQ_INT(4, offsetof(retroplore_hdd_vmc_infos_t, parts));
    ASSERT_EQ_INT(44, offsetof(retroplore_hdd_vmc_infos_t, blocks));
    ASSERT_EQ_INT(124, offsetof(retroplore_hdd_vmc_infos_t, flags));
    ASSERT_EQ_INT(128, offsetof(retroplore_hdd_vmc_infos_t, specs));

    ASSERT_EQ_INT(0, offsetof(retroplore_smb_vmc_infos_t, active));
    ASSERT_EQ_INT(4, offsetof(retroplore_smb_vmc_infos_t, fname));
    ASSERT_EQ_INT(68, offsetof(retroplore_smb_vmc_infos_t, fid));
    ASSERT_EQ_INT(72, offsetof(retroplore_smb_vmc_infos_t, flags));
    ASSERT_EQ_INT(76, offsetof(retroplore_smb_vmc_infos_t, specs));
    return 0;
}

static int verify_mcemu_irx_pair(
    const char *path,
    const void *s0_active,
    const void *s1_active,
    size_t infos_size)
{
    size_t sz = 0;
    uint8_t *orig = read_file_alloc(path, &sz);
    uint8_t *patched = read_file_alloc(path, &sz);
    uint8_t zeros[136];
    ptrdiff_t off0;
    ptrdiff_t off1;

    ASSERT_TRUE(orig != NULL && patched != NULL);
    ASSERT_TRUE(infos_size <= sizeof(zeros));
    memset(zeros, 0, sizeof(zeros));

    off0 = find_u32_aligned(orig, sz, RETROPLORE_VMC_MARKER_SLOT0);
    off1 = find_u32_aligned(orig, sz, RETROPLORE_VMC_MARKER_SLOT1);
    ASSERT_TRUE(off0 >= 0 && off1 >= 0);
    ASSERT_EQ_INT((ptrdiff_t)infos_size, off1 - off0);
    ASSERT_TRUE((size_t)off1 + infos_size <= sz);

    /* Case A: slot 0 active, slot 1 inactive (must clear 0xC0DEFAC1 to active=0!) */
    memcpy(patched, orig, sz);
    ASSERT_EQ_INT(0, retroplore_patch_mcemu(patched, sz, s0_active, NULL, infos_size));
    ASSERT_TRUE(memcmp(orig, patched, (size_t)off0) == 0);
    ASSERT_TRUE(memcmp(patched + off0, s0_active, infos_size) == 0);
    ASSERT_TRUE(memcmp(patched + off1, zeros, infos_size) == 0);
    ASSERT_TRUE(memcmp(orig + off1 + infos_size,
                       patched + off1 + infos_size,
                       sz - ((size_t)off1 + infos_size)) == 0);
    ASSERT_EQ_INT(-1, find_u32_aligned(patched, sz, RETROPLORE_VMC_MARKER_SLOT0));
    ASSERT_EQ_INT(-1, find_u32_aligned(patched, sz, RETROPLORE_VMC_MARKER_SLOT1));

    /* Case B: slot 0 inactive (must clear 0xC0DEFAC0 to active=0!), slot 1 active */
    memcpy(patched, orig, sz);
    ASSERT_EQ_INT(0, retroplore_patch_mcemu(patched, sz, NULL, s1_active, infos_size));
    ASSERT_TRUE(memcmp(patched + off0, zeros, infos_size) == 0);
    ASSERT_TRUE(memcmp(patched + off1, s1_active, infos_size) == 0);
    ASSERT_EQ_INT(-1, find_u32_aligned(patched, sz, RETROPLORE_VMC_MARKER_SLOT0));
    ASSERT_EQ_INT(-1, find_u32_aligned(patched, sz, RETROPLORE_VMC_MARKER_SLOT1));

    /* Case C: both slots active */
    memcpy(patched, orig, sz);
    ASSERT_EQ_INT(0, retroplore_patch_mcemu(patched, sz, s0_active, s1_active, infos_size));
    ASSERT_TRUE(memcmp(patched + off0, s0_active, infos_size) == 0);
    ASSERT_TRUE(memcmp(patched + off1, s1_active, infos_size) == 0);

    free(orig);
    free(patched);
    return 0;
}

static int test_patch_real_mcemu_irxs(void)
{
    retroplore_usb_vmc_infos_t usb0, usb1;
    retroplore_hdd_vmc_infos_t hdd0, hdd1;
    retroplore_smb_vmc_infos_t smb0, smb1;

    memset(&usb0, 0, sizeof(usb0));
    usb0.active = 1;
    usb0.start_sector = 0x00112233u;
    usb0.flags = 0x12B;
    usb0.specs.page_size = 512u;
    usb0.specs.block_size = 16u;
    usb0.specs.card_size = 16384u;

    usb1 = usb0;
    usb1.start_sector = 0x00445566u;

    memset(&hdd0, 0, sizeof(hdd0));
    hdd0.active = 1;
    hdd0.parts[0].start = 0x00200000u;
    hdd0.parts[0].length = 0x00040000u;
    hdd0.blocks[0].number = 0x10u;
    hdd0.blocks[0].subpart = 0u;
    hdd0.blocks[0].count = 0x400u;
    hdd0.flags = 0x12B;
    hdd0.specs.page_size = 512u;
    hdd0.specs.block_size = 16u;
    hdd0.specs.card_size = 16384u;

    hdd1 = hdd0;
    hdd1.blocks[0].number = 0x80u;

    memset(&smb0, 0, sizeof(smb0));
    smb0.active = 1;
    strcpy(smb0.fname, "VMC\\slot0.bin");
    smb0.fid = 0xFFFFu;
    smb0.flags = 0x12B;
    smb0.specs.page_size = 512u;
    smb0.specs.block_size = 16u;
    smb0.specs.card_size = 16384u;

    smb1 = smb0;
    strcpy(smb1.fname, "PS2\\VMC\\slot1.bin");

    ASSERT_EQ_INT(0, verify_mcemu_irx_pair("build-gcc/bin/usb_mcemu_093.irx", &usb0, &usb1, sizeof(usb0)));
    ASSERT_EQ_INT(0, verify_mcemu_irx_pair("build-gcc/bin/usb_mcemu_093plus.irx", &usb0, &usb1, sizeof(usb0)));
    ASSERT_EQ_INT(0, verify_mcemu_irx_pair("build-gcc/bin/hdd_mcemu_093.irx", &hdd0, &hdd1, sizeof(hdd0)));
    ASSERT_EQ_INT(0, verify_mcemu_irx_pair("build-gcc/bin/hdd_mcemu_093plus.irx", &hdd0, &hdd1, sizeof(hdd0)));
    ASSERT_EQ_INT(0, verify_mcemu_irx_pair("build-gcc/bin/smb_mcemu_093.irx", &smb0, &smb1, sizeof(smb0)));
    ASSERT_EQ_INT(0, verify_mcemu_irx_pair("build-gcc/bin/smb_mcemu_093plus.irx", &smb0, &smb1, sizeof(smb0)));

    return 0;
}

static int test_patch_mcemu_error_cases(void)
{
    uint8_t buf[64];
    uint8_t snap[64];
    retroplore_usb_vmc_infos_t usb;

    memset(&usb, 0, sizeof(usb));
    usb.active = 1;

    memset(buf, 0x5A, sizeof(buf));
    ASSERT_EQ_INT(-1, retroplore_patch_mcemu_slot(buf, sizeof(buf), 0, &usb, sizeof(usb)));
    ASSERT_EQ_INT(-1, retroplore_patch_mcemu_slot(buf, sizeof(buf), 2, &usb, sizeof(usb)));

    /* Truncated: marker at offset 48, needs 20 bytes (48 + 20 = 68 > 64). */
    buf[48] = 0xC0u;
    buf[49] = 0xFAu;
    buf[50] = 0xDEu;
    buf[51] = 0xC0u;
    memcpy(snap, buf, sizeof(buf));
    ASSERT_EQ_INT(-1, retroplore_patch_mcemu_slot(buf, sizeof(buf), 0, &usb, sizeof(usb)));
    ASSERT_TRUE(memcmp(buf, snap, sizeof(buf)) == 0);

    ASSERT_EQ_INT(-1, retroplore_patch_mcemu(NULL, 64, &usb, NULL, sizeof(usb)));
    ASSERT_EQ_INT(-1, retroplore_patch_mcemu(buf, sizeof(buf), &usb, NULL, 0u));
    return 0;
}

static int test_cross_device_checks(void)
{
    /* BSD_USB */
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_USB, "mass:/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_USB, "mass0:/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_USB, "MASS0:/vmc/card.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_USB, "/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_USB, "VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, "pfs0:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, "hdd0:+OPL:pfs:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, "smb:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, "mc0:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, "mc1:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, "host:VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, "mass:/"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, ""));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_USB, NULL));

    /* BSD_ATA */
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_ATA, "hdd0:+OPL:pfs:/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_ATA, "hdd0:PP.VMC:pfs0:/card.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_ATA, "pfs0:/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_ATA, "pfs:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_ATA, "mass:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_ATA, "smb:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_ATA, "mc0:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_ATA, "host:VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_ATA, "/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_ATA, "pfs0:/"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_ATA, "hdd0:+OPL:pfs:/"));

    /* BSD_SMB */
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_SMB, "smb:/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_SMB, "smb0:/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_SMB, "SMB:/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_SMB, "/VMC/0.bin"));
    ASSERT_EQ_INT(1, retroplore_vmc_is_same_device(BSD_SMB, "VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_SMB, "mass:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_SMB, "pfs0:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_SMB, "hdd0:+OPL:pfs:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_SMB, "mc0:/VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_SMB, "host:VMC/0.bin"));
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_SMB, "smb:/"));

    /* BSD_NONE */
    ASSERT_EQ_INT(0, retroplore_vmc_is_same_device(BSD_NONE, "mass:/VMC/0.bin"));
    return 0;
}

static int test_superblock_validation(void)
{
    retroplore_vmc_superblock_t sb;
    retroplore_vmc_spec_t spec;
    int32_t flags = 0;
    const uint64_t sz_8mb = 8ULL * 1024ULL * 1024ULL;

    memset(&sb, 0, sizeof(sb));
    memcpy(sb.magic, "Sony PS2 Memory Card Format 1.2.0.0", 35u);
    sb.page_size = 512u;
    sb.pages_per_cluster = 2u;
    sb.pages_per_block = 16u;
    sb.clusters_per_card = 8192u;
    sb.mc_type = 0x02u;
    sb.mc_flag = 0x2Bu;

    ASSERT_EQ_INT(0, retroplore_vmc_validate_superblock(&sb, sizeof(sb), sz_8mb, &flags, &spec));
    ASSERT_EQ_U32(0x12Bu, (uint32_t)flags);
    ASSERT_EQ_U32(512u, spec.page_size);
    ASSERT_EQ_U32(16u, spec.block_size);
    ASSERT_EQ_U32(16384u, spec.card_size);

    /* Invalid magic */
    sb.magic[0] = 'X';
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_superblock(&sb, sizeof(sb), sz_8mb, &flags, &spec));
    sb.magic[0] = 'S';

    /* Wrong mc_type (e.g. PS1 = 1) */
    sb.mc_type = 1u;
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_superblock(&sb, sizeof(sb), sz_8mb, &flags, &spec));
    sb.mc_type = 2u;

    /* Truncated / wrong file size */
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_superblock(&sb, sizeof(sb), sz_8mb - 512ULL, &flags, &spec));
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_superblock(&sb, sizeof(sb), 0ULL, &flags, &spec));

    /* Short superblock buffer */
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_superblock(&sb, 511u, sz_8mb, &flags, &spec));

    /* Invalid geometry (page_size == 0 or > 512) */
    sb.page_size = 0u;
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_superblock(&sb, sizeof(sb), 0ULL, &flags, &spec));
    sb.page_size = 1024u;
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_superblock(&sb, sizeof(sb), sz_8mb * 2ULL, &flags, &spec));

    return 0;
}

static int test_hdd_extent_validation(void)
{
    retroplore_hdd_pfs_block_t blocks[RETROPLORE_VMC_MAX_HDD_BLOCKS];

    memset(blocks, 0, sizeof(blocks));
    blocks[0].number = 0x10u;
    blocks[0].subpart = 0u;
    blocks[0].count = 1024u; /* 1024 * 16 = 16384 pages (8 MiB) */
    ASSERT_EQ_INT(0, retroplore_vmc_validate_hdd_extents(blocks, 1u, 0u, 16384u));

    /* Split across two extents and subpartition 1 */
    blocks[0].count = 512u;
    blocks[1].number = 0x20u;
    blocks[1].subpart = 1u;
    blocks[1].count = 512u;
    ASSERT_EQ_INT(0, retroplore_vmc_validate_hdd_extents(blocks, 2u, 1u, 16384u));

    /* Truncated extents (< card_size) must be rejected so ATA LBA 0 is never hit */
    blocks[1].count = 511u;
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_hdd_extents(blocks, 2u, 1u, 16384u));

    /* Zero-count extent must be rejected */
    blocks[1].count = 0u;
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_hdd_extents(blocks, 2u, 1u, 8192u));

    /* Out-of-range subpart must be rejected */
    blocks[1].count = 512u;
    blocks[1].subpart = 2u;
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_hdd_extents(blocks, 2u, 1u, 16384u));

    /* Empty or null extent list */
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_hdd_extents(blocks, 0u, 1u, 16384u));
    ASSERT_EQ_INT(-1, retroplore_vmc_validate_hdd_extents(NULL, 1u, 1u, 16384u));

    return 0;
}

static int test_vmc_path_formatting(void)
{
    char out[128];

    ASSERT_EQ_INT(0, retroplore_vmc_format_usb_path("mass:/VMC/slot0.bin", out, sizeof(out)));
    ASSERT_STREQ("mass0:/VMC/slot0.bin", out);

    ASSERT_EQ_INT(0, retroplore_vmc_format_usb_path("mass0:\\VMC\\slot0.bin", out, sizeof(out)));
    ASSERT_STREQ("mass0:/VMC/slot0.bin", out);

    ASSERT_EQ_INT(0, retroplore_vmc_format_usb_path("/VMC/slot0.bin", out, sizeof(out)));
    ASSERT_STREQ("mass0:/VMC/slot0.bin", out);

    ASSERT_EQ_INT(-1, retroplore_vmc_format_usb_path("pfs0:/VMC/slot0.bin", out, sizeof(out)));

    ASSERT_EQ_INT(0, retroplore_vmc_format_smb_fname("smb:/VMC/slot0.bin", "", out, 64u));
    ASSERT_STREQ("VMC\\slot0.bin", out);

    ASSERT_EQ_INT(0, retroplore_vmc_format_smb_fname("smb0:/VMC/slot0.bin", "PS2", out, 64u));
    ASSERT_STREQ("PS2\\VMC\\slot0.bin", out);

    /* Already prefixed: do not double-prepend */
    ASSERT_EQ_INT(0, retroplore_vmc_format_smb_fname("/PS2/VMC/slot0.bin", "PS2", out, 64u));
    ASSERT_STREQ("PS2\\VMC\\slot0.bin", out);

    ASSERT_EQ_INT(0, retroplore_vmc_format_smb_fname("/ps2/VMC/slot0.bin", "PS2", out, 64u));
    ASSERT_STREQ("ps2\\VMC\\slot0.bin", out);

    ASSERT_EQ_INT(0, retroplore_vmc_format_smb_fname("VMC/slot0.bin", "/SUB/DIR/", out, 64u));
    ASSERT_STREQ("SUB\\DIR\\VMC\\slot0.bin", out);

    /* Overflow >= 64 bytes */
    ASSERT_EQ_INT(-1, retroplore_vmc_format_smb_fname(
                         "VMC/this_is_a_very_long_virtual_memory_card_filename_that_exceeds_limit.bin",
                         "PS2", out, 64u));

    return 0;
}

static int test_gsm_093_vs_093plus_end_to_end(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    char *argv093[6];
    char *argvplus[8];
    char pool[512];
    int argc;

    /* 8-field -gsm= + VMC paths on 093 -> 8-field GSM argv */
    {
        char *cli[] = {
            "retroplore", "-core=093", "-bsd=usb", "-dvd=mass:/DVD/GAME.ISO",
            "-elf=SLUS_200.62", "-mc0=mass:/VMC/0.bin", "-mc1=mass:/VMC/1.bin",
            "-gsm=0:2:1:0x000DF9FF01820190:0x8000000000000001:3:-10:20"
        };
        ASSERT_EQ_INT(0, retroplore_parse_cli(8, cli, &opts, err, sizeof(err)));
        ASSERT_STREQ("mass:/VMC/0.bin", opts.mc0);
        ASSERT_STREQ("mass:/VMC/1.bin", opts.mc1);
        argc = retroplore_format_093_argv(&opts, 0x00097000u, 0x000C0000u, argv093, pool, sizeof(pool));
        ASSERT_EQ_INT(5, argc);
        ASSERT_STREQ("USB_MODE 1 Browser 0 0.0.0.0 0.0.0.0 0.0.0.0 0 0 1", argv093[0]);
        ASSERT_STREQ("0 2 1 3934048334512528 9223372036854775809 3 -10 20", argv093[4]);
    }

    /* 8-field -gsm= on 093plus -> 11-field GSM argv with 0 0 0 tail */
    {
        char *cli[] = {
            "retroplore", "-core=093plus", "-bsd=usb", "-dvd=mass:/DVD/GAME.ISO",
            "-elf=SLUS_200.62", "-mc0=mass:/VMC/0.bin",
            "-gsm=0:2:1:100:200:3:-10:20"
        };
        ASSERT_EQ_INT(0, retroplore_parse_cli(7, cli, &opts, err, sizeof(err)));
        argc = retroplore_format_093plus_argv(
            &opts, 0x80011000u, 0x80012000u, 0x00097000u, 0x000C0000u,
            argvplus, pool, sizeof(pool));
        ASSERT_EQ_INT(7, argc);
        ASSERT_STREQ("USB_MODE 1 Browser 0 0.0.0.0 0.0.0.0 0.0.0.0 0 0 1", argvplus[0]);
        ASSERT_STREQ("0 2 1 100 200 3 -10 20 0 0 0", argvplus[5]);
    }

    /* 11-field -gsm= on 093plus -> preserves all 11 fields */
    {
        char *cli[] = {
            "retroplore", "-core=093plus", "-bsd=ata", "-dvd=hdl:PP.HDL.GAME",
            "-elf=SLUS_200.62", "-mc0=pfs0:/VMC/0.bin",
            "-gsm=1:3:0:1000:2000:2:4:8:1:1:1"
        };
        ASSERT_EQ_INT(0, retroplore_parse_cli(7, cli, &opts, err, sizeof(err)));
        argc = retroplore_format_093plus_argv(
            &opts, 0x80011000u, 0x80012000u, 0x00097000u, 0x000C0000u,
            argvplus, pool, sizeof(pool));
        ASSERT_EQ_INT(7, argc);
        ASSERT_STREQ("1 3 0 1000 2000 2 4 8 1 1 1", argvplus[5]);
    }

    return 0;
}

int main(void)
{
    RUN_TEST(test_vmc_struct_layouts);
    RUN_TEST(test_patch_real_mcemu_irxs);
    RUN_TEST(test_patch_mcemu_error_cases);
    RUN_TEST(test_cross_device_checks);
    RUN_TEST(test_superblock_validation);
    RUN_TEST(test_hdd_extent_validation);
    RUN_TEST(test_vmc_path_formatting);
    RUN_TEST(test_gsm_093_vs_093plus_end_to_end);

    printf("test_vmc_and_gsm: %d/%d passed\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed == 0 ? 0 : 1;
}
