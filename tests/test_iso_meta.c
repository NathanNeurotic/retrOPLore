#include "cli.h"
#include "iso_meta.h"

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

static void wr_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static size_t add_dir_entry(
    uint8_t *sec,
    size_t offset,
    const char *name,
    uint32_t lba,
    uint32_t size,
    uint8_t flags)
{
    size_t name_len = strlen(name);
    size_t rec_len = 33u + name_len;

    if (rec_len & 1u)
        rec_len++;

    memset(sec + offset, 0, rec_len);
    sec[offset + 0] = (uint8_t)rec_len;
    wr_le32(sec + offset + 2, lba);
    wr_le32(sec + offset + 10, size);
    sec[offset + 25] = flags;
    sec[offset + 32] = (uint8_t)name_len;
    memcpy(sec + offset + 33, name, name_len);
    return offset + rec_len;
}

typedef struct {
    uint32_t lsn;
    uint8_t data[2048];
} sparse_sector_t;

typedef struct {
    sparse_sector_t sectors[16];
    size_t count;
    uint32_t total_sectors;
    int fail_lsn;
} mock_iso_t;

static void mock_iso_init(mock_iso_t *m, uint32_t total_sectors)
{
    memset(m, 0, sizeof(*m));
    m->total_sectors = total_sectors;
    m->fail_lsn = -1;
}

static uint8_t *mock_iso_sector(mock_iso_t *m, uint32_t lsn)
{
    size_t i;

    for (i = 0; i < m->count; i++) {
        if (m->sectors[i].lsn == lsn)
            return m->sectors[i].data;
    }
    if (m->count >= 16u)
        return NULL;
    m->sectors[m->count].lsn = lsn;
    memset(m->sectors[m->count].data, 0, 2048u);
    return m->sectors[m->count++].data;
}

static int mock_reader(void *ctx, uint32_t lsn, uint32_t count, void *buf)
{
    mock_iso_t *m = (mock_iso_t *)ctx;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t i;

    if (!m || !dst)
        return -1;

    for (i = 0; i < count; i++) {
        uint32_t cur = lsn + i;
        size_t j;
        int found = 0;

        if (m->fail_lsn >= 0 && cur == (uint32_t)m->fail_lsn)
            return -1;
        if (m->total_sectors > 0 && cur >= m->total_sectors)
            return -1;

        for (j = 0; j < m->count; j++) {
            if (m->sectors[j].lsn == cur) {
                memcpy(dst + (size_t)i * 2048u, m->sectors[j].data, 2048u);
                found = 1;
                break;
            }
        }
        if (!found)
            memset(dst + (size_t)i * 2048u, 0, 2048u);
    }
    return 0;
}

static void build_pvd(
    mock_iso_t *m,
    uint32_t lsn,
    uint32_t vol_space_size,
    uint32_t root_lba,
    uint32_t root_len)
{
    uint8_t *pvd = mock_iso_sector(m, lsn);

    pvd[0] = 0x01;
    memcpy(pvd + 1, "CD001", 5);
    pvd[6] = 0x01;
    wr_le32(pvd + 80, vol_space_size);

    /* Root directory record at offset 156 (34 bytes). */
    pvd[156 + 0] = 34u;
    wr_le32(pvd + 156 + 2, root_lba);
    wr_le32(pvd + 156 + 10, root_len);
    pvd[156 + 25] = 0x02;
    pvd[156 + 32] = 1u;
}

static void build_basic_disc(
    mock_iso_t *m,
    uint32_t total_sectors,
    uint32_t pvd_vol_sectors,
    const char *cnf_name,
    const char *cnf_text)
{
    uint8_t *root;
    uint8_t *cnf;
    size_t off = 0;
    size_t cnf_len = strlen(cnf_text);

    mock_iso_init(m, total_sectors);
    build_pvd(m, 16u, pvd_vol_sectors, 20u, 2048u);

    root = mock_iso_sector(m, 20u);
    off = add_dir_entry(root, off, "\x00", 20u, 2048u, 0x02);
    off = add_dir_entry(root, off, "\x01", 20u, 2048u, 0x02);
    add_dir_entry(root, off, cnf_name, 21u, (uint32_t)cnf_len, 0x00);

    cnf = mock_iso_sector(m, 21u);
    memcpy(cnf, cnf_text, cnf_len);
}

static int test_single_layer_dvd(void)
{
    mock_iso_t iso;
    char startup[64];
    uint8_t media = 0;
    uint32_t layer1 = 999u;
    uint8_t discid[5];

    build_basic_disc(
        &iso,
        500000u,
        500000u,
        "SYSTEM.CNF;1",
        "BOOT2 = cdrom0:\\SLUS_200.62;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n");

    memset(discid, 0xAA, sizeof(discid));
    ASSERT_EQ_INT(0, retroplore_probe_iso_meta(
                         mock_reader, &iso, iso.total_sectors,
                         startup, sizeof(startup),
                         &media, &layer1, discid));
    ASSERT_STREQ("cdrom0:\\SLUS_200.62;1", startup);
    ASSERT_EQ_U32(RETROPLORE_MEDIA_DVD, media);
    ASSERT_EQ_U32(0u, layer1);
    ASSERT_EQ_INT(0, discid[0]);
    ASSERT_EQ_INT(0, discid[4]);
    return 0;
}

static int test_cdrom(void)
{
    mock_iso_t iso;
    char startup[64];
    uint8_t media = 0;
    uint32_t layer1 = 999u;
    uint8_t discid[5];

    build_basic_disc(
        &iso,
        220000u,
        220000u,
        "SYSTEM.CNF",
        "VER = 1.10\nBOOT2=cdrom0:\\SCUS_971.23;1\nVMODE = NTSC\n");

    ASSERT_EQ_INT(0, retroplore_probe_iso_meta(
                         mock_reader, &iso, iso.total_sectors,
                         startup, sizeof(startup),
                         &media, &layer1, discid));
    ASSERT_STREQ("cdrom0:\\SCUS_971.23;1", startup);
    ASSERT_EQ_U32(RETROPLORE_MEDIA_CD, media);
    ASSERT_EQ_U32(0u, layer1);
    return 0;
}

static int test_dual_layer_dvd9(void)
{
    mock_iso_t iso;
    char startup[64];
    uint8_t media = 0;
    uint32_t layer1 = 0;
    uint8_t discid[5];

    /* Standard PS2 DVD9: Layer 0 PVD volume_space_size points to Layer 1 PVD LSN. */
    build_basic_disc(
        &iso,
        1000000u,
        500000u,
        "SYSTEM.CNF;1",
        "BOOT2 = cdrom0:\\SCUS_974.81;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n");
    build_pvd(&iso, 500000u, 500000u, 500004u, 2048u);

    ASSERT_EQ_INT(0, retroplore_probe_iso_meta(
                         mock_reader, &iso, iso.total_sectors,
                         startup, sizeof(startup),
                         &media, &layer1, discid));
    ASSERT_STREQ("cdrom0:\\SCUS_974.81;1", startup);
    ASSERT_EQ_U32(RETROPLORE_MEDIA_DVD, media);
    ASSERT_EQ_U32(500000u - 16u, layer1);

    /* Alternate mastering: second PVD at vol_space_size + 16. */
    build_basic_disc(
        &iso,
        4000u,
        2000u,
        "SYSTEM.CNF;1",
        "BOOT2 = cdrom0:\\SLES_543.21;1\r\n");
    build_pvd(&iso, 2016u, 1984u, 2020u, 2048u);

    media = 0;
    layer1 = 0;
    ASSERT_EQ_INT(0, retroplore_probe_iso_meta(
                         mock_reader, &iso, iso.total_sectors,
                         startup, sizeof(startup),
                         &media, &layer1, discid));
    ASSERT_EQ_U32(RETROPLORE_MEDIA_DVD, media);
    ASSERT_EQ_U32(2000u, layer1);
    return 0;
}

static int test_multi_sector_root_dir_and_normalization(void)
{
    mock_iso_t iso;
    uint8_t *root0;
    uint8_t *root1;
    uint8_t *cnf;
    size_t off = 0;
    const char *cnf_text = "VMODE = PAL\r\nVER = 2.00\r\nBOOT2 = cdrom0:/SUB/MAIN.ELF\r\n";
    char startup[64];
    uint8_t media = 0;
    uint32_t layer1 = 0;

    mock_iso_init(&iso, 450000u);
    build_pvd(&iso, 16u, 450000u, 20u, 4096u);

    root0 = mock_iso_sector(&iso, 20u);
    off = add_dir_entry(root0, off, "\x00", 20u, 4096u, 0x02);
    off = add_dir_entry(root0, off, "\x01", 20u, 4096u, 0x02);
    add_dir_entry(root0, off, "DUMMY.BIN;1", 25u, 4096u, 0x00);

    root1 = mock_iso_sector(&iso, 21u);
    add_dir_entry(root1, 0u, "system.cnf;1", 22u, (uint32_t)strlen(cnf_text), 0x00);

    cnf = mock_iso_sector(&iso, 22u);
    memcpy(cnf, cnf_text, strlen(cnf_text));

    ASSERT_EQ_INT(0, retroplore_probe_iso_meta(
                         mock_reader, &iso, iso.total_sectors,
                         startup, sizeof(startup),
                         &media, &layer1, NULL));
    ASSERT_STREQ("cdrom0:\\SUB\\MAIN.ELF;1", startup);
    ASSERT_EQ_U32(RETROPLORE_MEDIA_DVD, media);
    ASSERT_EQ_U32(0u, layer1);
    return 0;
}

static int test_malformed_and_missing_cases(void)
{
    mock_iso_t iso;
    char startup[64];
    uint8_t media = 0;
    uint32_t layer1 = 0;
    uint8_t discid[5];
    uint8_t *pvd;

    /* Bad PVD signature. */
    build_basic_disc(&iso, 500000u, 500000u, "SYSTEM.CNF;1", "BOOT2 = cdrom0:\\SLUS_200.62;1\n");
    pvd = mock_iso_sector(&iso, 16u);
    memcpy(pvd + 1, "CD002", 5);
    ASSERT_TRUE(retroplore_probe_iso_meta(
                    mock_reader, &iso, iso.total_sectors,
                    startup, sizeof(startup), &media, &layer1, discid) != 0);

    /* Reader failure on PVD. */
    build_basic_disc(&iso, 500000u, 500000u, "SYSTEM.CNF;1", "BOOT2 = cdrom0:\\SLUS_200.62;1\n");
    iso.fail_lsn = 16;
    ASSERT_TRUE(retroplore_probe_iso_meta(
                    mock_reader, &iso, iso.total_sectors,
                    startup, sizeof(startup), &media, &layer1, discid) != 0);

    /* Missing SYSTEM.CNF. */
    build_basic_disc(&iso, 500000u, 500000u, "OTHER.TXT;1", "BOOT2 = cdrom0:\\SLUS_200.62;1\n");
    ASSERT_TRUE(retroplore_probe_iso_meta(
                    mock_reader, &iso, iso.total_sectors,
                    startup, sizeof(startup), &media, &layer1, discid) != 0);

    /* Missing BOOT2 key. */
    build_basic_disc(&iso, 500000u, 500000u, "SYSTEM.CNF;1", "VER = 1.00\nVMODE = NTSC\n");
    ASSERT_TRUE(retroplore_probe_iso_meta(
                    mock_reader, &iso, iso.total_sectors,
                    startup, sizeof(startup), &media, &layer1, discid) != 0);

    /* Empty BOOT2 value. */
    build_basic_disc(&iso, 500000u, 500000u, "SYSTEM.CNF;1", "BOOT2 =   \nVER = 1.00\n");
    ASSERT_TRUE(retroplore_probe_iso_meta(
                    mock_reader, &iso, iso.total_sectors,
                    startup, sizeof(startup), &media, &layer1, discid) != 0);

    /* Insufficient startup buffer capacity. */
    build_basic_disc(&iso, 500000u, 500000u, "SYSTEM.CNF;1", "BOOT2 = cdrom0:\\SLUS_200.62;1\n");
    ASSERT_TRUE(retroplore_probe_iso_meta(
                    mock_reader, &iso, iso.total_sectors,
                    startup, 10u, &media, &layer1, discid) != 0);

    /* Null reader. */
    ASSERT_TRUE(retroplore_probe_iso_meta(
                    NULL, &iso, iso.total_sectors,
                    startup, sizeof(startup), &media, &layer1, discid) != 0);

    return 0;
}

int main(void)
{
    RUN_TEST(test_single_layer_dvd);
    RUN_TEST(test_cdrom);
    RUN_TEST(test_dual_layer_dvd9);
    RUN_TEST(test_multi_sector_root_dir_and_normalization);
    RUN_TEST(test_malformed_and_missing_cases);

    printf("test_iso_meta: %d/%d passed\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed == 0 ? 0 : 1;
}
