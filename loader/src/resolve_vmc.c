#define NEWLIB_PORT_AWARE

#include "resolve_vmc.h"

#include <delaythread.h>
#include <fileXio_rpc.h>
#include <hdd-ioctl.h>
#include <io_common.h>
#include <kernel.h>
#include <loadfile.h>
#include <netman.h>
#include <ps2ips.h>
#include <ps2smb.h>
#include <smod.h>
#include <usbhdfsd-common.h>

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

#define VMC_APA_MAGIC          0x00415041u
#define VMC_PFS_SEGD_MAGIC     0x53454744u
#define VMC_PFS_INODE_BLOCKS   114

typedef struct {
    u8 unused;
    u8 sec;
    u8 min;
    u8 hour;
    u8 day;
    u8 month;
    u16 year;
} vmc_ps2time_t;

typedef struct {
    u32 start;
    u32 length;
} vmc_apa_sub_t;

typedef struct {
    u32 checksum;
    u32 magic;
    u32 next;
    u32 prev;
    char id[APA_IDMAX];
    char rpwd[APA_PASSMAX];
    char fpwd[APA_PASSMAX];
    u32 start;
    u32 length;
    u16 type;
    u16 flags;
    u32 nsub;
    vmc_ps2time_t created;
    u32 main;
    u32 number;
    u32 modver;
    u32 pading1[7];
    char pading2[128];
    struct {
        char magic[32];
        u32 version;
        u32 nsector;
        vmc_ps2time_t created;
        u32 osdStart;
        u32 osdSize;
        char pading3[200];
    } mbr;
    vmc_apa_sub_t subs[APA_MAXSUB];
} vmc_apa_header_t;

typedef struct {
    u32 number;
    u16 subpart;
    u16 count;
} vmc_pfs_blockinfo_t;

typedef struct {
    u32 checksum;
    u32 magic;
    vmc_pfs_blockinfo_t inode_block;
    vmc_pfs_blockinfo_t next_segment;
    vmc_pfs_blockinfo_t last_segment;
    vmc_pfs_blockinfo_t unused;
    vmc_pfs_blockinfo_t data[VMC_PFS_INODE_BLOCKS];
    u16 mode;
    u16 attr;
    u16 uid;
    u16 gid;
    vmc_ps2time_t atime;
    vmc_ps2time_t ctime;
    vmc_ps2time_t mtime;
    u64 size;
    u32 number_blocks;
    u32 number_data;
    u32 number_segdesg;
    u32 subpart;
    u32 reserved[4];
} vmc_pfs_inode_t;

typedef char check_vmc_apa_hdr_sz[(sizeof(vmc_apa_header_t) == 1024) ? 1 : -1];
typedef char check_vmc_pfs_inode_sz[(sizeof(vmc_pfs_inode_t) == 1024) ? 1 : -1];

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
    int *out_loaded_now)
{
    int mod_res = 0;
    int id;

    if (out_loaded_now)
        *out_loaded_now = 0;

    if (iop_mod_name && iop_mod_loaded(iop_mod_name))
        return 0;

    id = SifExecModuleBuffer(buf, size, 0, NULL, &mod_res);
    if (id < 0) {
        printf("warning: VMC failed to load %s IRX (%d)\n", label, id);
        return -1;
    }

    if (out_loaded_now)
        *out_loaded_now = 1;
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

static u32 sum_u32_words_skip0(const void *buf, size_t bytes)
{
    const u32 *words = (const u32 *)buf;
    size_t count = bytes / sizeof(u32);
    u32 sum = 0u;
    size_t i;

    for (i = 1u; i < count; i++)
        sum += words[i];
    return sum;
}

static int read_file_superblock(
    const char *open_path,
    int slot,
    const char *display_path,
    int32_t *out_flags,
    retroplore_vmc_spec_t *out_specs)
{
    uint8_t sb_buf[sizeof(retroplore_vmc_superblock_t)];
    int fd;
    s64 fsize;
    int rlen;

    fd = fileXioOpen(open_path, FIO_O_RDONLY);
    if (fd < 0) {
        printf("warning: VMC slot %d '%s' not found (%d); skipping\n", slot, display_path, fd);
        return -1;
    }

    fsize = fileXioLseek64(fd, 0, FIO_SEEK_END);
    if (fsize <= 0 || fileXioLseek64(fd, 0, FIO_SEEK_SET) != 0) {
        fileXioClose(fd);
        printf("warning: VMC slot %d '%s' has invalid size; skipping\n", slot, display_path);
        return -1;
    }

    rlen = fileXioRead(fd, sb_buf, (int)sizeof(sb_buf));
    fileXioClose(fd);

    if (rlen != (int)sizeof(sb_buf)) {
        printf("warning: VMC slot %d '%s' superblock read failed (%d); skipping\n", slot, display_path, rlen);
        return -1;
    }

    if (retroplore_vmc_validate_superblock(sb_buf, sizeof(sb_buf), (uint64_t)fsize, out_flags, out_specs) != 0) {
        printf("warning: VMC slot %d '%s' has invalid superblock/size; skipping\n", slot, display_path);
        return -1;
    }

    return 0;
}

/* ---------- USB VMC ---------- */

static int ensure_usb_stack(void)
{
    int i;

    if (ensure_irx_buf("usbd", "USB_driver", usbd_irx, size_usbd_irx, NULL) != 0 ||
        ensure_irx_buf("bdm", "bdm", bdm_irx, size_bdm_irx, NULL) != 0 ||
        ensure_irx_buf("usbmass_bd", "usbmass_bd", usbmass_bd_irx, size_usbmass_bd_irx, NULL) != 0 ||
        ensure_irx_buf("bdmfs_fatfs", "bdmff", bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, NULL) != 0) {
        return -1;
    }

    fileXioInit();

    for (i = 0; i < 30; i++) {
        int dfd = fileXioDopen("mass0:/");
        if (dfd >= 0) {
            fileXioDclose(dfd);
            return 0;
        }
        DelayThread(100000);
    }

    printf("warning: VMC timed out waiting for mass0: mount; skipping USB VMC\n");
    return -1;
}

static int resolve_usb_slot(const char *raw_path, int slot, retroplore_usb_vmc_infos_t *out)
{
    char norm_path[280];
    int fd;
    u64 start_lba = (u64)-1;
    bd_fragment_t extents[2];
    int frags;

    memset(out, 0, sizeof(*out));
    if (retroplore_vmc_format_usb_path(raw_path, norm_path, sizeof(norm_path)) != 0) {
        printf("warning: VMC slot %d invalid USB path '%s'; skipping\n", slot, raw_path);
        return -1;
    }

    if (read_file_superblock(norm_path, slot, raw_path, &out->flags, &out->specs) != 0)
        return -1;

    fd = fileXioOpen(norm_path, FIO_O_RDONLY);
    if (fd < 0) {
        printf("warning: VMC slot %d failed to reopen '%s' (%d); skipping\n", slot, norm_path, fd);
        return -1;
    }

    if (fileXioIoctl2(fd, USBMASS_IOCTL_GET_LBA, NULL, 0, &start_lba, sizeof(start_lba)) < 0 ||
        start_lba == (u64)-1) {
        fileXioClose(fd);
        printf("warning: VMC slot %d failed to query USB LBA for '%s'; skipping\n", slot, raw_path);
        return -1;
    }

    memset(extents, 0xFF, sizeof(extents));
    frags = fileXioIoctl2(fd, USBMASS_IOCTL_GET_FRAGLIST, NULL, 0, extents, sizeof(extents));
    fileXioClose(fd);

    if (frags != 1 || extents[0].sector != start_lba || extents[0].count == 0u) {
        printf("warning: VMC slot %d '%s' is fragmented (extents=%d); skipping\n", slot, raw_path, frags);
        return -1;
    }

    if (start_lba > 0xFFFFFFFFULL ||
        (start_lba + (u64)extents[0].count - 1ULL) > 0xFFFFFFFFULL) {
        printf("warning: VMC slot %d '%s' exceeds 32-bit USB LBA limit; skipping\n", slot, raw_path);
        return -1;
    }

    out->start_sector = (uint32_t)start_lba;
    out->active = 1;
    return 0;
}

/* ---------- HDD VMC ---------- */

static int ensure_hdd_pfs_stack(void)
{
    int status;

    if (ensure_irx_buf("ps2dev9", "dev9", ps2dev9_irx, size_ps2dev9_irx, NULL) != 0 ||
        ensure_irx_buf("ps2atad", "atad", ps2atad_irx, size_ps2atad_irx, NULL) != 0 ||
        ensure_irx_buf("ps2hdd", "hdd_driver", ps2hdd_irx, size_ps2hdd_irx, NULL) != 0 ||
        ensure_irx_buf("ps2fs", "pfs_driver", ps2fs_irx, size_ps2fs_irx, NULL) != 0) {
        return -1;
    }

    fileXioInit();

    status = fileXioDevctl("hdd0:", HDIOC_STATUS, NULL, 0, NULL, 0);
    if (status != 0) {
        printf("warning: VMC HDD not ready or not APA-formatted (status=%d); skipping HDD VMC\n", status);
        return -1;
    }

    return 0;
}

static int resolve_hdd_slot(const char *raw_path, int slot, retroplore_hdd_vmc_infos_t *out)
{
    char part[64];
    char rel[256];
    char hdd_part[80];
    char pfs_path[280];
    iox_stat_t pstat;
    iox_stat_t fstat;
    u8 sector_buf[1024] __attribute__((aligned(64)));
    hddAtaTransfer_t xfer;
    const vmc_apa_header_t *hdr;
    const vmc_pfs_inode_t *inode;
    u32 nsub;
    u32 inode_lba;
    u32 i;
    int rc;

    memset(out, 0, sizeof(*out));
    if (retroplore_parse_pfs_path(raw_path, part, sizeof(part), rel, sizeof(rel)) != 0) {
        printf("warning: VMC slot %d invalid PFS path '%s'; skipping\n", slot, raw_path);
        return -1;
    }
    for (i = 0u; rel[i] != '\0'; i++) {
        if (rel[i] == '\\')
            rel[i] = '/';
    }
    while (rel[0] == '/' && rel[1] == '/')
        memmove(rel, rel + 1, strlen(rel));

    snprintf(hdd_part, sizeof(hdd_part), "hdd0:%s", part);
    if (fileXioGetStat(hdd_part, &pstat) < 0) {
        printf("warning: VMC slot %d partition '%s' not found; skipping\n", slot, part);
        return -1;
    }

    xfer.lba = pstat.private_5;
    xfer.size = 2u;
    rc = fileXioDevctl("hdd0:", HDIOC_READSECTOR, &xfer, sizeof(xfer), sector_buf, sizeof(sector_buf));
    if (rc != 0) {
        printf("warning: VMC slot %d failed to read APA header for '%s' (%d); skipping\n", slot, part, rc);
        return -1;
    }

    hdr = (const vmc_apa_header_t *)sector_buf;
    if (hdr->magic != VMC_APA_MAGIC || hdr->checksum != sum_u32_words_skip0(hdr, sizeof(*hdr))) {
        printf("warning: VMC slot %d invalid APA header on '%s'; skipping\n", slot, part);
        return -1;
    }
    if (hdr->nsub >= RETROPLORE_VMC_MAX_HDD_PARTS) {
        printf("warning: VMC slot %d partition '%s' has %lu subpartitions (max 4); skipping\n",
               slot, part, (unsigned long)hdr->nsub);
        return -1;
    }

    nsub = hdr->nsub;
    out->parts[0].start = hdr->start;
    out->parts[0].length = hdr->length;
    for (i = 0u; i < nsub; i++) {
        out->parts[1u + i].start = hdr->subs[i].start;
        out->parts[1u + i].length = hdr->subs[i].length;
    }

    fileXioUmount("pfs0:");
    rc = fileXioMount("pfs0:", hdd_part, FIO_MT_RDONLY);
    if (rc < 0) {
        printf("warning: VMC slot %d failed to mount '%s' (%d); skipping\n", slot, hdd_part, rc);
        memset(out, 0, sizeof(*out));
        return -1;
    }

    if (snprintf(pfs_path, sizeof(pfs_path), "pfs0:%s", rel) >= (int)sizeof(pfs_path)) {
        fileXioUmount("pfs0:");
        printf("warning: VMC slot %d path '%s' too long; skipping\n", slot, raw_path);
        memset(out, 0, sizeof(*out));
        return -1;
    }

    if (read_file_superblock(pfs_path, slot, raw_path, &out->flags, &out->specs) != 0) {
        fileXioUmount("pfs0:");
        memset(out, 0, sizeof(*out));
        return -1;
    }

    rc = fileXioGetStat(pfs_path, &fstat);
    fileXioUmount("pfs0:");

    if (rc < 0) {
        printf("warning: VMC slot %d stat failed for '%s' (%d); skipping\n", slot, raw_path, rc);
        memset(out, 0, sizeof(*out));
        return -1;
    }
    if ((u32)fstat.private_4 > nsub) {
        printf("warning: VMC slot %d '%s' inode subpart %d out of range; skipping\n",
               slot, raw_path, fstat.private_4);
        memset(out, 0, sizeof(*out));
        return -1;
    }

    inode_lba = out->parts[fstat.private_4].start + (u32)fstat.private_5;
    xfer.lba = inode_lba;
    xfer.size = 2u;
    rc = fileXioDevctl("hdd0:", HDIOC_READSECTOR, &xfer, sizeof(xfer), sector_buf, sizeof(sector_buf));
    if (rc != 0) {
        printf("warning: VMC slot %d failed to read PFS inode at LBA %lu (%d); skipping\n",
               slot, (unsigned long)inode_lba, rc);
        memset(out, 0, sizeof(*out));
        return -1;
    }

    inode = (const vmc_pfs_inode_t *)sector_buf;
    if (inode->magic != VMC_PFS_SEGD_MAGIC ||
        inode->checksum != sum_u32_words_skip0(inode, sizeof(*inode))) {
        printf("warning: VMC slot %d '%s' corrupt PFS inode; skipping\n", slot, raw_path);
        memset(out, 0, sizeof(*out));
        return -1;
    }
    if (inode->number_segdesg != 1u || inode->number_data < 2u || inode->number_data > 11u) {
        printf("warning: VMC slot %d '%s' is too fragmented (seg=%lu, data=%lu); skipping\n",
               slot, raw_path, (unsigned long)inode->number_segdesg, (unsigned long)inode->number_data);
        memset(out, 0, sizeof(*out));
        return -1;
    }

    for (i = 0u; i < inode->number_data - 1u; i++) {
        out->blocks[i].number = inode->data[1u + i].number;
        out->blocks[i].subpart = inode->data[1u + i].subpart;
        out->blocks[i].count = inode->data[1u + i].count;
    }
    if (retroplore_vmc_validate_hdd_extents(
            out->blocks, inode->number_data - 1u, nsub, out->specs.card_size) != 0) {
        printf("warning: VMC slot %d '%s' has invalid or truncated PFS extents; skipping\n",
               slot, raw_path);
        memset(out, 0, sizeof(*out));
        return -1;
    }

    out->active = 1;
    return 0;
}

/* ---------- SMB VMC ---------- */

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

static int ensure_smb_connected(const retroplore_opts_t *opts)
{
    int netman_loaded_now = 0;
    int smap_loaded_now = 0;
    int ps2ip_loaded_now = 0;
    int smbman_was_loaded = iop_mod_loaded("smbman");
    smbLogOn_in_t logon;
    smbOpenShare_in_t openshare;
    int rc;

    if (opts->smb_ip[0] == '\0' || opts->smb_share[0] == '\0') {
        printf("warning: VMC SMB requires -smb-ip= and -smb-share=; skipping\n");
        return -1;
    }

    if (ensure_irx_buf("ps2dev9", "dev9", ps2dev9_irx, size_ps2dev9_irx, NULL) != 0)
        return -1;

    if (ensure_irx_buf("netman", "Network_Manager", netman_irx, size_netman_irx, &netman_loaded_now) != 0)
        return -1;
    if (netman_loaded_now)
        NetManInit();

    if (ensure_irx_buf("smap", "SMAP_driver", smap_irx, size_smap_irx, &smap_loaded_now) != 0)
        return -1;
    if (smap_loaded_now) {
        NetManSetMainIF("sm0");
        NetManSetLinkMode(map_eth_link_mode(opts->eth_mode));
    }

    if (ensure_irx_buf("ps2ip", "TCP/IP Stack", ps2ip_irx, size_ps2ip_irx, &ps2ip_loaded_now) != 0 ||
        ensure_irx_buf("ps2ips", "TCP/IP_Stack_RPC", ps2ips_irx, size_ps2ips_irx, NULL) != 0) {
        return -1;
    }

    if (!smbman_was_loaded)
        ps2ip_init();

    if (ps2ip_loaded_now) {
        t_ip_info ip_info;
        u32 ip_addr = 0, nm_addr = 0, gw_addr = 0;
        int i;

        if (parse_ipv4_u32(opts->ps2_ip, &ip_addr) != 0 ||
            parse_ipv4_u32(opts->ps2_nm, &nm_addr) != 0 ||
            parse_ipv4_u32(opts->ps2_gw, &gw_addr) != 0) {
            printf("warning: VMC SMB invalid PS2 IP/netmask/gateway; skipping\n");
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
            printf("warning: VMC ps2ip_setconfig failed; skipping SMB VMC\n");
            return -1;
        }

        for (i = 0; i < 50; i++) {
            if (NetManIoctl(NETMAN_NETIF_IOCTL_GET_LINK_STATUS, NULL, 0, NULL, 0) == NETMAN_NETIF_ETH_LINK_STATE_UP)
                break;
            DelayThread(100000);
        }
        if (i == 50) {
            printf("warning: VMC Ethernet link did not come up; skipping SMB VMC\n");
            return -1;
        }
    }

    if (ensure_irx_buf("smbman", "smbman", smbman_irx, size_smbman_irx, NULL) != 0)
        return -1;

    fileXioInit();

    memset(&logon, 0, sizeof(logon));
    memset(&openshare, 0, sizeof(openshare));

    if (copy_bounded(logon.serverIP, sizeof(logon.serverIP), opts->smb_ip) != 0 ||
        copy_bounded(logon.User, sizeof(logon.User), opts->smb_user) != 0 ||
        copy_bounded(openshare.ShareName, sizeof(openshare.ShareName), opts->smb_share) != 0) {
        printf("warning: VMC SMB logon parameters exceed buffer; skipping\n");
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
        printf("warning: VMC SMB logon failed (%d); skipping\n", rc);
        return -1;
    }

    rc = fileXioDevctl("smb0:", SMB_DEVCTL_OPENSHARE, &openshare, sizeof(openshare), NULL, 0);
    if (rc < 0) {
        fileXioDevctl("smb0:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
        printf("warning: VMC SMB open share '%s' failed (%d); skipping\n", opts->smb_share, rc);
        return -1;
    }

    return 0;
}

static void disconnect_smb_share(void)
{
    fileXioDevctl("smb0:", SMB_DEVCTL_CLOSESHARE, NULL, 0, NULL, 0);
    fileXioDevctl("smb0:", SMB_DEVCTL_LOGOFF, NULL, 0, NULL, 0);
}

static int resolve_smb_slot(
    const char *raw_path,
    const char *smb_prefix,
    int slot,
    retroplore_smb_vmc_infos_t *out)
{
    char smb_path[128];

    memset(out, 0, sizeof(*out));
    if (retroplore_vmc_format_smb_fname(raw_path, smb_prefix, out->fname, sizeof(out->fname)) != 0) {
        printf("warning: VMC slot %d invalid or oversized SMB path '%s'; skipping\n", slot, raw_path);
        return -1;
    }

    if (snprintf(smb_path, sizeof(smb_path), "smb0:\\%s", out->fname) >= (int)sizeof(smb_path)) {
        printf("warning: VMC slot %d SMB open path too long; skipping\n", slot);
        memset(out, 0, sizeof(*out));
        return -1;
    }

    if (read_file_superblock(smb_path, slot, raw_path, &out->flags, &out->specs) != 0) {
        memset(out, 0, sizeof(*out));
        return -1;
    }

    out->fid = 0xFFFFu;
    out->active = 1;
    return 0;
}

/* ---------- Public Entrypoint ---------- */

static size_t infos_size_for_bsd(retroplore_bsd_t bsd)
{
    switch (bsd) {
    case BSD_USB:
        return sizeof(retroplore_usb_vmc_infos_t);
    case BSD_ATA:
        return sizeof(retroplore_hdd_vmc_infos_t);
    case BSD_SMB:
        return sizeof(retroplore_smb_vmc_infos_t);
    default:
        return 0u;
    }
}

int retroplore_resolve_vmc(
    const retroplore_opts_t *opts,
    void *mcemu_irx,
    size_t mcemu_size,
    int *out_active_slots)
{
    const char *raw_paths[2];
    int want_slot[2] = {0, 0};
    int any_candidate = 0;
    int active_mask = 0;
    size_t infos_size;
    int s;

    if (!opts || !out_active_slots)
        return -1;

    *out_active_slots = 0;
    infos_size = infos_size_for_bsd(opts->bsd);
    if (infos_size == 0u)
        return -1;

    raw_paths[0] = opts->mc0;
    raw_paths[1] = opts->mc1;

    for (s = 0; s < 2; s++) {
        if (raw_paths[s][0] == '\0')
            continue;
        if (!retroplore_vmc_is_same_device(opts->bsd, raw_paths[s])) {
            printf("warning: VMC slot %d '%s' is not on the active -bsd= device; skipping\n",
                   s, raw_paths[s]);
            continue;
        }
        want_slot[s] = 1;
        any_candidate = 1;
    }

    if (!any_candidate) {
        if (mcemu_irx && mcemu_size > 0u) {
            if (retroplore_patch_mcemu(mcemu_irx, mcemu_size, NULL, NULL, infos_size) != 0)
                return -1;
        }
        return 0;
    }

    if (!mcemu_irx || mcemu_size == 0u)
        return -1;

    if (opts->bsd == BSD_USB) {
        retroplore_usb_vmc_infos_t slots[2];
        memset(slots, 0, sizeof(slots));
        if (ensure_usb_stack() == 0) {
            for (s = 0; s < 2; s++) {
                if (want_slot[s] && resolve_usb_slot(raw_paths[s], s, &slots[s]) == 0)
                    active_mask |= (1 << s);
            }
        }
        if (retroplore_patch_mcemu(mcemu_irx, mcemu_size, &slots[0], &slots[1], sizeof(slots[0])) != 0)
            return -1;
    } else if (opts->bsd == BSD_ATA) {
        retroplore_hdd_vmc_infos_t slots[2];
        memset(slots, 0, sizeof(slots));
        if (opts->hdpro) {
            printf("warning: VMC is not supported with -hdpro; skipping\n");
        } else if (ensure_hdd_pfs_stack() == 0) {
            for (s = 0; s < 2; s++) {
                if (want_slot[s] && resolve_hdd_slot(raw_paths[s], s, &slots[s]) == 0)
                    active_mask |= (1 << s);
            }
        }
        if (retroplore_patch_mcemu(mcemu_irx, mcemu_size, &slots[0], &slots[1], sizeof(slots[0])) != 0)
            return -1;
    } else if (opts->bsd == BSD_SMB) {
        retroplore_smb_vmc_infos_t slots[2];
        memset(slots, 0, sizeof(slots));
        if (ensure_smb_connected(opts) == 0) {
            for (s = 0; s < 2; s++) {
                if (want_slot[s] && resolve_smb_slot(raw_paths[s], opts->smb_prefix, s, &slots[s]) == 0)
                    active_mask |= (1 << s);
            }
            disconnect_smb_share();
        }
        if (retroplore_patch_mcemu(mcemu_irx, mcemu_size, &slots[0], &slots[1], sizeof(slots[0])) != 0)
            return -1;
    }

    *out_active_slots = active_mask;
    return 0;
}
