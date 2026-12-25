#include "cli.h"

#include <stdio.h>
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

#define ASSERT_EQ_U64(expected, actual)                                         \
    do {                                                                        \
        unsigned long long _e = (unsigned long long)(expected);                 \
        unsigned long long _a = (unsigned long long)(actual);                   \
        if (_e != _a) {                                                         \
            fprintf(stderr, "FAIL %s:%d: expected 0x%llx, got 0x%llx (%s)\n",   \
                    __FILE__, __LINE__, _e, _a, #actual);                       \
            return 1;                                                           \
        }                                                                       \
    } while (0)

#define ASSERT_STREQ(expected, actual)                                          \
    do {                                                                        \
        const char *_e = (expected);                                            \
        const char *_a = (actual);                                              \
        if (strcmp(_e, _a) != 0) {                                              \
            fprintf(stderr, "FAIL %s:%d: expected \"%s\", got \"%s\" (%s)\n",   \
                    __FILE__, __LINE__, _e, _a, #actual);                       \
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

#define PARSE_ARGS(opts_ptr, err_buf, ...)                                      \
    retroplore_parse_cli(                                                       \
        (int)(sizeof((char *[]){__VA_ARGS__}) / sizeof(char *)),                \
        (char *[]){__VA_ARGS__},                                                \
        (opts_ptr), (err_buf), sizeof(err_buf))

static int test_defaults(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    int rc = PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=mass:/DVD/GAME.ISO");
    ASSERT_EQ_INT(0, rc);
    ASSERT_EQ_INT(CORE_093PLUS, opts.core);
    ASSERT_EQ_INT(BSD_USB, opts.bsd);
    ASSERT_EQ_INT(RETROPLORE_DMA_UDMA4, opts.dma_mode);
    ASSERT_EQ_INT(0x44, opts.dma_mode);
    ASSERT_STREQ("Browser", opts.exit_path);
    ASSERT_EQ_INT(445, opts.smb_port);
    ASSERT_EQ_INT(-1, opts.lba48);
    ASSERT_EQ_INT(0, opts.hdd_spindown);
    ASSERT_EQ_INT(0, opts.eth_mode);
    ASSERT_EQ_INT(0, opts.compat_mask);
    ASSERT_EQ_INT(0, opts.gsm_enabled);
    ASSERT_EQ_INT(0, opts.is_ul);
    ASSERT_EQ_INT(0, opts.ul_parts);
    return 0;
}

static int test_required_and_unknown_flags(void)
{
    retroplore_opts_t opts;
    char err[256];

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-dvd=mass:/DVD/GAME.ISO") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=/DVD/GAME.ISO") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-unknown=1") != 0);
    ASSERT_TRUE(err[0] != '\0');

    return 0;
}

static int test_compat_modes(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-gc=1367"));
    ASSERT_EQ_U64(0x65u, opts.compat_mask);

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-gc=12345678"));
    ASSERT_EQ_U64(0xFFu, opts.compat_mask);

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-gc=0") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-gc=9") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-gc=abc") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-gc=") != 0);
    ASSERT_TRUE(err[0] != '\0');

    return 0;
}

static int test_lba_validation(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-lba=12345"));
    ASSERT_EQ_INT(1, opts.lba_count);
    ASSERT_EQ_U64(12345u, opts.lbas[0]);

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-ul", "-dvd=ul.12345678.SLUS_200.62",
                                "-lba=1,2,3,4,5,6,7,8,9,0xFFFFFFFF"));
    ASSERT_EQ_INT(10, opts.lba_count);
    ASSERT_EQ_U64(1u, opts.lbas[0]);
    ASSERT_EQ_U64(0xFFFFFFFFu, opts.lbas[9]);

    /* Fast-path USB without -dvd= when -lba, -elf, -media are all supplied */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-lba=0x1000", "-elf=SLUS_200.62", "-media=dvd"));
    ASSERT_EQ_INT(1, opts.lba_count);
    ASSERT_EQ_U64(0x1000u, opts.lbas[0]);
    ASSERT_EQ_INT(0x14, opts.media);

    /* 11 values must fail */
    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                           "-lba=1,2,3,4,5,6,7,8,9,10,11") != 0);
    ASSERT_TRUE(err[0] != '\0');

    /* > 0xFFFFFFFF must fail */
    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-lba=4294967296") != 0);
    ASSERT_TRUE(err[0] != '\0');

    /* Empty / malformed must fail */
    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-lba=") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-lba=100,") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-lba=100,,200") != 0);
    ASSERT_TRUE(err[0] != '\0');

    err[0] = '\0';
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-lba=-1") != 0);
    ASSERT_TRUE(err[0] != '\0');

    return 0;
}

static int test_smb_cli_and_paths(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    char prefix[32];
    char filename[80];
    uint8_t media = 0;

    /* Missing network / SMB credentials must fail fast */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
                           "-ip=192.168.1.10", "-nm=255.255.255.0", "-gw=192.168.1.1", "-smb-ip=192.168.1.2") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
                           "-nm=255.255.255.0", "-gw=192.168.1.1", "-smb-ip=192.168.1.2", "-smb-share=PS2SMB") != 0);

    /* Valid full SMB invocation */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/PS2/DVD/GAME.ISO",
                                "-ip=192.168.1.10", "-nm=255.255.255.0", "-gw=192.168.1.1",
                                "-ethmode=2", "-smb-ip=192.168.1.2", "-smb-port=1445",
                                "-smb-share=PS2SMB", "-smb-user=opl", "-smb-pass=secret"));
    ASSERT_EQ_INT(BSD_SMB, opts.bsd);
    ASSERT_STREQ("192.168.1.10", opts.ps2_ip);
    ASSERT_STREQ("255.255.255.0", opts.ps2_nm);
    ASSERT_STREQ("192.168.1.1", opts.ps2_gw);
    ASSERT_EQ_INT(2, opts.eth_mode);
    ASSERT_STREQ("192.168.1.2", opts.smb_ip);
    ASSERT_EQ_INT(1445, opts.smb_port);
    ASSERT_STREQ("PS2SMB", opts.smb_share);
    ASSERT_STREQ("PS2", opts.smb_prefix);
    ASSERT_EQ_INT(0x14, opts.media);
    ASSERT_STREQ("opl", opts.smb_user);
    ASSERT_STREQ("secret", opts.smb_pass);

    /* Invalid IP / port / ethmode */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
                           "-ip=999.168.1.10", "-nm=255.255.255.0", "-gw=192.168.1.1",
                           "-smb-ip=192.168.1.2", "-smb-share=PS2SMB") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
                           "-ip=192.168.1.10", "-nm=255.255.255.0", "-gw=192.168.1.1",
                           "-smb-ip=192.168.1.2", "-smb-port=0", "-smb-share=PS2SMB") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/GAME.ISO",
                           "-ip=192.168.1.10", "-nm=255.255.255.0", "-gw=192.168.1.1",
                           "-ethmode=5", "-smb-ip=192.168.1.2", "-smb-share=PS2SMB") != 0);

    /* Direct retroplore_parse_smb_dvd_path tests */
    ASSERT_EQ_INT(0, retroplore_parse_smb_dvd_path("/PS2/DVD/GAME.ISO", 0, NULL,
                                                   prefix, sizeof(prefix), &media,
                                                   filename, sizeof(filename), err, sizeof(err)));
    ASSERT_STREQ("PS2", prefix);
    ASSERT_EQ_INT(0x14, media);
    ASSERT_STREQ("GAME.ISO", filename);

    ASSERT_EQ_INT(0, retroplore_parse_smb_dvd_path("smb:\\CD\\DISC1.BIN", 0, "OPL",
                                                   prefix, sizeof(prefix), &media,
                                                   filename, sizeof(filename), err, sizeof(err)));
    ASSERT_STREQ("OPL", prefix);
    ASSERT_EQ_INT(0x12, media);
    ASSERT_STREQ("DISC1.BIN", filename);

    /* Reject non-CD/DVD non-UL paths */
    err[0] = '\0';
    ASSERT_TRUE(retroplore_parse_smb_dvd_path("/ISOS/GAME.ISO", 0, NULL,
                                              prefix, sizeof(prefix), &media,
                                              filename, sizeof(filename), err, sizeof(err)) != 0);
    ASSERT_TRUE(err[0] != '\0');

    /* Reject prefix >= 32 and filename >= 80 */
    ASSERT_TRUE(retroplore_parse_smb_dvd_path("/AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/DVD/GAME.ISO", 0, NULL,
                                              prefix, sizeof(prefix), &media,
                                              filename, sizeof(filename), err, sizeof(err)) != 0);
    ASSERT_TRUE(retroplore_parse_smb_dvd_path(
        "/DVD/AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA.ISO",
        0, NULL, prefix, sizeof(prefix), &media, filename, sizeof(filename), err, sizeof(err)) != 0);

    return 0;
}

static int test_ul_and_parts(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    char prefix[32];
    char filename[80];
    uint8_t media = 0;

    /* USB -ul strips .00 (including device: prefix without slash) */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-ul",
                                "-dvd=mass:/ul.12345678.SLUS_200.62.00"));
    ASSERT_EQ_INT(1, opts.is_ul);
    ASSERT_STREQ("mass:/ul.12345678.SLUS_200.62", opts.dvd);

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-ul",
                                "-dvd=mass:ul.12345678.SLUS_200.62.00"));
    ASSERT_STREQ("mass:ul.12345678.SLUS_200.62", opts.dvd);

    /* SMB -ul strips .00 in retroplore_parse_smb_dvd_path */
    ASSERT_EQ_INT(0, retroplore_parse_smb_dvd_path("/PS2/ul.12345678.SLUS_200.62.00", 1, NULL,
                                                   prefix, sizeof(prefix), &media,
                                                   filename, sizeof(filename), err, sizeof(err)));
    ASSERT_STREQ("PS2", prefix);
    ASSERT_STREQ("ul.12345678.SLUS_200.62", filename);

    /* -parts=1..10 */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-ul",
                                "-dvd=/ul.12345678.SLUS_200.62.00", "-parts=3",
                                "-ip=192.168.1.10", "-nm=255.255.255.0", "-gw=192.168.1.1",
                                "-smb-ip=192.168.1.2", "-smb-share=PS2SMB"));
    ASSERT_EQ_INT(3, opts.ul_parts);
    ASSERT_STREQ("/ul.12345678.SLUS_200.62", opts.dvd);

    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-ul", "-dvd=ul.12345678.SLUS_200.62", "-parts=0") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-ul", "-dvd=ul.12345678.SLUS_200.62", "-parts=11") != 0);

    return 0;
}

static int test_hdpro_and_ata_flags(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};

    /* Valid -hdpro */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-hdpro",
                                "-lba=2097152", "-elf=SLUS_200.62", "-lba48=1",
                                "-dma=mdma2", "-hdd-spindown=10"));
    ASSERT_EQ_INT(1, opts.hdpro);
    ASSERT_EQ_INT(1, opts.lba48);
    ASSERT_EQ_INT(RETROPLORE_DMA_MDMA2, opts.dma_mode);
    ASSERT_EQ_INT(10, opts.hdd_spindown);

    /* Missing -lba= */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-hdpro", "-dvd=hdl:GAME",
                           "-elf=SLUS_200.62", "-lba48=1") != 0);
    /* Missing -elf= */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-hdpro",
                           "-lba=2097152", "-lba48=1") != 0);
    /* Missing -lba48= */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-hdpro",
                           "-lba=2097152", "-elf=SLUS_200.62") != 0);
    /* Wrong -bsd= */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-hdpro",
                           "-lba=2097152", "-elf=SLUS_200.62", "-lba48=1") != 0);
    /* Multiple LBAs */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-hdpro",
                           "-lba=100,200", "-elf=SLUS_200.62", "-lba48=1") != 0);
    /* Invalid -dma= and -lba48= */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-dvd=hdl:GAME", "-dma=udma9") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-dvd=hdl:GAME", "-lba48=2") != 0);

    return 0;
}

static int test_pfs_path_parser(void)
{
    char part[64];
    char rel[256];

    ASSERT_EQ_INT(0, retroplore_parse_pfs_path("hdd0:+OPL:pfs:/VMC/card.bin", part, sizeof(part), rel, sizeof(rel)));
    ASSERT_STREQ("+OPL", part);
    ASSERT_STREQ("/VMC/card.bin", rel);

    ASSERT_EQ_INT(0, retroplore_parse_pfs_path("pfs0:/VMC/card.bin", part, sizeof(part), rel, sizeof(rel)));
    ASSERT_STREQ("+OPL", part);
    ASSERT_STREQ("/VMC/card.bin", rel);

    ASSERT_EQ_INT(0, retroplore_parse_pfs_path("hdd0:PP.HDL.GAME:pfs:/dir/file.bin", part, sizeof(part), rel, sizeof(rel)));
    ASSERT_STREQ("PP.HDL.GAME", part);
    ASSERT_STREQ("/dir/file.bin", rel);

    ASSERT_TRUE(retroplore_parse_pfs_path("mass:/VMC/card.bin", part, sizeof(part), rel, sizeof(rel)) != 0);
    ASSERT_TRUE(retroplore_parse_pfs_path("hdd0:+OPL", part, sizeof(part), rel, sizeof(rel)) != 0);
    ASSERT_TRUE(retroplore_parse_pfs_path("", part, sizeof(part), rel, sizeof(rel)) != 0);
    ASSERT_TRUE(retroplore_parse_pfs_path("hdd0:+OPL:pfs:/VMC/card.bin", part, 3, rel, sizeof(rel)) != 0);

    return 0;
}

static int test_gsm_parser(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};

    /* 8-field form pads k576p=0, dxdy=0, fieldfix=0 and preserves 64-bit display/syncv */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO",
                                "-gsm=0:2:1:0x000DF9FF01820190:0x8000000000000001:3:-10:20"));
    ASSERT_EQ_INT(1, opts.gsm_enabled);
    ASSERT_EQ_INT(8, opts.gsm_count);
    ASSERT_EQ_INT(0, opts.gsm.interlace);
    ASSERT_EQ_INT(2, opts.gsm.mode);
    ASSERT_EQ_INT(1, opts.gsm.ffmd);
    ASSERT_EQ_U64(0x000DF9FF01820190ULL, opts.gsm.display);
    ASSERT_EQ_U64(0x8000000000000001ULL, opts.gsm.syncv);
    ASSERT_EQ_U64(3u, opts.gsm.smode2);
    ASSERT_EQ_INT(-10, opts.gsm.dx);
    ASSERT_EQ_INT(20, opts.gsm.dy);
    ASSERT_EQ_INT(0, opts.gsm.k576p);
    ASSERT_EQ_INT(0, opts.gsm.dxdy);
    ASSERT_EQ_INT(0, opts.gsm.fieldfix);

    /* 11-field form */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO",
                                "-gsm=1:3:0:1234567890123:9876543210987:2:4:-8:1:2:3"));
    ASSERT_EQ_INT(1, opts.gsm_enabled);
    ASSERT_EQ_INT(11, opts.gsm_count);
    ASSERT_EQ_U64(1234567890123ULL, opts.gsm.display);
    ASSERT_EQ_U64(9876543210987ULL, opts.gsm.syncv);
    ASSERT_EQ_INT(1, opts.gsm.k576p);
    ASSERT_EQ_INT(2, opts.gsm.dxdy);
    ASSERT_EQ_INT(3, opts.gsm.fieldfix);

    /* Malformed field counts and non-numeric tokens fail */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-gsm=0:2:1:0:0:0:0") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-gsm=0:2:1:0:0:0:0:0:1") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-gsm=0:2:1:0:0:0:0:0:1:2:3:4") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-gsm=0:2:1:xyz:0:0:0:0") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-gsm=0:2:1::0:0:0:0") != 0);

    return 0;
}

static int test_elf_and_discid_and_misc(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                                "-core=093", "-elf=SLUS_200.62", "-discid=A1b2C3d4E5",
                                "-media=cd", "-layer1=1024000", "-logo", "-dbc",
                                "-exit=mc0:/BOOT/BOOT.ELF", "-coredir=host:cores",
                                "-mc0=mass:/VMC/0.bin", "-mc1=mass:/VMC/1.bin"));
    ASSERT_EQ_INT(CORE_093, opts.core);
    ASSERT_STREQ("cdrom0:\\SLUS_200.62;1", opts.elf);
    ASSERT_EQ_INT(1, opts.has_discid);
    ASSERT_EQ_INT(0xA1, opts.discid[0]);
    ASSERT_EQ_INT(0xB2, opts.discid[1]);
    ASSERT_EQ_INT(0xC3, opts.discid[2]);
    ASSERT_EQ_INT(0xD4, opts.discid[3]);
    ASSERT_EQ_INT(0xE5, opts.discid[4]);
    ASSERT_EQ_INT(0x12, opts.media);
    ASSERT_EQ_U64(1024000u, opts.layer1);
    ASSERT_EQ_INT(1, opts.logo);
    ASSERT_EQ_INT(1, opts.dbc);
    ASSERT_STREQ("mc0:/BOOT/BOOT.ELF", opts.exit_path);
    ASSERT_STREQ("host:cores", opts.coredir);
    ASSERT_STREQ("mass:/VMC/0.bin", opts.mc0);
    ASSERT_STREQ("mass:/VMC/1.bin", opts.mc1);

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                                "-elf=cdrom0:\\SLUS_200.62;1"));
    ASSERT_STREQ("cdrom0:\\SLUS_200.62;1", opts.elf);

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                                "-elf=cdrom0:/SUB/GAME.ELF"));
    ASSERT_STREQ("cdrom0:\\SUB\\GAME.ELF;1", opts.elf);

    /* Leading slash/backslash without cdrom0: must not produce double backslash */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                                "-elf=/SLUS_200.62"));
    ASSERT_STREQ("cdrom0:\\SLUS_200.62;1", opts.elf);
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                                "-elf=\\SUB\\GAME.ELF"));
    ASSERT_STREQ("cdrom0:\\SUB\\GAME.ELF;1", opts.elf);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-elf=/") != 0);

    /* -exit= 31-byte cap and no spaces/tabs */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                                "-exit=mc0:/BOOT/123456789012345678901"));
    ASSERT_EQ_INT(31, (int)strlen(opts.exit_path));
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                           "-exit=mc0:/BOOT/1234567890123456789012") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                           "-exit=mc0:/MY BOOT.ELF") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                           "-exit=mc0:/MY\tBOOT.ELF") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                           "-exit=") != 0);

    /* media_explicit tracking for SMB/USB fast-path safety */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/G.ISO",
                                "-elf=SLUS_200.62", "-ip=192.168.1.10", "-nm=255.255.255.0",
                                "-gw=192.168.1.1", "-smb-ip=192.168.1.2", "-smb-share=PS2SMB"));
    ASSERT_EQ_INT(RETROPLORE_MEDIA_DVD, opts.media);
    ASSERT_EQ_INT(0, opts.media_explicit);

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=smb", "-dvd=/DVD/G.ISO",
                                "-elf=SLUS_200.62", "-media=dvd",
                                "-ip=192.168.1.10", "-nm=255.255.255.0",
                                "-gw=192.168.1.1", "-smb-ip=192.168.1.2", "-smb-share=PS2SMB"));
    ASSERT_EQ_INT(RETROPLORE_MEDIA_DVD, opts.media);
    ASSERT_EQ_INT(1, opts.media_explicit);

    /* Decimal vs explicit 0x/0X hex parsing (no octal surprise on leading zero) */
    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=ata", "-dvd=hdl:GAME",
                                "-lba=010", "-hdd-spindown=010",
                                "-gsm=00:08:-08:0x10:0X20:010:-0x10:0x0F"));
    ASSERT_EQ_U64(10u, opts.lbas[0]);
    ASSERT_EQ_INT(10, opts.hdd_spindown);
    ASSERT_EQ_INT(0, opts.gsm.interlace);
    ASSERT_EQ_INT(8, opts.gsm.mode);
    ASSERT_EQ_INT(-8, opts.gsm.ffmd);
    ASSERT_EQ_U64(0x10u, opts.gsm.display);
    ASSERT_EQ_U64(0x20u, opts.gsm.syncv);
    ASSERT_EQ_U64(10u, opts.gsm.smode2);
    ASSERT_EQ_INT(-16, opts.gsm.dx);
    ASSERT_EQ_INT(15, opts.gsm.dy);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-lba=0x") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO",
                           "-gsm=0:0:0:0:0:0:-0x:0") != 0);

    /* Invalid -elf=, -discid=, -core=, -media= */
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-elf=") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-discid=12345") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-discid=12345678901") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-discid=123456789G") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-core=100") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/G.ISO", "-media=bd") != 0);

    return 0;
}

static int test_mx4sio_cli(void)
{
    retroplore_opts_t opts;
    char err[256] = {0};
    int slot;

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=mx4sio:/DVD/GAME.ISO",
                                "-moddir=mass:/retrOPLore/modules", "-core=093"));
    ASSERT_EQ_INT(BSD_MX4SIO, opts.bsd);
    ASSERT_EQ_INT(CORE_093, opts.core);
    ASSERT_STREQ("mass:/retrOPLore/modules", opts.moddir);
    ASSERT_STREQ("DVD/GAME.ISO", retroplore_mx4sio_path(opts.dvd, &slot));
    ASSERT_EQ_INT(-1, slot);

    ASSERT_EQ_INT(0, PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=mass1:/CD/GAME.iso",
                                "-moddir=host:modules"));
    ASSERT_EQ_INT(CORE_093PLUS, opts.core);
    ASSERT_STREQ("CD/GAME.iso", retroplore_mx4sio_path(opts.dvd, &slot));
    ASSERT_EQ_INT(1, slot);

    ASSERT_TRUE(retroplore_mx4sio_path("mass10:/GAME.ISO", &slot) == NULL);
    ASSERT_TRUE(retroplore_mx4sio_path("hdd0:/GAME.ISO", &slot) == NULL);
    ASSERT_TRUE(retroplore_mx4sio_path("/DVD/GAME.ZSO", &slot) == NULL);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=/DVD/GAME.ISO") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=/DVD/GAME.ISO",
                           "-moddir=host:modules", "-lba=1") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=/DVD/GAME.ISO",
                           "-moddir=host:modules", "-ul") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=/DVD/GAME.ISO",
                           "-moddir=host:modules", "-mc0=mass:/VMC/game.bin") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=mx4sio", "-dvd=/DVD/GAME.ISO",
                           "-moddir=host:modules", "-coredir=host:oldcore") != 0);
    ASSERT_TRUE(PARSE_ARGS(&opts, err, "retroplore", "-bsd=usb", "-dvd=/DVD/GAME.ISO", "-moddir=host:modules") != 0);
    return 0;
}

int main(void)
{
    RUN_TEST(test_defaults);
    RUN_TEST(test_required_and_unknown_flags);
    RUN_TEST(test_compat_modes);
    RUN_TEST(test_lba_validation);
    RUN_TEST(test_smb_cli_and_paths);
    RUN_TEST(test_ul_and_parts);
    RUN_TEST(test_hdpro_and_ata_flags);
    RUN_TEST(test_pfs_path_parser);
    RUN_TEST(test_gsm_parser);
    RUN_TEST(test_elf_and_discid_and_misc);
    RUN_TEST(test_mx4sio_cli);

    printf("test_cli: %d/%d passed\n", g_tests_run - g_tests_failed, g_tests_run);
    return g_tests_failed ? 1 : 0;
}
