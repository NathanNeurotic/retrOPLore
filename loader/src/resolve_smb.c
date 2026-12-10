#define NEWLIB_PORT_AWARE

#include "resolvers.h"
#include "iso_meta.h"
#include "patch_settings.h"

#include <delaythread.h>
#include <fileXio_rpc.h>
#include <io_common.h>
#include <kernel.h>
#include <loadfile.h>
#include <netman.h>
#include <ps2ips.h>
#include <ps2smb.h>
#include <smod.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern unsigned char ps2dev9_irx[];
extern unsigned int size_ps2dev9_irx;
extern unsigned char netman_irx[];
extern unsigned int size_netman_irx;
extern unsigned char smap_irx[];
extern unsigned int size_smap_irx;
extern unsigned char ps2ip_irx[];
extern unsigned int size_ps2ip_irx;
extern unsigned char ps2ips_irx[];
extern unsigned int size_ps2ips_irx;
extern unsigned char smbman_irx[];
extern unsigned int size_smbman_irx;

#define SMB_UL_PART_SECTORS 0x80000u
#define SMB_SECTOR_SIZE     2048u

static void set_err(char *errbuf, size_t errlen, const char *fmt, ...)
{
    va_list ap;

    if (!errbuf || errlen == 0u)
        return;
    va_start(ap, fmt);
    vsnprintf(errbuf, errlen, fmt, ap);
    va_end(ap);
}

static int copy_bounded(char *dst, size_t cap, const char *src)
{
    size_t len;

    if (!dst || !src || cap == 0u)
        return -1;
    len = strlen(src);
    if (len >= cap)
        return -1;
    memcpy(dst, src, len + 1u);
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
    if (opts->is_ul)
        flags |= IOPCORE_SMB_FORMAT_USBLD;

    return flags;
}

static int parse_ipv4_u32(const char *s, u32 *out_addr)
{
    unsigned int a = 0, b = 0, c = 0, d = 0;

    if (!s || sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4)
        return -1;
    if (a > 255u || b > 255u || c > 255u || d > 255u)
        return -1;

    *out_addr = (u32)(a | (b << 8) | (c << 16) | (d << 24));
    return 0;
}

static int map_eth_link_mode(uint8_t eth_mode)
{
    switch (eth_mode) {
    case 1:
        return NETMAN_NETIF_ETH_LINK_MODE_10M_HDX;
    case 2:
        return NETMAN_NETIF_ETH_LINK_MODE_10M_FDX;
    case 3:
        return NETMAN_NETIF_ETH_LINK_MODE_100M_HDX;
    case 4:
        return NETMAN_NETIF_ETH_LINK_MODE_100M_FDX;
    default:
        return NETMAN_NETIF_ETH_LINK_MODE_AUTO;
    }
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
    int *out_loaded_now,
    char *errbuf,
    size_t errlen)
{
    int mod_res = 0;
    int id;

    if (out_loaded_now)
        *out_loaded_now = 0;

    if (iop_mod_name && iop_mod_loaded(iop_mod_name))
        return 0;

    id = SifExecModuleBuffer(buf, size, 0, NULL, &mod_res);
    if (id < 0) {
        set_err(errbuf, errlen, "failed to load %s IRX (%d)", label, id);
        return -1;
    }

    if (out_loaded_now)
        *out_loaded_now = 1;
    return 0;
}

static int load_smb_stack(const retroplore_opts_t *opts, char *errbuf, size_t errlen)
{
    int netman_loaded_now = 0;
    int smap_loaded_now = 0;
    int ps2ip_loaded_now = 0;

    if (ensure_irx_buf("ps2dev9", "dev9", ps2dev9_irx, size_ps2dev9_irx, NULL, errbuf, errlen) != 0)
        return -1;

    if (ensure_irx_buf("netman", "Network_Manager", netman_irx, size_netman_irx, &netman_loaded_now, errbuf, errlen) != 0)
        return -1;
    if (netman_loaded_now)
        NetManInit();

    if (ensure_irx_buf("smap", "SMAP_driver", smap_irx, size_smap_irx, &smap_loaded_now, errbuf, errlen) != 0)
        return -1;
    if (smap_loaded_now) {
        NetManSetMainIF("sm0");
        NetManSetLinkMode(map_eth_link_mode(opts->eth_mode));
    }

    if (ensure_irx_buf("ps2ip", "TCP/IP Stack", ps2ip_irx, size_ps2ip_irx, &ps2ip_loaded_now, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("ps2ips", "TCP/IP_Stack_RPC", ps2ips_irx, size_ps2ips_irx, NULL, errbuf, errlen) != 0)
        return -1;

    if (ps2ip_loaded_now) {
        t_ip_info ip_info;
        u32 ip_addr = 0, nm_addr = 0, gw_addr = 0;
        int i;

        if (parse_ipv4_u32(opts->ps2_ip, &ip_addr) != 0 ||
            parse_ipv4_u32(opts->ps2_nm, &nm_addr) != 0 ||
            parse_ipv4_u32(opts->ps2_gw, &gw_addr) != 0) {
            set_err(errbuf, errlen, "invalid PS2 IP/netmask/gateway configuration");
            return -1;
        }

        ps2ip_init();

        if (ps2ip_getconfig("sm0", &ip_info) < 0) {
            memset(&ip_info, 0, sizeof(ip_info));
            memcpy(ip_info.netif_name, "sm0", 4);
        }
        ip_info.ipaddr.s_addr = ip_addr;
        ip_info.netmask.s_addr = nm_addr;
        ip_info.gw.s_addr = gw_addr;
        ip_info.dhcp_enabled = 0;

        if (ps2ip_setconfig(&ip_info) < 0) {
            set_err(errbuf, errlen, "ps2ip_setconfig failed for sm0");
            return -1;
        }

        for (i = 0; i < 50; i++) {
            if (NetManIoctl(NETMAN_NETIF_IOCTL_GET_LINK_STATUS, NULL, 0, NULL, 0) == NETMAN_NETIF_ETH_LINK_STATE_UP)
                break;
            DelayThread(100000);
        }
        if (i == 50) {
            set_err(errbuf, errlen, "Ethernet link did not come up");
            return -1;
        }
    }

    if (ensure_irx_buf("smbman", "smbman", smbman_irx, size_smbman_irx, NULL, errbuf, errlen) != 0)
        return -1;

    fileXioInit();
    return 0;
}

static int smb_connect_share(const retroplore_opts_t *opts, char *errbuf, size_t errlen)
{
    smbLogOn_in_t logon;
    smbOpenShare_in_t openshare;
    int rc;

    memset(&logon, 0, sizeof(logon));
    memset(&openshare, 0, sizeof(openshare));

    if (copy_bounded(logon.serverIP, sizeof(logon.serverIP), opts->smb_ip) != 0 ||
        copy_bounded(logon.User, sizeof(logon.User), opts->smb_user) != 0 ||
        copy_bounded(openshare.ShareName, sizeof(openshare.ShareName), opts->smb_share) != 0) {
        set_err(errbuf, errlen, "SMB logon parameters exceed buffer");
        return -1;
    }
    logon.serverPort = (int)opts->smb_port;

    if (opts->smb_pass[0] != '\0') {
        smbGetPasswordHashes_in_t pw_in;
        smbGetPasswordHashes_out_t pw_out;

        memset(&pw_in, 0, sizeof(pw_in));
        memset(&pw_out, 0, sizeof(pw_out));
        copy_bounded(pw_in.password, sizeof(pw_in.password), opts->smb_pass);

        if (fileXioDevctl("smb0:", SMB_DEVCTL_GETPASSWORDHASHES, &pw_in, sizeof(pw_in), &pw_out, sizeof(pw_out)) == 0) {
            memcpy(logon.Password, &pw_out, sizeof(pw_out));
            logon.PasswordType = HASHED_PASSWORD;
            memcpy(openshare.Password, &pw_out, sizeof(pw_out));
            openshare.PasswordType = HASHED_PASSWORD;
        } else {
            copy_bounded(logon.Password, sizeof(logon.Password), opts->smb_pass);
            logon.PasswordType = PLAINTEXT_PASSWORD;
            copy_bounded(openshare.Password, sizeof(openshare.Password), opts->smb_pass);
            openshare.PasswordType = PLAINTEXT_PASSWORD;
        }
    } else {
        logon.PasswordType = NO_PASSWORD;
        openshare.PasswordType = NO_PASSWORD;
    }

    rc = fileXioDevctl("smb0:", SMB_DEVCTL_LOGON, &logon, sizeof(logon), NULL, 0);
    if (rc < 0) {
        set_err(errbuf, errlen, "SMB logon to %s:%u failed (%d)", opts->smb_ip, (unsigned int)opts->smb_port, rc);
        return -1;
    }

    rc = fileXioDevctl("smb0:", SMB_DEVCTL_OPENSHARE, &openshare, sizeof(openshare), NULL, 0);
    if (rc < 0) {
        fileXioDevctl("smb0:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
        set_err(errbuf, errlen, "SMB open share '%s' failed (%d)", opts->smb_share, rc);
        return -1;
    }

    return 0;
}

static void smb_disconnect_share(void)
{
    fileXioDevctl("smb0:", SMB_DEVCTL_CLOSESHARE, NULL, 0, NULL, 0);
    fileXioDevctl("smb0:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
}

typedef struct {
    int fds[RETROPLORE_ISO_MAX_PARTS];
    int num_parts;
    int is_ul;
} smb_reader_ctx_t;

static int smb_read_sectors(void *ctx_ptr, uint32_t lsn, uint32_t count, void *buf)
{
    smb_reader_ctx_t *ctx = (smb_reader_ctx_t *)ctx_ptr;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t i;

    for (i = 0; i < count; i++) {
        uint32_t cur = lsn + i;
        int part = ctx->is_ul ? (int)(cur / SMB_UL_PART_SECTORS) : 0;
        uint32_t part_lsn = ctx->is_ul ? (cur % SMB_UL_PART_SECTORS) : cur;
        s64 byte_off = (s64)part_lsn * (s64)SMB_SECTOR_SIZE;

        if (part < 0 || part >= ctx->num_parts || ctx->fds[part] < 0)
            return -1;
        if (fileXioLseek64(ctx->fds[part], byte_off, FIO_SEEK_SET) != byte_off)
            return -1;
        if (fileXioRead(ctx->fds[part], dst + (size_t)i * SMB_SECTOR_SIZE, SMB_SECTOR_SIZE) != (int)SMB_SECTOR_SIZE)
            return -1;
    }
    return 0;
}

static void close_smb_fds(smb_reader_ctx_t *ctx)
{
    int i;

    for (i = 0; i < RETROPLORE_ISO_MAX_PARTS; i++) {
        if (ctx->fds[i] >= 0) {
            fileXioClose(ctx->fds[i]);
            ctx->fds[i] = -1;
        }
    }
}

int retroplore_resolve_smb(
    retroplore_opts_t *opts,
    void *settings_out,
    size_t settings_cap,
    char *errbuf,
    size_t errlen)
{
    struct cdvdman_settings_smb *smb;
    uint8_t parsed_media;
    smb_reader_ctx_t rctx;
    uint64_t total_bytes = 0;
    int num_parts = 0;
    int i;

    if (!opts || !settings_out || settings_cap < sizeof(*smb)) {
        set_err(errbuf, errlen, "invalid SMB resolver arguments");
        return -1;
    }
    if (opts->bsd != BSD_SMB) {
        set_err(errbuf, errlen, "retroplore_resolve_smb called with non-SMB backend");
        return -1;
    }

    smb = (struct cdvdman_settings_smb *)settings_out;
    memset(smb, 0, sizeof(*smb));

    parsed_media = opts->media;
    if (retroplore_parse_smb_dvd_path(
            opts->dvd,
            opts->is_ul,
            opts->smb_prefix,
            smb->u.smb.smb_prefix,
            sizeof(smb->u.smb.smb_prefix),
            &parsed_media,
            smb->filename,
            sizeof(smb->filename),
            errbuf,
            errlen) != 0) {
        return -1;
    }

    if (opts->media == RETROPLORE_MEDIA_UNSET)
        opts->media = parsed_media;

    if (copy_bounded(smb->u.smb.smb_ip, sizeof(smb->u.smb.smb_ip), opts->smb_ip) != 0 ||
        copy_bounded(smb->u.smb.smb_share, sizeof(smb->u.smb.smb_share), opts->smb_share) != 0 ||
        copy_bounded(smb->u.smb.smb_user, sizeof(smb->u.smb.smb_user), opts->smb_user) != 0 ||
        copy_bounded(smb->u.smb.smb_password, sizeof(smb->u.smb.smb_password), opts->smb_pass) != 0) {
        set_err(errbuf, errlen, "SMB settings string exceeds cdvdman_settings_smb field limit");
        return -1;
    }
    smb->u.smb.smb_port = opts->smb_port;
    smb->common.media = opts->media;
    smb->common.flags = build_common_flags(opts);
    smb->common.layer1_start = opts->layer1;
    if (opts->has_discid)
        memcpy(smb->common.DiscID, opts->discid, 5);

    /* Fast-path bypass only when ELF, explicit -media=, (-ul) parts, and (CD or -layer1=) are known. */
    if (opts->elf[0] != '\0' && (!opts->is_ul || opts->ul_parts > 0) &&
        opts->media_explicit &&
        (smb->common.media == RETROPLORE_MEDIA_CD || opts->layer1 != 0u)) {
        smb->common.NumParts = opts->is_ul ? (uint8_t)opts->ul_parts : 1u;
        return 0;
    }

    if (load_smb_stack(opts, errbuf, errlen) != 0)
        return -1;
    if (smb_connect_share(opts, errbuf, errlen) != 0)
        return -1;

    for (i = 0; i < RETROPLORE_ISO_MAX_PARTS; i++)
        rctx.fds[i] = -1;
    rctx.num_parts = 0;
    rctx.is_ul = opts->is_ul;

    if (!opts->is_ul) {
        char path[256];
        const char *dir = (smb->common.media == RETROPLORE_MEDIA_CD) ? "CD" : "DVD";
        s64 fsize;
        int fd;

        if (smb->u.smb.smb_prefix[0] != '\0')
            snprintf(path, sizeof(path), "smb0:\\%s\\%s\\%s", smb->u.smb.smb_prefix, dir, smb->filename);
        else
            snprintf(path, sizeof(path), "smb0:\\%s\\%s", dir, smb->filename);

        fd = fileXioOpen(path, FIO_O_RDONLY);
        if (fd < 0) {
            smb_disconnect_share();
            set_err(errbuf, errlen, "failed to open SMB ISO '%s' (%d)", path, fd);
            return -1;
        }
        rctx.fds[0] = fd;
        rctx.num_parts = 1;
        num_parts = 1;
        fsize = fileXioLseek64(fd, 0, FIO_SEEK_END);
        if (fsize > 0)
            total_bytes = (uint64_t)fsize;
    } else {
        char path[256];
        int max_parts = (opts->ul_parts > 0) ? opts->ul_parts : RETROPLORE_ISO_MAX_PARTS;

        for (i = 0; i < max_parts; i++) {
            int fd;
            s64 fsize;

            if (smb->u.smb.smb_prefix[0] != '\0')
                snprintf(path, sizeof(path), "smb0:\\%s\\%s.%02x", smb->u.smb.smb_prefix, smb->filename, (unsigned int)i);
            else
                snprintf(path, sizeof(path), "smb0:\\%s.%02x", smb->filename, (unsigned int)i);

            fd = fileXioOpen(path, FIO_O_RDONLY);
            if (fd < 0) {
                if (i == 0 || opts->ul_parts > 0) {
                    close_smb_fds(&rctx);
                    smb_disconnect_share();
                    set_err(errbuf, errlen, "failed to open SMB -ul part '%s' (%d)", path, fd);
                    return -1;
                }
                break;
            }
            rctx.fds[i] = fd;
            num_parts++;
            rctx.num_parts = num_parts;
            fsize = fileXioLseek64(fd, 0, FIO_SEEK_END);
            if (fsize > 0)
                total_bytes += (uint64_t)fsize;
        }

        if (opts->ul_parts == 0 && num_parts == RETROPLORE_ISO_MAX_PARTS) {
            if (smb->u.smb.smb_prefix[0] != '\0')
                snprintf(path, sizeof(path), "smb0:\\%s\\%s.%02x", smb->u.smb.smb_prefix, smb->filename, (unsigned int)RETROPLORE_ISO_MAX_PARTS);
            else
                snprintf(path, sizeof(path), "smb0:\\%s.%02x", smb->filename, (unsigned int)RETROPLORE_ISO_MAX_PARTS);

            int extra_fd = fileXioOpen(path, FIO_O_RDONLY);
            if (extra_fd >= 0) {
                fileXioClose(extra_fd);
                close_smb_fds(&rctx);
                smb_disconnect_share();
                set_err(errbuf, errlen, "SMB -ul image exceeds maximum %d parts", RETROPLORE_ISO_MAX_PARTS);
                return -1;
            }
        }
        opts->ul_parts = num_parts;
    }

    if (opts->elf[0] == '\0' || opts->media == RETROPLORE_MEDIA_UNSET ||
        (opts->media == RETROPLORE_MEDIA_DVD && opts->layer1 == 0u)) {
        char probed_elf[64];
        uint8_t probed_media = RETROPLORE_MEDIA_UNSET;
        uint32_t probed_layer1 = 0;
        uint8_t probed_discid[5];
        uint32_t total_sectors = (uint32_t)(total_bytes / SMB_SECTOR_SIZE);
        int need_meta = (opts->elf[0] == '\0' || opts->media == RETROPLORE_MEDIA_UNSET);
        int rc;

        probed_elf[0] = '\0';
        rc = retroplore_probe_iso_meta(
            smb_read_sectors,
            &rctx,
            total_sectors,
            opts->elf[0] == '\0' ? probed_elf : NULL,
            sizeof(probed_elf),
            &probed_media,
            &probed_layer1,
            probed_discid);
        if (rc != 0) {
            if (need_meta) {
                close_smb_fds(&rctx);
                smb_disconnect_share();
                set_err(errbuf, errlen, "failed to probe ISO9660/SYSTEM.CNF metadata from SMB image");
                return -1;
            }
        } else {
            if (opts->elf[0] == '\0')
                memcpy(opts->elf, probed_elf, sizeof(opts->elf));
            if (opts->media == RETROPLORE_MEDIA_UNSET)
                opts->media = probed_media;
            if (opts->layer1 == 0u)
                opts->layer1 = probed_layer1;
        }
    }

    close_smb_fds(&rctx);
    smb_disconnect_share();

    smb->common.NumParts = (uint8_t)num_parts;
    smb->common.media = opts->media;
    smb->common.layer1_start = opts->layer1;

    return 0;
}
