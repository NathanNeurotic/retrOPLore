#define NEWLIB_PORT_AWARE

#include "resolvers.h"
#include "coredir.h"
#include "iso_meta.h"
#include "patch_settings.h"

#include <delaythread.h>
#include <fileXio_rpc.h>
#include <io_common.h>
#include <kernel.h>
#include <loadfile.h>
#include <smod.h>
#include <usbhdfsd-common.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern unsigned char usbd_irx[];
extern unsigned int size_usbd_irx;
extern unsigned char bdm_irx[];
extern unsigned int size_bdm_irx;
extern unsigned char usbmass_bd_irx[];
extern unsigned int size_usbmass_bd_irx;
extern unsigned char bdmfs_fatfs_irx[];
extern unsigned int size_bdmfs_fatfs_irx;

#define USB_UL_PART_SECTORS 0x80000u
#define USB_SECTOR_SIZE     2048u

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

static int load_usb_stack(char *errbuf, size_t errlen)
{
    int i;

    if (ensure_irx_buf("usbd", "USB_driver", usbd_irx, size_usbd_irx, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("bdm", "bdm", bdm_irx, size_bdm_irx, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("usbmass_bd", "usbmass_bd", usbmass_bd_irx, size_usbmass_bd_irx, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("bdmfs_fatfs", "bdmff", bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, errbuf, errlen) != 0)
        return -1;

    fileXioInit();

    for (i = 0; i < 30; i++) {
        int dfd = fileXioDopen("mass0:/");
        if (dfd >= 0) {
            fileXioDclose(dfd);
            return 0;
        }
        DelayThread(100000);
    }

    set_err(errbuf, errlen, "timed out waiting for mass0: mount");
    return -1;
}

static int normalize_mass_path(const char *dvd, char *out, size_t cap, char *errbuf, size_t errlen)
{
    const char *p = dvd;
    size_t i;
    int written;

    if (!dvd || dvd[0] == '\0') {
        set_err(errbuf, errlen, "USB -dvd= path is empty");
        return -1;
    }

    if (ascii_strncasecmp(p, "mass0:", 6) == 0)
        p += 6;
    else if (ascii_strncasecmp(p, "mass:", 5) == 0)
        p += 5;

    while (*p == '/' || *p == '\\')
        p++;

    if (*p == '\0') {
        set_err(errbuf, errlen, "USB -dvd= path has no file component");
        return -1;
    }

    written = snprintf(out, cap, "mass0:/%s", p);
    if (written < 0 || (size_t)written >= cap) {
        set_err(errbuf, errlen, "USB path exceeds %zu bytes", cap - 1u);
        return -1;
    }

    for (i = 7u; out[i] != '\0'; i++) {
        if (out[i] == '\\')
            out[i] = '/';
    }
    return 0;
}

static uint8_t infer_media_from_path(const char *path)
{
    const char *p = path;

    while (*p) {
        if (ascii_strncasecmp(p, "/cd/", 4) == 0 || ascii_strncasecmp(p, "\\cd\\", 4) == 0)
            return RETROPLORE_MEDIA_CD;
        if (ascii_strncasecmp(p, "/dvd/", 5) == 0 || ascii_strncasecmp(p, "\\dvd\\", 5) == 0)
            return RETROPLORE_MEDIA_DVD;
        p++;
    }
    return RETROPLORE_MEDIA_UNSET;
}

static int check_block_file_extent(
    int fd,
    const char *path,
    uint64_t required_sectors,
    uint32_t *out_lba,
    char *errbuf,
    size_t errlen)
{
    u64 start_lba = (u64)-1;
    bd_fragment_t extents[2];
    int frags;

    if (fileXioIoctl2(fd, USBMASS_IOCTL_GET_LBA, NULL, 0, &start_lba, sizeof(start_lba)) < 0 ||
        start_lba == (u64)-1) {
        set_err(errbuf, errlen, "failed to query LBA for '%s'", path);
        return -1;
    }

    memset(extents, 0xFF, sizeof(extents));
    frags = fileXioIoctl2(fd, USBMASS_IOCTL_GET_FRAGLIST, NULL, 0, extents, sizeof(extents));
    if (frags != 1 || extents[0].sector != start_lba || extents[0].count == 0u) {
        set_err(errbuf, errlen, "image '%s' is fragmented (extents=%d)", path, frags);
        return -1;
    }

    if (start_lba > 0xFFFFFFFFULL ||
        (start_lba + (u64)extents[0].count - 1ULL) > 0xFFFFFFFFULL) {
        set_err(errbuf, errlen, "image '%s' exceeds 32-bit LBA limit (>2 TB)", path);
        return -1;
    }
    if (extents[0].count < required_sectors) {
        set_err(errbuf, errlen, "extent for '%s' is shorter than the ISO", path);
        return -1;
    }

    *out_lba = (uint32_t)start_lba;
    return 0;
}

typedef struct {
    int fds[RETROPLORE_ISO_MAX_PARTS];
    int num_parts;
    int is_ul;
} usb_reader_ctx_t;

static int usb_read_sectors(void *ctx_ptr, uint32_t lsn, uint32_t count, void *buf)
{
    usb_reader_ctx_t *ctx = (usb_reader_ctx_t *)ctx_ptr;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t i;

    for (i = 0; i < count; i++) {
        uint32_t cur = lsn + i;
        int part = ctx->is_ul ? (int)(cur / USB_UL_PART_SECTORS) : 0;
        uint32_t part_lsn = ctx->is_ul ? (cur % USB_UL_PART_SECTORS) : cur;
        s64 byte_off = (s64)part_lsn * (s64)USB_SECTOR_SIZE;

        if (part < 0 || part >= ctx->num_parts || ctx->fds[part] < 0)
            return -1;
        if (fileXioLseek64(ctx->fds[part], byte_off, FIO_SEEK_SET) != byte_off)
            return -1;
        if (fileXioRead(ctx->fds[part], dst + (size_t)i * USB_SECTOR_SIZE, USB_SECTOR_SIZE) != (int)USB_SECTOR_SIZE)
            return -1;
    }
    return 0;
}

static void close_usb_fds(usb_reader_ctx_t *ctx)
{
    int i;

    for (i = 0; i < RETROPLORE_ISO_MAX_PARTS; i++) {
        if (ctx->fds[i] >= 0) {
            fileXioClose(ctx->fds[i]);
            ctx->fds[i] = -1;
        }
    }
}

int retroplore_resolve_usb(
    retroplore_opts_t *opts,
    void *settings_out,
    size_t settings_cap,
    char *errbuf,
    size_t errlen)
{
    struct cdvdman_settings_usb *usb;
    char base_path[280];
    usb_reader_ctx_t rctx;
    uint32_t lbas[RETROPLORE_ISO_MAX_PARTS];
    uint64_t total_bytes = 0;
    int num_parts = 0;
    int i;

    if (!opts || !settings_out || settings_cap < sizeof(*usb)) {
        set_err(errbuf, errlen, "invalid USB resolver arguments");
        return -1;
    }
    if (opts->bsd != BSD_USB) {
        set_err(errbuf, errlen, "retroplore_resolve_usb called with non-USB backend");
        return -1;
    }

    usb = (struct cdvdman_settings_usb *)settings_out;
    memset(usb, 0, sizeof(*usb));

    /* Fast-path: caller provided raw LBA(s), startup ELF, and media type. */
    if (opts->lba_count > 0 && opts->elf[0] != '\0' && opts->media != RETROPLORE_MEDIA_UNSET) {
        if (!opts->is_ul && opts->lba_count != 1) {
            set_err(errbuf, errlen, "USB ISO fast-path requires exactly 1 -lba= value");
            return -1;
        }
        if (opts->lba_count > RETROPLORE_ISO_MAX_PARTS) {
            set_err(errbuf, errlen, "USB fast-path supports at most %d LBAs", RETROPLORE_ISO_MAX_PARTS);
            return -1;
        }

        usb->common.NumParts = (uint8_t)opts->lba_count;
        usb->common.media = opts->media;
        usb->common.flags = build_common_flags(opts);
        usb->common.layer1_start = opts->layer1;
        if (opts->has_discid)
            memcpy(usb->common.DiscID, opts->discid, 5);
        for (i = 0; i < opts->lba_count; i++)
            usb->LBAs[i] = opts->lbas[i];
        return 0;
    }

    if (normalize_mass_path(opts->dvd, base_path, sizeof(base_path), errbuf, errlen) != 0)
        return -1;

    if (load_usb_stack(errbuf, errlen) != 0)
        return -1;

    for (i = 0; i < RETROPLORE_ISO_MAX_PARTS; i++) {
        rctx.fds[i] = -1;
        lbas[i] = 0;
    }
    rctx.num_parts = 0;
    rctx.is_ul = opts->is_ul;

    if (!opts->is_ul) {
        s64 fsize;
        int fd = fileXioOpen(base_path, FIO_O_RDONLY);

        if (fd < 0) {
            set_err(errbuf, errlen, "failed to open USB ISO '%s' (%d)", base_path, fd);
            return -1;
        }
        rctx.fds[0] = fd;
        rctx.num_parts = 1;
        num_parts = 1;

        if (check_block_file_extent(fd, base_path, 0, &lbas[0], errbuf, errlen) != 0) {
            close_usb_fds(&rctx);
            return -1;
        }

        fsize = fileXioLseek64(fd, 0, FIO_SEEK_END);
        if (fsize > 0)
            total_bytes = (uint64_t)fsize;
    } else {
        char part_path[292];

        for (i = 0; i < RETROPLORE_ISO_MAX_PARTS; i++) {
            int n = snprintf(part_path, sizeof(part_path), "%s.%02x", base_path, (unsigned int)i);
            int fd;
            s64 fsize;

            if (n < 0 || (size_t)n >= sizeof(part_path)) {
                close_usb_fds(&rctx);
                set_err(errbuf, errlen, "USB -ul part path too long");
                return -1;
            }

            fd = fileXioOpen(part_path, FIO_O_RDONLY);
            if (fd < 0) {
                if (i == 0) {
                    close_usb_fds(&rctx);
                    set_err(errbuf, errlen, "failed to open USB -ul part '%s' (%d)", part_path, fd);
                    return -1;
                }
                break;
            }

            rctx.fds[i] = fd;
            num_parts++;
            rctx.num_parts = num_parts;

            if (check_block_file_extent(fd, part_path, 0, &lbas[i], errbuf, errlen) != 0) {
                close_usb_fds(&rctx);
                return -1;
            }

            fsize = fileXioLseek64(fd, 0, FIO_SEEK_END);
            if (fsize > 0)
                total_bytes += (uint64_t)fsize;
        }

        if (num_parts == RETROPLORE_ISO_MAX_PARTS) {
            int n = snprintf(part_path, sizeof(part_path), "%s.%02x", base_path, (unsigned int)RETROPLORE_ISO_MAX_PARTS);
            if (n > 0 && (size_t)n < sizeof(part_path)) {
                int extra_fd = fileXioOpen(part_path, FIO_O_RDONLY);
                if (extra_fd >= 0) {
                    fileXioClose(extra_fd);
                    close_usb_fds(&rctx);
                    set_err(errbuf, errlen, "USB -ul image exceeds maximum %d parts", RETROPLORE_ISO_MAX_PARTS);
                    return -1;
                }
            }
        }
    }

    if (opts->elf[0] == '\0' || opts->media == RETROPLORE_MEDIA_UNSET ||
        (opts->media == RETROPLORE_MEDIA_DVD && opts->layer1 == 0u)) {
        char probed_elf[64];
        uint8_t probed_media = RETROPLORE_MEDIA_UNSET;
        uint32_t probed_layer1 = 0;
        uint8_t probed_discid[5];
        uint32_t total_sectors = (uint32_t)(total_bytes / USB_SECTOR_SIZE);
        int need_meta = (opts->elf[0] == '\0' || opts->media == RETROPLORE_MEDIA_UNSET);
        int rc;

        probed_elf[0] = '\0';
        rc = retroplore_probe_iso_meta(
            usb_read_sectors,
            &rctx,
            total_sectors,
            opts->elf[0] == '\0' ? probed_elf : NULL,
            sizeof(probed_elf),
            &probed_media,
            &probed_layer1,
            probed_discid);
        if (rc != 0) {
            if (need_meta) {
                close_usb_fds(&rctx);
                set_err(errbuf, errlen, "failed to probe ISO9660/SYSTEM.CNF metadata from USB image");
                return -1;
            }
        } else {
            if (opts->elf[0] == '\0')
                memcpy(opts->elf, probed_elf, sizeof(opts->elf));
            if (opts->media == RETROPLORE_MEDIA_UNSET) {
                uint8_t path_media = infer_media_from_path(base_path);
                opts->media = (path_media != RETROPLORE_MEDIA_UNSET) ? path_media : probed_media;
            }
            if (opts->layer1 == 0u)
                opts->layer1 = probed_layer1;
        }
    }

    close_usb_fds(&rctx);

    usb->common.NumParts = (uint8_t)num_parts;
    usb->common.media = opts->media;
    usb->common.flags = build_common_flags(opts);
    usb->common.layer1_start = opts->layer1;
    if (opts->has_discid)
        memcpy(usb->common.DiscID, opts->discid, 5);
    for (i = 0; i < num_parts; i++)
        usb->LBAs[i] = lbas[i];

    return 0;
}

static int stage_mx4sio_driver(
    const char *moddir,
    retroplore_external_driver_t *driver,
    char *errbuf,
    size_t errlen)
{
    const uint8_t *header;
    int owned;

    if (retroplore_moddir_init(moddir, errbuf, errlen) != 0)
        return -1;
    if (retroplore_coredir_resolve_blob(moddir, RETROPLORE_MX4SIO_MODULE, NULL, 0,
                                      &driver->data, &driver->size, &owned) != 0 || !driver->data) {
        set_err(errbuf, errlen, "cannot read %s from -moddir=%s", RETROPLORE_MX4SIO_MODULE, moddir);
        return -1;
    }

    header = driver->data;
    if (driver->size < 52u || memcmp(header, "\177ELF\1\1\1", 7) != 0 ||
        (header[16] != 0x80 && header[16] != 0x81) || header[17] != 0xff ||
        header[18] != 8 || header[19] != 0) {
        set_err(errbuf, errlen, "%s is not a little-endian MIPS IOP module", RETROPLORE_MX4SIO_MODULE);
        return -1;
    }
    return 0;
}

static int open_mx4sio_iso(
    const char *relative,
    int requested_slot,
    char *path,
    size_t path_cap,
    uint32_t *device_id,
    char *errbuf,
    size_t errlen)
{
    int first_slot = requested_slot < 0 ? 0 : requested_slot;
    int last_slot = requested_slot < 0 ? 9 : requested_slot;
    int attempt;
    int saw_card = 0;

    for (attempt = 0; attempt < 50; attempt++) {
        int slot;

        for (slot = first_slot; slot <= last_slot; slot++) {
            char mount[] = "mass0:/";
            char name[16] = {0};
            u32 sector_size = 0;
            int raw_device_id = -1;
            int dir;
            int fd;
            int n;
            size_t i;

            mount[4] = '0' + slot;
            dir = fileXioDopen(mount);
            if (dir < 0)
                continue;

            n = fileXioIoctl2(dir, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, name, sizeof(name) - 1);
            if (n >= 0 && strcmp(name, RETROPLORE_MX4SIO_DRIVER) == 0) {
                saw_card = 1;
                n = fileXioIoctl2(dir, USBMASS_IOCTL_GET_DEVICE_NUMBER, NULL, 0,
                                  &raw_device_id, sizeof(raw_device_id));
            }
            fileXioDclose(dir);
            if (n < 0 || raw_device_id < 0)
                continue;

            if (fileXioDevctl(mount, USBMASS_DEVCTL_GET_SECTOR_SIZE, NULL, 0,
                              &sector_size, sizeof(sector_size)) < 0 || sector_size != RETROPLORE_BDM_SECTOR_SIZE) {
                set_err(errbuf, errlen, "MX4SIO volume %s does not report 512-byte sectors", mount);
                return -1;
            }
            n = snprintf(path, path_cap, "%s%s", mount, relative);
            if (n < 0 || (size_t)n >= path_cap) {
                set_err(errbuf, errlen, "MX4SIO ISO path is too long");
                return -1;
            }
            for (i = strlen(mount); path[i] != '\0'; i++) {
                if (path[i] == '\\')
                    path[i] = '/';
            }
            fd = fileXioOpen(path, FIO_O_RDONLY);
            if (fd >= 0) {
                *device_id = (uint32_t)raw_device_id;
                return fd;
            }
        }
        DelayThread(100000);
    }

    if (saw_card)
        set_err(errbuf, errlen, "could not open '%s' on an MX4SIO volume", relative);
    else
        set_err(errbuf, errlen, "timed out waiting for an MX4SIO volume at the requested path");
    return -1;
}

int retroplore_resolve_mx4sio(
    retroplore_opts_t *opts,
    struct cdvdman_settings_bdm *settings,
    retroplore_external_driver_t *driver,
    char *errbuf,
    size_t errlen)
{
    char path[280];
    char probed_elf[64] = {0};
    uint8_t probed_media = RETROPLORE_MEDIA_UNSET;
    uint32_t probed_layer1 = 0;
    usb_reader_ctx_t reader = {{0}, 1, 0};
    int slot;
    const char *relative = retroplore_mx4sio_path(opts->dvd, &slot);
    s64 size;
    int fd;
    int result = -1;

    if (!relative) {
        set_err(errbuf, errlen, "invalid MX4SIO ISO path");
        return -1;
    }
    if (stage_mx4sio_driver(opts->moddir, driver, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("bdm", "bdm", bdm_irx, size_bdm_irx, errbuf, errlen) != 0 ||
        ensure_irx_buf("bdmfs_fatfs", "bdmff", bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, errbuf, errlen) != 0 ||
        ensure_irx_buf("mx4sio", "mx4sio", driver->data, driver->size, errbuf, errlen) != 0)
        return -1;

    fd = open_mx4sio_iso(relative, slot, path, sizeof(path), &settings->device_id, errbuf, errlen);
    if (fd < 0)
        return -1;

    size = fileXioLseek64(fd, 0, FIO_SEEK_END);
    if (size <= 0 || size % USB_SECTOR_SIZE != 0 || size / USB_SECTOR_SIZE > UINT32_MAX) {
        set_err(errbuf, errlen, "MX4SIO ISO '%s' has an invalid size", path);
        goto close;
    }
    if (check_block_file_extent(fd, path, size / RETROPLORE_BDM_SECTOR_SIZE,
                                &settings->first_lba, errbuf, errlen) != 0)
        goto close;

    reader.fds[0] = fd;
    settings->disc_sectors = (uint32_t)(size / USB_SECTOR_SIZE);
    if (retroplore_probe_iso_meta(usb_read_sectors, &reader, settings->disc_sectors,
                                 opts->elf[0] ? NULL : probed_elf, sizeof(probed_elf),
                                 &probed_media, &probed_layer1, NULL) != 0) {
        set_err(errbuf, errlen, "failed to probe ISO9660/SYSTEM.CNF metadata from '%s'", path);
        goto close;
    }
    if (!opts->elf[0])
        memcpy(opts->elf, probed_elf, sizeof(opts->elf));
    if (opts->media == RETROPLORE_MEDIA_UNSET) {
        uint8_t path_media = infer_media_from_path(path);
        opts->media = path_media != RETROPLORE_MEDIA_UNSET ? path_media : probed_media;
    }
    if (opts->layer1 == 0)
        opts->layer1 = probed_layer1;

    settings->common.NumParts = 1;
    settings->common.media = opts->media;
    settings->common.flags = build_common_flags(opts);
    settings->common.layer1_start = opts->layer1;
    if (opts->has_discid)
        memcpy(settings->common.DiscID, opts->discid, sizeof(settings->common.DiscID));
    memcpy(settings->driver, RETROPLORE_MX4SIO_DRIVER, sizeof(RETROPLORE_MX4SIO_DRIVER));
    result = 0;

close:
    fileXioClose(fd);
    return result;
}
