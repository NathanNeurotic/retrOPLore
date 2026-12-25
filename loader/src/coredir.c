#define NEWLIB_PORT_AWARE

#include "coredir.h"

#include <delaythread.h>
#include <fileXio_rpc.h>
#include <hdd-ioctl.h>
#include <io_common.h>
#include <kernel.h>
#include <loadfile.h>
#include <netman.h>
#include <ps2ips.h>
#include <ps2smb.h>
#include <slib.h>
#include <smod.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned char usbd_irx[];
extern unsigned int size_usbd_irx;
extern unsigned char bdm_irx[];
extern unsigned int size_bdm_irx;
extern unsigned char usbmass_bd_irx[];
extern unsigned int size_usbmass_bd_irx;
extern unsigned char bdmfs_fatfs_irx[];
extern unsigned int size_bdmfs_fatfs_irx;

extern unsigned char ps2dev9_irx[];
extern unsigned int size_ps2dev9_irx;
extern unsigned char ps2atad_irx[];
extern unsigned int size_ps2atad_irx;
extern unsigned char ps2hdd_irx[];
extern unsigned int size_ps2hdd_irx;
extern unsigned char ps2fs_irx[];
extern unsigned int size_ps2fs_irx;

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

#define COREDIR_MAX_BLOB_BYTES (4u * 1024u * 1024u)
#define COREDIR_TAIL_PAD_BYTES 16u

typedef enum {
    COREDIR_DEV_NONE = 0,
    COREDIR_DEV_HOST,
    COREDIR_DEV_MASS,
    COREDIR_DEV_PFS,
    COREDIR_DEV_SMB,
    COREDIR_DEV_MC0,
    COREDIR_DEV_MC1
} coredir_dev_t;

static int g_pfs_mounted = 0;
static int g_smb_connected = 0;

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

    for (i = 0u; i < n; i++) {
        int ca = ascii_tolower((unsigned char)a[i]);
        int cb = ascii_tolower((unsigned char)b[i]);
        if (ca != cb || ca == '\0')
            return ca - cb;
    }
    return 0;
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

static int mass_slot(const char *path)
{
    if (ascii_strncasecmp(path, "mass:", 5) == 0)
        return 0;
    if (ascii_strncasecmp(path, "mass", 4) == 0 && path[4] >= '0' && path[4] <= '9' && path[5] == ':')
        return path[4] - '0';
    return -1;
}

static coredir_dev_t classify_coredir(const char *coredir)
{
    char part[64];
    char rel[256];

    if (!coredir || coredir[0] == '\0')
        return COREDIR_DEV_NONE;
    if (ascii_strncasecmp(coredir, "host:", 5) == 0)
        return COREDIR_DEV_HOST;
    if (mass_slot(coredir) >= 0)
        return COREDIR_DEV_MASS;
    if (retroplore_parse_pfs_path(coredir, part, sizeof(part), rel, sizeof(rel)) == 0)
        return COREDIR_DEV_PFS;
    if (ascii_strncasecmp(coredir, "smb:", 4) == 0)
        return COREDIR_DEV_SMB;
    if (ascii_strncasecmp(coredir, "mc0:", 4) == 0)
        return COREDIR_DEV_MC0;
    if (ascii_strncasecmp(coredir, "mc1:", 4) == 0)
        return COREDIR_DEV_MC1;

    return COREDIR_DEV_NONE;
}

static int iop_mod_loaded(const char *iop_name)
{
    smod_mod_info_t info;
    return smod_get_mod_by_name(iop_name, &info) != 0;
}

static int iop_exp_loaded(const char *lib_name)
{
    slib_exp_lib_t lib;
    return slib_get_exp_lib(lib_name, &lib) != 0;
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
        set_err(errbuf, errlen, "coredir: failed to load %s IRX (%d)", label, id);
        return -1;
    }

    if (out_loaded_now)
        *out_loaded_now = 1;
    return 0;
}

static int ensure_rom_mod(
    const char *path,
    const char *exp_name,
    char *errbuf,
    size_t errlen)
{
    int rc;

    if (exp_name && iop_exp_loaded(exp_name))
        return 0;

    rc = SifLoadModule(path, 0, NULL);
    if (rc < 0) {
        set_err(errbuf, errlen, "coredir: failed to load %s (%d)", path, rc);
        return -1;
    }
    return 0;
}

static int init_mass_for_binary_dir(const char *path, char *errbuf, size_t errlen)
{
    char mount[] = "mass0:/";
    int i;

    mount[4] += mass_slot(path);
    if (ensure_irx_buf("usbd", "USB_driver", usbd_irx, size_usbd_irx, NULL, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("bdm", "bdm", bdm_irx, size_bdm_irx, NULL, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("usbmass_bd", "usbmass_bd", usbmass_bd_irx, size_usbmass_bd_irx, NULL, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("bdmfs_fatfs", "bdmff", bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, NULL, errbuf, errlen) != 0)
        return -1;

    fileXioInit();

    for (i = 0; i < 30; i++) {
        int dfd = fileXioDopen(mount);
        if (dfd >= 0) {
            fileXioDclose(dfd);
            return 0;
        }
        DelayThread(100000);
    }

    set_err(errbuf, errlen, "timed out waiting for %s mount", mount);
    return -1;
}

static int init_pfs_for_coredir(const char *coredir, char *errbuf, size_t errlen)
{
    char part[64];
    char rel[256];
    char blockdev[80];
    int status;
    int rc;

    if (retroplore_parse_pfs_path(coredir, part, sizeof(part), rel, sizeof(rel)) != 0) {
        set_err(errbuf, errlen, "coredir: invalid PFS path '%s'", coredir);
        return -1;
    }

    if (ensure_irx_buf("ps2dev9", "dev9", ps2dev9_irx, size_ps2dev9_irx, NULL, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("ps2atad", "atad", ps2atad_irx, size_ps2atad_irx, NULL, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("ps2hdd", "hdd_driver", ps2hdd_irx, size_ps2hdd_irx, NULL, errbuf, errlen) != 0)
        return -1;
    if (ensure_irx_buf("ps2fs", "pfs_driver", ps2fs_irx, size_ps2fs_irx, NULL, errbuf, errlen) != 0)
        return -1;

    fileXioInit();

    status = fileXioDevctl("hdd0:", HDIOC_STATUS, NULL, 0, NULL, 0);
    if (status != 0) {
        set_err(errbuf, errlen, "coredir: HDD not ready or not APA-formatted (%d)", status);
        return -1;
    }

    snprintf(blockdev, sizeof(blockdev), "hdd0:%s", part);
    fileXioUmount("pfs0:");
    rc = fileXioMount("pfs0:", blockdev, FIO_MT_RDONLY);
    if (rc < 0) {
        set_err(errbuf, errlen, "coredir: failed to mount '%s' on pfs0: (%d)", blockdev, rc);
        return -1;
    }

    g_pfs_mounted = 1;
    return 0;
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

static int init_smb_for_coredir(const retroplore_opts_t *opts, char *errbuf, size_t errlen)
{
    int netman_loaded_now = 0;
    int smap_loaded_now = 0;
    int ps2ip_loaded_now = 0;
    int smbman_was_loaded = iop_mod_loaded("smbman");
    smbLogOn_in_t logon;
    smbOpenShare_in_t openshare;
    int rc;

    if (opts->smb_ip[0] == '\0' || opts->smb_share[0] == '\0') {
        set_err(errbuf, errlen, "coredir: smb: requires -smb-ip= and -smb-share=");
        return -1;
    }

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

    if (!smbman_was_loaded) {
        /* If resolve_smb did not run, bind EE ps2ips RPC client and configure IP if needed. */
        ps2ip_init();
    }

    if (ps2ip_loaded_now) {
        t_ip_info ip_info;
        u32 ip_addr = 0, nm_addr = 0, gw_addr = 0;
        int i;

        if (parse_ipv4_u32(opts->ps2_ip, &ip_addr) != 0 ||
            parse_ipv4_u32(opts->ps2_nm, &nm_addr) != 0 ||
            parse_ipv4_u32(opts->ps2_gw, &gw_addr) != 0) {
            set_err(errbuf, errlen, "coredir: smb: requires valid -ip=, -nm=, and -gw=");
            return -1;
        }

        if (ps2ip_getconfig("sm0", &ip_info) < 0) {
            memset(&ip_info, 0, sizeof(ip_info));
            memcpy(ip_info.netif_name, "sm0", 4);
        }
        ip_info.ipaddr.s_addr = ip_addr;
        ip_info.netmask.s_addr = nm_addr;
        ip_info.gw.s_addr = gw_addr;
        ip_info.dhcp_enabled = 0;

        if (ps2ip_setconfig(&ip_info) < 0) {
            set_err(errbuf, errlen, "coredir: ps2ip_setconfig failed for sm0");
            return -1;
        }

        for (i = 0; i < 50; i++) {
            if (NetManIoctl(NETMAN_NETIF_IOCTL_GET_LINK_STATUS, NULL, 0, NULL, 0) == NETMAN_NETIF_ETH_LINK_STATE_UP)
                break;
            DelayThread(100000);
        }
        if (i == 50) {
            set_err(errbuf, errlen, "coredir: Ethernet link did not come up");
            return -1;
        }
    }

    if (ensure_irx_buf("smbman", "smbman", smbman_irx, size_smbman_irx, NULL, errbuf, errlen) != 0)
        return -1;

    fileXioInit();

    memset(&logon, 0, sizeof(logon));
    memset(&openshare, 0, sizeof(openshare));

    if (copy_bounded(logon.serverIP, sizeof(logon.serverIP), opts->smb_ip) != 0 ||
        copy_bounded(logon.User, sizeof(logon.User), opts->smb_user) != 0 ||
        copy_bounded(openshare.ShareName, sizeof(openshare.ShareName), opts->smb_share) != 0) {
        set_err(errbuf, errlen, "coredir: SMB logon parameters exceed buffer");
        return -1;
    }
    logon.serverPort = (int)(opts->smb_port ? opts->smb_port : 445u);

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
        set_err(errbuf, errlen, "coredir: SMB logon to %s:%u failed (%d)", opts->smb_ip, (unsigned int)logon.serverPort, rc);
        return -1;
    }

    rc = fileXioDevctl("smb0:", SMB_DEVCTL_OPENSHARE, &openshare, sizeof(openshare), NULL, 0);
    if (rc < 0) {
        fileXioDevctl("smb0:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
        set_err(errbuf, errlen, "coredir: SMB open share '%s' failed (%d)", opts->smb_share, rc);
        return -1;
    }

    g_smb_connected = 1;
    return 0;
}

static int init_mc_for_coredir(char *errbuf, size_t errlen)
{
    SifLoadFileInit();
    if (ensure_rom_mod("rom0:SIO2MAN", "sio2man", errbuf, errlen) != 0)
        return -1;
    if (ensure_rom_mod("rom0:MCMAN", "mcman", errbuf, errlen) != 0)
        return -1;
    fileXioInit();
    return 0;
}

int retroplore_coredir_init(const retroplore_opts_t *opts, char *errbuf, size_t errlen)
{
    coredir_dev_t dev;

    if (!opts) {
        set_err(errbuf, errlen, "coredir: null options");
        return -1;
    }
    if (opts->coredir[0] == '\0')
        return 0;

    dev = classify_coredir(opts->coredir);
    switch (dev) {
    case COREDIR_DEV_HOST:
        return 0;
    case COREDIR_DEV_MASS:
        return init_mass_for_binary_dir(opts->coredir, errbuf, errlen);
    case COREDIR_DEV_PFS:
        return init_pfs_for_coredir(opts->coredir, errbuf, errlen);
    case COREDIR_DEV_SMB:
        return init_smb_for_coredir(opts, errbuf, errlen);
    case COREDIR_DEV_MC0:
    case COREDIR_DEV_MC1:
        return init_mc_for_coredir(errbuf, errlen);
    default:
        set_err(errbuf, errlen, "coredir: unsupported device path '%s'", opts->coredir);
        return -1;
    }
}

int retroplore_moddir_init(const char *path, char *errbuf, size_t errlen)
{
    switch (classify_coredir(path)) {
    case COREDIR_DEV_HOST:
        return 0;
    case COREDIR_DEV_MASS:
        return init_mass_for_binary_dir(path, errbuf, errlen);
    case COREDIR_DEV_MC0:
    case COREDIR_DEV_MC1:
        return init_mc_for_coredir(errbuf, errlen);
    default:
        set_err(errbuf, errlen, "-moddir= must use host:, mass: (or mass0: through mass9:), mc0:, or mc1:");
        return -1;
    }
}

void retroplore_coredir_shutdown(void)
{
    if (g_smb_connected) {
        fileXioDevctl("smb0:", SMB_DEVCTL_CLOSESHARE, NULL, 0, NULL, 0);
        fileXioDevctl("smb0:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
        g_smb_connected = 0;
    }
    if (g_pfs_mounted) {
        fileXioUmount("pfs0:");
        g_pfs_mounted = 0;
    }
}

static int format_coredir_file_path(
    const char *coredir,
    const char *filename,
    char *out,
    size_t cap)
{
    coredir_dev_t dev = classify_coredir(coredir);
    size_t i;

    if (!coredir || !filename || filename[0] == '\0' || !out || cap == 0u)
        return -1;

    if (dev == COREDIR_DEV_HOST) {
        size_t len = strlen(coredir);
        char last = len > 0u ? coredir[len - 1u] : '\0';
        int n;

        if (last == ':' || last == '/' || last == '\\')
            n = snprintf(out, cap, "%s%s", coredir, filename);
        else
            n = snprintf(out, cap, "%s/%s", coredir, filename);
        if (n < 0 || (size_t)n >= cap)
            return -1;
        for (i = 0u; out[i] != '\0'; i++) {
            if (out[i] == '\\')
                out[i] = '/';
        }
        return 0;
    }

    if (dev == COREDIR_DEV_MASS) {
        int slot = mass_slot(coredir);
        const char *p = strchr(coredir, ':') + 1;
        char rel[256];
        size_t rlen;
        int n;

        while (*p == '/' || *p == '\\')
            p++;
        if (copy_bounded(rel, sizeof(rel), p) != 0)
            return -1;
        for (i = 0u; rel[i] != '\0'; i++) {
            if (rel[i] == '\\')
                rel[i] = '/';
        }
        rlen = strlen(rel);
        while (rlen > 0u && rel[rlen - 1u] == '/')
            rel[--rlen] = '\0';

        if (rel[0] == '\0')
            n = snprintf(out, cap, "mass%d:/%s", slot, filename);
        else
            n = snprintf(out, cap, "mass%d:/%s/%s", slot, rel, filename);
        return (n < 0 || (size_t)n >= cap) ? -1 : 0;
    }

    if (dev == COREDIR_DEV_PFS) {
        char part[64];
        char rel[256];
        size_t rlen;
        int n;

        if (retroplore_parse_pfs_path(coredir, part, sizeof(part), rel, sizeof(rel)) != 0)
            return -1;
        for (i = 0u; rel[i] != '\0'; i++) {
            if (rel[i] == '\\')
                rel[i] = '/';
        }
        rlen = strlen(rel);
        while (rlen > 1u && rel[rlen - 1u] == '/')
            rel[--rlen] = '\0';

        if (strcmp(rel, "/") == 0)
            n = snprintf(out, cap, "pfs0:/%s", filename);
        else
            n = snprintf(out, cap, "pfs0:%s/%s", rel, filename);
        return (n < 0 || (size_t)n >= cap) ? -1 : 0;
    }

    if (dev == COREDIR_DEV_SMB) {
        const char *p = coredir + 4;
        char rel[256];
        size_t rlen;
        int n;

        while (*p == '/' || *p == '\\')
            p++;
        if (copy_bounded(rel, sizeof(rel), p) != 0)
            return -1;
        for (i = 0u; rel[i] != '\0'; i++) {
            if (rel[i] == '/')
                rel[i] = '\\';
        }
        rlen = strlen(rel);
        while (rlen > 0u && rel[rlen - 1u] == '\\')
            rel[--rlen] = '\0';

        if (rel[0] == '\0')
            n = snprintf(out, cap, "smb0:\\%s", filename);
        else
            n = snprintf(out, cap, "smb0:\\%s\\%s", rel, filename);
        return (n < 0 || (size_t)n >= cap) ? -1 : 0;
    }

    if (dev == COREDIR_DEV_MC0 || dev == COREDIR_DEV_MC1) {
        const char *unit = (dev == COREDIR_DEV_MC0) ? "mc0" : "mc1";
        const char *p = coredir + 4;
        char rel[256];
        size_t rlen;
        int n;

        while (*p == '/' || *p == '\\')
            p++;
        if (copy_bounded(rel, sizeof(rel), p) != 0)
            return -1;
        for (i = 0u; rel[i] != '\0'; i++) {
            if (rel[i] == '\\')
                rel[i] = '/';
        }
        rlen = strlen(rel);
        while (rlen > 0u && rel[rlen - 1u] == '/')
            rel[--rlen] = '\0';

        if (rel[0] == '\0')
            n = snprintf(out, cap, "%s:%s", unit, filename);
        else
            n = snprintf(out, cap, "%s:%s/%s", unit, rel, filename);
        return (n < 0 || (size_t)n >= cap) ? -1 : 0;
    }

    return -1;
}

int retroplore_coredir_resolve_blob(
    const char *coredir,
    const char *filename,
    const void *fallback_ptr,
    unsigned int fallback_size,
    void **out_ptr,
    unsigned int *out_size,
    int *out_owned)
{
    char full_path[320];
    int fd;
    s64 fsize;
    uint8_t *buf;
    size_t remaining;
    size_t offset = 0u;

    if (!out_ptr || !out_size || !out_owned)
        return -1;

    *out_ptr = (void *)fallback_ptr;
    *out_size = fallback_size;
    *out_owned = 0;

    if (!coredir || coredir[0] == '\0')
        return 0;

    if (format_coredir_file_path(coredir, filename, full_path, sizeof(full_path)) != 0)
        return -1;

    fd = fileXioOpen(full_path, FIO_O_RDONLY);
    if (fd < 0)
        return 0; /* Missing file falls back cleanly to embedded copy. */

    fsize = fileXioLseek64(fd, 0, FIO_SEEK_END);
    if (fsize <= 0 || (uint64_t)fsize > COREDIR_MAX_BLOB_BYTES ||
        fileXioLseek64(fd, 0, FIO_SEEK_SET) != 0) {
        fileXioClose(fd);
        return -1;
    }

    buf = (uint8_t *)malloc((size_t)fsize + COREDIR_TAIL_PAD_BYTES);
    if (!buf) {
        fileXioClose(fd);
        return -1;
    }
    memset(buf + (size_t)fsize, 0, COREDIR_TAIL_PAD_BYTES);

    remaining = (size_t)fsize;
    while (remaining > 0u) {
        int got = fileXioRead(fd, buf + offset, (int)remaining);
        if (got <= 0) {
            free(buf);
            fileXioClose(fd);
            return -1;
        }
        offset += (size_t)got;
        remaining -= (size_t)got;
    }

    fileXioClose(fd);

    printf("coredir: loaded override '%s' (%u bytes)\n", full_path, (unsigned int)fsize);
    *out_ptr = buf;
    *out_size = (unsigned int)fsize;
    *out_owned = 1;
    return 0;
}
