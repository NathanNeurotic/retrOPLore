#define NEWLIB_PORT_AWARE

#include "resolvers.h"
#include "patch_settings.h"

#include <fileXio_rpc.h>
#include <hdd-ioctl.h>
#include <kernel.h>
#include <loadfile.h>
#include <smod.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern unsigned char ps2dev9_irx[];
extern unsigned int size_ps2dev9_irx;
extern unsigned char ps2atad_irx[];
extern unsigned int size_ps2atad_irx;
extern unsigned char ps2hdd_irx[];
extern unsigned int size_ps2hdd_irx;

#define HDL_APA_EXT_OFFSET   0x100000u
#define HDL_APA_PART_HDR_SZ  4096u
#define HDL_SECTOR_BYTES     512u
#define HDL_NUM_PART_SPECS   65

typedef struct {
    uint32_t part_offset;
    uint32_t data_start;
    uint32_t part_size;
} hdl_partspecs_t;

typedef struct {
    uint32_t checksum;
    uint32_t magic;
    char gamename[160];
    uint8_t compat_flags;
    uint8_t pad[3];
    char startup[60];
    uint32_t layer1_start;
    uint32_t discType;
    int32_t num_partitions;
    hdl_partspecs_t part_specs[HDL_NUM_PART_SPECS];
} hdl_apa_header_t;

typedef char check_hdl_apa_hdr_sz[(sizeof(hdl_apa_header_t) == 1024) ? 1 : -1];

static void set_err(char *errbuf, size_t errlen, const char *fmt, ...)
{
    va_list ap;

    if (!errbuf || errlen == 0u)
        return;
    va_start(ap, fmt);
    vsnprintf(errbuf, errlen, fmt, ap);
    va_end(ap);
}

static int ascii_tolower(int c)
{
    if (c >= 'A' && c <= 'Z')
        return c + ('a' - 'A');
    return c;
}

static int ascii_strncasecmp(const char *a, const char *b, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        int ca = ascii_tolower((unsigned char)a[i]);
        int cb = ascii_tolower((unsigned char)b[i]);
        if (ca != cb || ca == '\0')
            return ca - cb;
    }
    return 0;
}

static uint16_t build_common_flags(const retroplore_opts_t *opts)
{
    uint16_t flags = 0;

    if (opts->compat_mask & RETROPLORE_COMPAT_MODE_1)
        flags |= IOPCORE_COMPAT_ACCU_READS;
    if (opts->compat_mask & RETROPLORE_COMPAT_MODE_2)
        flags |= IOPCORE_COMPAT_ALT_READ;
    if (opts->compat_mask & RETROPLORE_COMPAT_MODE_4)
        flags |= IOPCORE_COMPAT_0_PSS;
    if (opts->compat_mask & RETROPLORE_COMPAT_MODE_5)
        flags |= IOPCORE_COMPAT_EMU_DVDDL;
    if (!(opts->compat_mask & RETROPLORE_COMPAT_MODE_6))
        flags |= IOPCORE_ENABLE_POFF;

    return flags;
}

static int iop_mod_loaded(const char *iop_name)
{
    smod_mod_info_t info;
    return smod_get_mod_by_name(iop_name, &info) != 0;
}

static int ensure_irx_buf(
    const char *label,
    const char *iop_mod_name,
    void *buf,
    unsigned int size,
    char *errbuf,
    size_t errlen)
{
    int mod_res = 0;
    int id;

    if (iop_mod_name && iop_mod_loaded(iop_mod_name))
        return 0;

    id = SifExecModuleBuffer(buf, size, 0, NULL, &mod_res);
    if (id < 0) {
        set_err(errbuf, errlen, "failed to load %s IRX (%d)", label, id);
        return -1;
    }
    return 0;
}

static int load_hdd_stack(char *errbuf, size_t errlen)
{
    if (ensure_irx_buf("ps2dev9", "dev9", ps2dev9_irx, size_ps2dev9_irx, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("ps2atad", "atad", ps2atad_irx, size_ps2atad_irx, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("ps2hdd", "hdd_driver", ps2hdd_irx, size_ps2hdd_irx, errbuf, errlen) != 0)
        return -1;

    fileXioInit();
    return 0;
}

static u8 minutes_to_ata_idle(int minutes)
{
    if (minutes <= 0)
        return 0u;
    if (minutes <= 20)
        return (u8)(minutes * 12);
    if (minutes < 30)
        return 240u;
    {
        int val = 240 + (minutes / 30);
        return (u8)(val > 251 ? 251 : val);
    }
}

static int normalize_startup_elf(const char *raw, char *out, size_t cap)
{
    char inner[64];
    const char *p = raw;
    size_t len;
    size_t i;
    int written;

    if (!raw || raw[0] == '\0' || !out || cap == 0u)
        return -1;

    if (ascii_strncasecmp(p, "cdrom0:", 7) == 0) {
        p += 7;
        while (*p == '/' || *p == '\\')
            p++;
    }

    len = strlen(p);
    if (len == 0u || len >= sizeof(inner))
        return -1;

    memcpy(inner, p, len + 1u);
    for (i = 0; i < len; i++) {
        if (inner[i] == '/')
            inner[i] = '\\';
    }

    if (len >= 2u && inner[len - 2u] == ';' && inner[len - 1u] == '1')
        inner[len - 2u] = '\0';

    if (inner[0] == '\0')
        return -1;

    written = snprintf(out, cap, "cdrom0:\\%s;1", inner);
    if (written < 0 || (size_t)written >= cap)
        return -1;
    return 0;
}

static int find_hdl_partition_lba(const char *dvd, uint32_t *out_lba, char *errbuf, size_t errlen)
{
    const char *part_name = dvd;
    iox_dirent_t dirent;
    int dfd;
    int found = 0;

    if (!dvd || dvd[0] == '\0') {
        set_err(errbuf, errlen, "HDD -dvd= partition name is empty");
        return -1;
    }

    if (ascii_strncasecmp(part_name, "hdl:", 4) == 0)
        part_name += 4;
    while (*part_name == '/')
        part_name++;

    if (part_name[0] == '\0') {
        set_err(errbuf, errlen, "HDD -dvd= partition name is empty");
        return -1;
    }

    dfd = fileXioDopen("hdd0:");
    if (dfd < 0) {
        set_err(errbuf, errlen, "failed to open hdd0: directory (%d)", dfd);
        return -1;
    }

    while (fileXioDread(dfd, &dirent) > 0) {
        if (dirent.stat.mode == APA_TYPE_HDL &&
            !(dirent.stat.attr & APA_FLAG_SUB) &&
            strncmp(dirent.name, part_name, APA_IDMAX) == 0) {
            *out_lba = dirent.stat.private_5 +
                       (HDL_APA_EXT_OFFSET + HDL_APA_PART_HDR_SZ) / HDL_SECTOR_BYTES;
            found = 1;
            break;
        }
    }

    fileXioDclose(dfd);

    if (!found) {
        set_err(errbuf, errlen, "HDL partition '%s' not found on hdd0:", part_name);
        return -1;
    }
    return 0;
}

int retroplore_resolve_hdd(
    retroplore_opts_t *opts,
    void *settings_out,
    size_t settings_cap,
    char *errbuf,
    size_t errlen)
{
    struct cdvdman_settings_hdd *hdd;
    uint32_t lba_start = 0;
    int status;

    if (!opts || !settings_out || settings_cap < sizeof(*hdd)) {
        set_err(errbuf, errlen, "invalid HDD resolver arguments");
        return -1;
    }
    if (opts->bsd != BSD_ATA) {
        set_err(errbuf, errlen, "retroplore_resolve_hdd called with non-ATA backend");
        return -1;
    }

    hdd = (struct cdvdman_settings_hdd *)settings_out;
    memset(hdd, 0, sizeof(*hdd));

    if (opts->hdpro) {
        if (opts->lba_count != 1 || opts->elf[0] == '\0' || (opts->lba48 != 0 && opts->lba48 != 1)) {
            set_err(errbuf, errlen, "-hdpro requires -lba=, -elf=, and -lba48=0|1");
            return -1;
        }
        hdd->common.NumParts = 1u;
        hdd->common.media = (uint8_t)opts->lba48;
        hdd->common.flags = build_common_flags(opts);
        hdd->common.layer1_start = opts->layer1;
        if (opts->has_discid)
            memcpy(hdd->common.DiscID, opts->discid, 5);
        hdd->lba_start = opts->lbas[0];
        return 0;
    }

    if (load_hdd_stack(errbuf, errlen) != 0)
        return -1;

    status = fileXioDevctl("hdd0:", HDIOC_STATUS, NULL, 0, NULL, 0);
    if (status != 0) {
        set_err(errbuf, errlen, "HDD not ready or not APA-formatted (status=%d)", status);
        return -1;
    }

    {
        u8 standby = minutes_to_ata_idle(opts->hdd_spindown);
        fileXioDevctl("hdd0:", HDIOC_IDLE, &standby, sizeof(standby), NULL, 0);
    }

    if (opts->lba48 < 0) {
        int is48 = fileXioDevctl("hdd0:", HDIOC_ISLBA48, NULL, 0, NULL, 0);
        if (is48 < 0) {
            set_err(errbuf, errlen, "failed to probe HDD 48-bit LBA support (%d)", is48);
            return -1;
        }
        opts->lba48 = (is48 > 0) ? 1 : 0;
    }

    if (opts->lba_count == 1) {
        lba_start = opts->lbas[0];
    } else {
        if (find_hdl_partition_lba(opts->dvd, &lba_start, errbuf, errlen) != 0)
            return -1;
    }

    if (opts->elf[0] == '\0' || opts->layer1 == 0u || opts->media == RETROPLORE_MEDIA_UNSET) {
        hddAtaTransfer_t xfer;
        u8 hdr_buf[1024] __attribute__((aligned(64)));
        const hdl_apa_header_t *hdr;
        int rc;

        xfer.lba = lba_start;
        xfer.size = 2u;
        rc = fileXioDevctl("hdd0:", HDIOC_READSECTOR, &xfer, sizeof(xfer), hdr_buf, sizeof(hdr_buf));
        if (rc != 0) {
            set_err(errbuf, errlen, "failed to read HDL APA header at LBA %lu (%d)", (unsigned long)lba_start, rc);
            return -1;
        }

        hdr = (const hdl_apa_header_t *)hdr_buf;
        if (opts->elf[0] == '\0') {
            char startup_copy[61];
            memcpy(startup_copy, hdr->startup, 60u);
            startup_copy[60] = '\0';
            if (normalize_startup_elf(startup_copy, opts->elf, sizeof(opts->elf)) != 0) {
                set_err(errbuf, errlen, "HDL APA header at LBA %lu is missing startup ELF", (unsigned long)lba_start);
                return -1;
            }
        }
        if (opts->layer1 == 0u)
            opts->layer1 = hdr->layer1_start;
        if (opts->media == RETROPLORE_MEDIA_UNSET && hdr->discType != 0u)
            opts->media = (uint8_t)hdr->discType;
    }

    hdd->common.NumParts = 1u;
    hdd->common.media = (uint8_t)(opts->lba48 ? 1 : 0);
    hdd->common.flags = build_common_flags(opts);
    hdd->common.layer1_start = opts->layer1;
    if (opts->has_discid)
        memcpy(hdd->common.DiscID, opts->discid, 5);
    hdd->lba_start = lba_start;

    return 0;
}
