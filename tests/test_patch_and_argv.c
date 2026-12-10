#include "argv_fmt.h"
#include "cli.h"
#include "ioprp.h"
#include "patch_settings.h"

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

static uint8_t *read_file_alloc(const char *path, size_t pad_bytes, size_t *out_size)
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

    buf = (uint8_t *)calloc((size_t)sz + pad_bytes, 1);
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

static uint16_t rd_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static ptrdiff_t find_marker(const uint8_t *buf, size_t size)
{
    static const uint8_t marker[13] = {
        0x69, 0x69, 0x34, 0x12, 0x39, 0x39, 0x39, 0x39, 'B', '0', '0', 'B', 'S'
    };
    size_t i;

    if (size < sizeof(marker))
        return -1;
    for (i = 0; i <= size - sizeof(marker); i++) {
        if (memcmp(buf + i, marker, sizeof(marker)) == 0)
            return (ptrdiff_t)i;
    }
    return -1;
}

static int test_settings_struct_layout(void)
{
    ASSERT_EQ_INT(16, sizeof(struct cdvdman_settings_common));
    ASSERT_EQ_INT(20, sizeof(struct cdvdman_settings_hdd));
    ASSERT_EQ_INT(56, sizeof(struct cdvdman_settings_usb));
    ASSERT_EQ_INT(36, sizeof(struct cdvdman_settings_bdm));
    ASSERT_EQ_INT(244, sizeof(struct cdvdman_settings_smb));

    ASSERT_EQ_INT(16, offsetof(struct cdvdman_settings_hdd, lba_start));
    ASSERT_EQ_INT(16, offsetof(struct cdvdman_settings_usb, LBAs));
    ASSERT_EQ_INT(16, offsetof(struct cdvdman_settings_bdm, first_lba));
    ASSERT_EQ_INT(20, offsetof(struct cdvdman_settings_bdm, disc_sectors));
    ASSERT_EQ_INT(24, offsetof(struct cdvdman_settings_bdm, device_id));
    ASSERT_EQ_INT(28, offsetof(struct cdvdman_settings_bdm, driver));
    ASSERT_EQ_INT(16, offsetof(struct cdvdman_settings_smb, filename));
    ASSERT_EQ_INT(96, offsetof(struct cdvdman_settings_smb, u.smb.smb_ip));
    ASSERT_EQ_INT(112, offsetof(struct cdvdman_settings_smb, u.smb.smb_port));
    ASSERT_EQ_INT(114, offsetof(struct cdvdman_settings_smb, u.smb.smb_share));
    ASSERT_EQ_INT(146, offsetof(struct cdvdman_settings_smb, u.smb.smb_prefix));
    ASSERT_EQ_INT(178, offsetof(struct cdvdman_settings_smb, u.smb.smb_user));
    ASSERT_EQ_INT(210, offsetof(struct cdvdman_settings_smb, u.smb.smb_password));
    return 0;
}

static int verify_irx_patch(const char *path, const void *settings, size_t settings_size)
{
    size_t sz = 0;
    uint8_t *orig = read_file_alloc(path, 0, &sz);
    uint8_t *patched = read_file_alloc(path, 0, &sz);
    ptrdiff_t off;
    int rc;

    ASSERT_TRUE(orig != NULL);
    ASSERT_TRUE(patched != NULL);

    off = find_marker(orig, sz);
    ASSERT_TRUE(off >= 0);
    ASSERT_TRUE((size_t)off + settings_size <= sz);

    rc = retroplore_patch_cdvdman_settings(patched, sz, settings, settings_size);
    ASSERT_EQ_INT(0, rc);

    /* Before and after patched region must be untouched. */
    ASSERT_TRUE(memcmp(orig, patched, (size_t)off) == 0);
    ASSERT_TRUE(memcmp(patched + off, settings, settings_size) == 0);
    ASSERT_TRUE(memcmp(orig + off + settings_size,
                       patched + off + settings_size,
                       sz - ((size_t)off + settings_size)) == 0);
    ASSERT_EQ_INT(-1, find_marker(patched, sz));

    free(orig);
    free(patched);
    return 0;
}

static int verify_bdm_exports(const char *path)
{
    static const uint8_t header[] = {
        0x00, 0x00, 0xc0, 0x41, 0, 0, 0, 0, 1, 1, 0, 0, 'b', 'd', 'm', 0, 0, 0, 0, 0
    };
    size_t size = 0;
    uint8_t *irx = read_file_alloc(path, 0, &size);
    size_t i;
    uint32_t connect = 0;
    uint32_t disconnect = 0;

    ASSERT_TRUE(irx != NULL);
    for (i = 0; i + sizeof(header) + 7u * sizeof(uint32_t) <= size; i++) {
        if (memcmp(irx + i, header, sizeof(header)) == 0) {
            const uint8_t *slots = irx + i + sizeof(header);

            if (rd_le32(slots) != 0 && rd_le32(slots + 6u * sizeof(uint32_t)) == 0) {
                connect = rd_le32(slots + 4u * sizeof(uint32_t));
                disconnect = rd_le32(slots + 5u * sizeof(uint32_t));
            }
            break;
        }
    }
    free(irx);
    ASSERT_TRUE(connect != 0 && disconnect != 0 && connect != disconnect);
    return 0;
}

static int test_patch_real_cdvdman_irxs(void)
{
    struct cdvdman_settings_usb usb_s;
    struct cdvdman_settings_hdd hdd_s;
    struct cdvdman_settings_smb smb_s;
    struct cdvdman_settings_bdm bdm_s = {
        .common = {.NumParts = 1, .media = RETROPLORE_MEDIA_DVD},
        .first_lba = 0x00345678u,
        .disc_sectors = 0x00123456u,
        .device_id = 1,
        .driver = "sdc",
    };
    const uint8_t discid[5] = {0x11, 0x22, 0x33, 0x44, 0x55};

    memset(&usb_s, 0, sizeof(usb_s));
    usb_s.common.NumParts = 2;
    usb_s.common.media = RETROPLORE_MEDIA_DVD;
    usb_s.common.flags = IOPCORE_COMPAT_ACCU_READS | IOPCORE_COMPAT_ALT_READ;
    usb_s.common.layer1_start = 0x102030u;
    memcpy(usb_s.common.DiscID, discid, 5);
    usb_s.LBAs[0] = 0x00100000u;
    usb_s.LBAs[1] = 0x00200000u;

    memset(&hdd_s, 0, sizeof(hdd_s));
    hdd_s.common.NumParts = 1;
    hdd_s.common.media = 1; /* lba_48bit */
    hdd_s.common.flags = IOPCORE_ENABLE_POFF | IOPCORE_COMPAT_EMU_DVDDL;
    hdd_s.common.layer1_start = 0x00123456u;
    memcpy(hdd_s.common.DiscID, discid, 5);
    hdd_s.lba_start = 0x00abcdefu;

    memset(&smb_s, 0, sizeof(smb_s));
    smb_s.common.NumParts = 1;
    smb_s.common.media = RETROPLORE_MEDIA_DVD;
    smb_s.common.flags = IOPCORE_ENABLE_POFF;
    memcpy(smb_s.common.DiscID, discid, 5);
    strcpy(smb_s.filename, "GAME.ISO");
    strcpy(smb_s.u.smb.smb_ip, "192.168.1.10");
    smb_s.u.smb.smb_port = 445;
    strcpy(smb_s.u.smb.smb_share, "PS2SMB");
    strcpy(smb_s.u.smb.smb_prefix, "SUB");
    strcpy(smb_s.u.smb.smb_user, "opl");
    strcpy(smb_s.u.smb.smb_password, "secret");

    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/usb_cdvdman_093.irx", &usb_s, sizeof(usb_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/usb_cdvdman_093plus.irx", &usb_s, sizeof(usb_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/bdm_cdvdman_093.irx", &bdm_s, sizeof(bdm_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/bdm_cdvdman_093plus.irx", &bdm_s, sizeof(bdm_s)));
    ASSERT_EQ_INT(0, verify_bdm_exports("build-gcc/bin/bdm_cdvdman_093.irx"));
    ASSERT_EQ_INT(0, verify_bdm_exports("build-gcc/bin/bdm_cdvdman_093plus.irx"));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/hdd_cdvdman_093.irx", &hdd_s, sizeof(hdd_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/hdd_cdvdman_093plus.irx", &hdd_s, sizeof(hdd_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/hdd_hdpro_cdvdman_093.irx", &hdd_s, sizeof(hdd_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/hdd_hdpro_cdvdman_093plus.irx", &hdd_s, sizeof(hdd_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/smb_cdvdman_093.irx", &smb_s, sizeof(smb_s)));
    ASSERT_EQ_INT(0, verify_irx_patch("build-gcc/bin/smb_cdvdman_093plus.irx", &smb_s, sizeof(smb_s)));

    return 0;
}

static int test_patch_settings_error_cases(void)
{
    uint8_t no_marker[64];
    uint8_t truncated[32];
    uint8_t snapshot[32];
    struct cdvdman_settings_hdd hdd_s;
    static const uint8_t marker[13] = {
        0x69, 0x69, 0x34, 0x12, 0x39, 0x39, 0x39, 0x39, 'B', '0', '0', 'B', 'S'
    };

    memset(&hdd_s, 0xAA, sizeof(hdd_s));
    memset(no_marker, 0x55, sizeof(no_marker));
    ASSERT_EQ_INT(-1, retroplore_patch_cdvdman_settings(no_marker, sizeof(no_marker), &hdd_s, sizeof(hdd_s)));

    /* Marker at offset 16 inside 32-byte buffer: needs 20 bytes (16 + 20 = 36 > 32). */
    memset(truncated, 0x5A, sizeof(truncated));
    memcpy(truncated + 16, marker, sizeof(marker));
    memcpy(snapshot, truncated, sizeof(truncated));
    ASSERT_EQ_INT(-1, retroplore_patch_cdvdman_settings(truncated, sizeof(truncated), &hdd_s, sizeof(hdd_s)));
    ASSERT_TRUE(memcmp(truncated, snapshot, sizeof(truncated)) == 0);

    ASSERT_EQ_INT(-1, retroplore_patch_cdvdman_settings(NULL, 64, &hdd_s, sizeof(hdd_s)));
    ASSERT_EQ_INT(-1, retroplore_patch_cdvdman_settings(no_marker, sizeof(no_marker), NULL, sizeof(hdd_s)));
    ASSERT_EQ_INT(-1, retroplore_patch_cdvdman_settings(no_marker, sizeof(no_marker), &hdd_s, 0));
    return 0;
}

static int verify_ioprp_with_irxs(
    const uint8_t *base,
    size_t base_sz,
    const char *cdvdman_path,
    const char *cdvdfsv_path,
    const char *eesync_path)
{
    size_t cdvdman_sz = 0, cdvdfsv_sz = 0, eesync_sz = 0;
    uint8_t *cdvdman = read_file_alloc(cdvdman_path, 0, &cdvdman_sz);
    uint8_t *cdvdfsv = read_file_alloc(cdvdfsv_path, 0, &cdvdfsv_sz);
    uint8_t *eesync = read_file_alloc(eesync_path, 0, &eesync_sz);
    size_t cap;
    uint8_t *out;
    unsigned int out_sz;
    unsigned int exp_ext_end, exp_cdvdman_off, exp_cdvdfsv_off, exp_eesync_off, exp_total;

    ASSERT_TRUE(cdvdman != NULL && cdvdfsv != NULL && eesync != NULL);

    cap = base_sz + cdvdman_sz + cdvdfsv_sz + eesync_sz + 256;
    out = (uint8_t *)malloc(cap);
    ASSERT_TRUE(out != NULL);
    memset(out, 0xCC, cap);

    out_sz = retroplore_patch_ioprp(
        base, out, cap,
        cdvdman, (unsigned int)cdvdman_sz,
        cdvdfsv, (unsigned int)cdvdfsv_sz,
        eesync, (unsigned int)eesync_sz);

    exp_ext_end = 112u + ((136u + 15u) & ~15u); /* 256 */
    exp_cdvdman_off = exp_ext_end;
    exp_cdvdfsv_off = exp_cdvdman_off + (((unsigned int)cdvdman_sz + 15u) & ~15u);
    exp_eesync_off = exp_cdvdman_off + (((unsigned int)cdvdman_sz + 15u) & ~15u) +
                     (((unsigned int)cdvdfsv_sz + 15u) & ~15u);
    exp_total = exp_eesync_off + (((unsigned int)eesync_sz + 15u) & ~15u);

    ASSERT_EQ_U32(exp_total, out_sz);
    ASSERT_EQ_U32(0, out_sz & 0xFu);

    /* Verify ROMDIR entries at offset 0..111. */
    ASSERT_STREQ("RESET", (const char *)(out + 0));
    ASSERT_EQ_U32(8, rd_le16(out + 10));
    ASSERT_EQ_U32(0, rd_le32(out + 12));

    ASSERT_STREQ("ROMDIR", (const char *)(out + 16));
    ASSERT_EQ_U32(40, rd_le16(out + 26));
    ASSERT_EQ_U32(112, rd_le32(out + 28));

    ASSERT_STREQ("EXTINFO", (const char *)(out + 32));
    ASSERT_EQ_U32(0, rd_le16(out + 42));
    ASSERT_EQ_U32(136, rd_le32(out + 44));

    ASSERT_STREQ("CDVDMAN", (const char *)(out + 48));
    ASSERT_EQ_U32(28, rd_le16(out + 58));
    ASSERT_EQ_U32((unsigned int)cdvdman_sz, rd_le32(out + 60));

    ASSERT_STREQ("CDVDFSV", (const char *)(out + 64));
    ASSERT_EQ_U32(32, rd_le16(out + 74));
    ASSERT_EQ_U32((unsigned int)cdvdfsv_sz, rd_le32(out + 76));

    ASSERT_STREQ("EESYNC", (const char *)(out + 80));
    ASSERT_EQ_U32(24, rd_le16(out + 90));
    ASSERT_EQ_U32((unsigned int)eesync_sz, rd_le32(out + 92));

    ASSERT_EQ_INT(0, out[96]);

    /* Verify EXTINFO and module payloads + zero padding gaps. */
    ASSERT_TRUE(memcmp(out + 112, base + 112, 132) == 0);
    ASSERT_TRUE(memcmp(out + exp_cdvdman_off, cdvdman, cdvdman_sz) == 0);
    ASSERT_TRUE(memcmp(out + exp_cdvdfsv_off, cdvdfsv, cdvdfsv_sz) == 0);
    ASSERT_TRUE(memcmp(out + exp_eesync_off, eesync, eesync_sz) == 0);

    for (size_t i = exp_cdvdman_off + cdvdman_sz; i < exp_cdvdfsv_off; i++)
        ASSERT_EQ_INT(0, out[i]);
    for (size_t i = exp_cdvdfsv_off + cdvdfsv_sz; i < exp_eesync_off; i++)
        ASSERT_EQ_INT(0, out[i]);
    for (size_t i = exp_eesync_off + eesync_sz; i < exp_total; i++)
        ASSERT_EQ_INT(0, out[i]);

    /* Capacity bounds checks. */
    ASSERT_EQ_U32(0, retroplore_patch_ioprp(
                         base, out, exp_total - 1,
                         cdvdman, (unsigned int)cdvdman_sz,
                         cdvdfsv, (unsigned int)cdvdfsv_sz,
                         eesync, (unsigned int)eesync_sz));
    ASSERT_EQ_U32(0, retroplore_patch_ioprp(
                         base, out, 32,
                         cdvdman, (unsigned int)cdvdman_sz,
                         cdvdfsv, (unsigned int)cdvdfsv_sz,
                         eesync, (unsigned int)eesync_sz));
    ASSERT_EQ_U32(0, retroplore_patch_ioprp(
                         NULL, out, cap,
                         cdvdman, (unsigned int)cdvdman_sz,
                         cdvdfsv, (unsigned int)cdvdfsv_sz,
                         eesync, (unsigned int)eesync_sz));

    free(out);
    free(eesync);
    free(cdvdfsv);
    free(cdvdman);
    return 0;
}

static int test_patch_ioprp_real_images(void)
{
    size_t base_sz = 0;
    uint8_t *base = read_file_alloc("cores/shared/IOPRP.img", 16, &base_sz);

    ASSERT_TRUE(base != NULL && base_sz == 244);

    ASSERT_EQ_INT(0, verify_ioprp_with_irxs(
                         base, base_sz,
                         "build-gcc/bin/usb_cdvdman_093.irx",
                         "build-gcc/bin/cdvdfsv_093.irx",
                         "build-gcc/bin/eesync_093.irx"));
    ASSERT_EQ_INT(0, verify_ioprp_with_irxs(
                         base, base_sz,
                         "build-gcc/bin/smb_cdvdman_093plus.irx",
                         "build-gcc/bin/cdvdfsv_093plus.irx",
                         "build-gcc/bin/eesync_093plus.irx"));

    free(base);
    return 0;
}

static int test_argv_093_variants(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    char *argv_out[6];
    char pool[512];
    int argc;

    /* 1. USB without GSM, dbc=0 (DisableDebug=1), -gc=1368, -logo ignored on 093 */
    char *cli_usb[] = {
        "retroplore", "-core=093", "-bsd=usb", "-dvd=mass:/DVD/GAME.ISO",
        "-elf=cdrom0:\\SLUS_200.62;1", "-gc=1368", "-logo"
    };
    ASSERT_EQ_INT(0, retroplore_parse_cli(7, cli_usb, &opts, err, sizeof(err)));
    argc = retroplore_format_093_argv(&opts, 0x00097000u, 0x000B0000u, argv_out, pool, sizeof(pool));
    ASSERT_EQ_INT(5, argc);
    ASSERT_STREQ("USB_MODE 1 Browser 0 0.0.0.0 0.0.0.0 0.0.0.0 0 0 0", argv_out[0]);
    ASSERT_STREQ("618496 720896", argv_out[1]);
    ASSERT_STREQ("SLUS_200.62", argv_out[2]);
    ASSERT_STREQ("165", argv_out[3]); /* Mode 1 (0x01) | Mode 3 (0x04) | Mode 6 (0x20) | Mode 8 (0x80) = 0xA5 = 165 */
    ASSERT_STREQ("0", argv_out[4]);
    ASSERT_TRUE(argv_out[5] == NULL);

    opts.bsd = BSD_MX4SIO;
    ASSERT_EQ_INT(5, retroplore_format_093_argv(&opts, 0x00097000u, 0x000B0000u, argv_out, pool, sizeof(pool)));
    ASSERT_STREQ("USB_MODE 1 Browser 0 0.0.0.0 0.0.0.0 0.0.0.0 0 0 0", argv_out[0]);
    return 0;
}

static int test_argv_093_hdd_and_smb_and_gsm(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    char *argv_out[6];
    char pool[512];
    int argc;

    /* HDD + dbc=1 (DisableDebug=0) + custom exit + spindown + 8-field GSM */
    char *cli_hdd[] = {
        "retroplore", "-core=093", "-bsd=ata", "-dvd=hdl:PP.HDL.GAME",
        "-elf=SLUS_200.62", "-dbc", "-exit=mc0:/BOOT/BOOT.ELF",
        "-hdd-spindown=20", "-gc=247",
        "-gsm=1:2:1:1234567890123:9876543210:3:-4:8"
    };
    ASSERT_EQ_INT(0, retroplore_parse_cli(10, cli_hdd, &opts, err, sizeof(err)));
    argc = retroplore_format_093_argv(&opts, 0x01C00000u, 0x01C20000u, argv_out, pool, sizeof(pool));
    ASSERT_EQ_INT(5, argc);
    ASSERT_STREQ("HDD_MODE 0 mc0:/BOOT/BOOT.ELF 20 0.0.0.0 0.0.0.0 0.0.0.0 0 0 1", argv_out[0]);
    ASSERT_STREQ("29360128 29491200", argv_out[1]);
    ASSERT_STREQ("SLUS_200.62", argv_out[2]);
    ASSERT_STREQ("74", argv_out[3]); /* Mode 2 (0x02) + Mode 4 (0x08) + Mode 7 (0x40) = 74 */
    ASSERT_STREQ("1 2 1 1234567890123 9876543210 3 -4 8", argv_out[4]);

    /* SMB mode */
    char *cli_smb[] = {
        "retroplore", "-core=093", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
        "-elf=BOOT.ELF", "-smb-ip=192.168.1.10", "-smb-share=PS2SMB",
        "-ip=192.168.1.50", "-nm=255.255.255.0", "-gw=192.168.1.1", "-ethmode=2"
    };
    ASSERT_EQ_INT(0, retroplore_parse_cli(11, cli_smb, &opts, err, sizeof(err)));
    argc = retroplore_format_093_argv(&opts, 0x00097000u, 0x000B0000u, argv_out, pool, sizeof(pool));
    ASSERT_EQ_INT(5, argc);
    ASSERT_STREQ("ETH_MODE 1 Browser 0 192.168.1.50 255.255.255.0 192.168.1.1 2 0 0", argv_out[0]);
    ASSERT_STREQ("BOOT.ELF", argv_out[2]);
    ASSERT_STREQ("0", argv_out[4]);

    return 0;
}

static int test_argv_093plus_variants(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    char *argv_out[8];
    char pool[512];
    int argc;

    /* 1. 093plus with 8-field GSM -> must emit 11 fields (0 0 0 tail); -gc=1368 masks out Mode 8 (0x80) */
    char *cli_plus8[] = {
        "retroplore", "-bsd=usb", "-dvd=mass:/DVD/GAME.ISO",
        "-elf=cdrom0:\\SLUS_200.62;1", "-gc=1368",
        "-gsm=1:2:1:1234567890123:9876543210:3:-4:8"
    };
    ASSERT_EQ_INT(0, retroplore_parse_cli(6, cli_plus8, &opts, err, sizeof(err)));
    argc = retroplore_format_093plus_argv(
        &opts, 0x80011000u, 0x80012000u, 0x00097000u, 0x000B0000u,
        argv_out, pool, sizeof(pool));
    ASSERT_EQ_INT(7, argc);
    ASSERT_STREQ("USB_MODE 1 Browser 0 0.0.0.0 0.0.0.0 0.0.0.0 0 0 1", argv_out[0]);
    ASSERT_STREQ("2147553280 2147557376", argv_out[1]);
    ASSERT_STREQ("618496 720896", argv_out[2]);
    ASSERT_STREQ("SLUS_200.62", argv_out[3]);
    ASSERT_STREQ("37", argv_out[4]); /* (0x01 | 0x04 | 0x20 | 0x80) & 0x7F = 0x25 = 37 */
    ASSERT_STREQ("1 2 1 1234567890123 9876543210 3 -4 8 0 0 0", argv_out[5]);
    ASSERT_STREQ("cdrom0:\\SLUS_200.62;1", argv_out[6]);
    ASSERT_TRUE(argv_out[7] == NULL);

    opts.bsd = BSD_MX4SIO;
    ASSERT_EQ_INT(7, retroplore_format_093plus_argv(
                        &opts, 0x80011000u, 0x80012000u, 0x00097000u, 0x000B0000u,
                        argv_out, pool, sizeof(pool)));
    ASSERT_STREQ("USB_MODE 1 Browser 0 0.0.0.0 0.0.0.0 0.0.0.0 0 0 1", argv_out[0]);

    /* 2. 093plus with -logo, 11-field GSM, SMB, and subdir ELF */
    char *cli_plus_logo[] = {
        "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
        "-elf=cdrom0:\\BIN\\SUB.ELF;1", "-logo", "-dbc",
        "-smb-ip=192.168.1.10", "-smb-share=PS2SMB",
        "-ip=192.168.1.50", "-nm=255.255.255.0", "-gw=192.168.1.1",
        "-gsm=1:2:1:100:200:3:4:5:1:1:1"
    };
    ASSERT_EQ_INT(0, retroplore_parse_cli(12, cli_plus_logo, &opts, err, sizeof(err)));
    argc = retroplore_format_093plus_argv(
        &opts, 0x80011000u, 0x80012000u, 0x00097000u, 0x000B0000u,
        argv_out, pool, sizeof(pool));
    ASSERT_EQ_INT(8, argc);
    ASSERT_STREQ("ETH_MODE 0 Browser 0 192.168.1.50 255.255.255.0 192.168.1.1 0 0 1", argv_out[0]);
    ASSERT_STREQ("SUB.ELF", argv_out[3]);
    ASSERT_STREQ("0", argv_out[4]);
    ASSERT_STREQ("1 2 1 100 200 3 4 5 1 1 1", argv_out[5]);
    ASSERT_STREQ("rom0:PS2LOGO", argv_out[6]);
    ASSERT_STREQ("cdrom0:\\BIN\\SUB.ELF;1", argv_out[7]);

    /* 3. 093plus without GSM */
    char *cli_no_gsm[] = {
        "retroplore", "-bsd=ata", "-dvd=hdl:PP.HDL.GAME", "-elf=SLUS_200.62"
    };
    ASSERT_EQ_INT(0, retroplore_parse_cli(4, cli_no_gsm, &opts, err, sizeof(err)));
    argc = retroplore_format_093plus_argv(
        &opts, 1u, 2u, 3u, 4u, argv_out, pool, sizeof(pool));
    ASSERT_EQ_INT(7, argc);
    ASSERT_STREQ("0", argv_out[5]);
    ASSERT_STREQ("cdrom0:\\SLUS_200.62;1", argv_out[6]);

    return 0;
}

static int test_argv_error_cases(void)
{
    retroplore_opts_t opts;
    char *argv093[6];
    char *argvplus[8];
    char pool[512];
    char tiny[16];

    memset(&opts, 0, sizeof(opts));
    opts.bsd = BSD_NONE;
    strcpy(opts.elf, "cdrom0:\\SLUS_200.62;1");
    ASSERT_TRUE(retroplore_format_093_argv(&opts, 1, 2, argv093, pool, sizeof(pool)) < 0);
    ASSERT_TRUE(retroplore_format_093plus_argv(&opts, 1, 2, 3, 4, argvplus, pool, sizeof(pool)) < 0);

    opts.bsd = BSD_USB;
    opts.elf[0] = '\0';
    ASSERT_TRUE(retroplore_format_093_argv(&opts, 1, 2, argv093, pool, sizeof(pool)) < 0);
    ASSERT_TRUE(retroplore_format_093plus_argv(&opts, 1, 2, 3, 4, argvplus, pool, sizeof(pool)) < 0);

    strcpy(opts.elf, "cdrom0:\\SLUS_200.62;1");
    ASSERT_TRUE(retroplore_format_093_argv(&opts, 1, 2, argv093, tiny, sizeof(tiny)) < 0);
    ASSERT_TRUE(retroplore_format_093plus_argv(&opts, 1, 2, 3, 4, argvplus, tiny, sizeof(tiny)) < 0);

    ASSERT_TRUE(retroplore_format_093_argv(NULL, 1, 2, argv093, pool, sizeof(pool)) < 0);
    ASSERT_TRUE(retroplore_format_093plus_argv(NULL, 1, 2, 3, 4, argvplus, pool, sizeof(pool)) < 0);

    /* Enforce 256-byte ExecPS2 _args payload cap even when caller supplies a larger pool */
    {
        retroplore_opts_t big_opts;
        char err[256] = {0};
        char *cli_big[] = {
            "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
            "-elf=cdrom0:\\VERY_LONG_SUBDIR_NAME\\ANOTHER_DIR\\SLUS_200.62;1",
            "-logo", "-exit=mc0:/BOOT/123456789012345678901",
            "-hdd-spindown=255", "-gc=1234567",
            "-smb-ip=192.168.100.100", "-smb-share=PS2SMB",
            "-ip=192.168.100.100", "-nm=255.255.255.255", "-gw=192.168.100.254",
            "-ethmode=4",
            "-gsm=1:2:1:18446744073709551615:18446744073709551615:4294967295:-2147483648:-2147483648:1:1:1"
        };
        ASSERT_EQ_INT(0, retroplore_parse_cli(15, cli_big, &big_opts, err, sizeof(err)));
        ASSERT_TRUE(retroplore_format_093plus_argv(
                        &big_opts, 0x80011000u, 0x80012000u, 0x00097000u, 0x000B0000u,
                        argvplus, pool, sizeof(pool)) < 0);

        /* Force > 256 bytes on 093 path as well */
        memset(&big_opts, 0, sizeof(big_opts));
        big_opts.bsd = BSD_SMB;
        strcpy(big_opts.ps2_ip, "255.255.255.255");
        strcpy(big_opts.ps2_nm, "255.255.255.255");
        strcpy(big_opts.ps2_gw, "255.255.255.255");
        strcpy(big_opts.elf, "cdrom0:\\SLUS_200.62;1");
        memset(big_opts.exit_path, 'A', sizeof(big_opts.exit_path) - 1u);
        big_opts.exit_path[sizeof(big_opts.exit_path) - 1u] = '\0';
        big_opts.gsm_enabled = 1;
        big_opts.gsm.interlace = -2147483647;
        big_opts.gsm.mode = -2147483647;
        big_opts.gsm.ffmd = -2147483647;
        big_opts.gsm.display = 18446744073709551615ULL;
        big_opts.gsm.syncv = 18446744073709551615ULL;
        big_opts.gsm.smode2 = 4294967295u;
        big_opts.gsm.dx = -2147483647;
        big_opts.gsm.dy = -2147483647;
        /* Measure exact serialized bytes on 093 and verify exact cap enforcement */
        {
            size_t total_093 = 0;
            int k;
            big_opts.hdd_spindown = 255;
            big_opts.eth_mode = 4;
            big_opts.compat_mask = 0xFFu;
            ASSERT_EQ_INT(5, retroplore_format_093_argv(
                                 &big_opts, 0xFFFFFFFFu, 0xFFFFFFFFu, argv093, pool, sizeof(pool)));
            for (k = 0; k < 5; k++)
                total_093 += strlen(argv093[k]) + 1u;
            ASSERT_TRUE(total_093 <= RETROPLORE_EXECPS2_ARGS_MAX);
            ASSERT_TRUE(retroplore_format_093_argv(
                            &big_opts, 0xFFFFFFFFu, 0xFFFFFFFFu, argv093, pool, total_093 - 1u) < 0);
            ASSERT_EQ_INT(5, retroplore_format_093_argv(
                                 &big_opts, 0xFFFFFFFFu, 0xFFFFFFFFu, argv093, pool, total_093));
        }
    }
    return 0;
}

int main(void)
{
    RUN_TEST(test_settings_struct_layout);
    RUN_TEST(test_patch_real_cdvdman_irxs);
    RUN_TEST(test_patch_settings_error_cases);
    RUN_TEST(test_patch_ioprp_real_images);
    RUN_TEST(test_argv_093_variants);
    RUN_TEST(test_argv_093_hdd_and_smb_and_gsm);
    RUN_TEST(test_argv_093plus_variants);
    RUN_TEST(test_argv_error_cases);

    printf("test_patch_and_argv: %d/%d passed\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed == 0 ? 0 : 1;
}
