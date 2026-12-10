#include "resolve_vmc.h"

#include <stdio.h>
#include <string.h>

typedef char check_vmc_spec_sz[(sizeof(retroplore_vmc_spec_t) == 8) ? 1 : -1];
typedef char check_vmc_sb_sz[(sizeof(retroplore_vmc_superblock_t) == 512) ? 1 : -1];
typedef char check_usb_vmc_sz[(sizeof(retroplore_usb_vmc_infos_t) == 20) ? 1 : -1];
typedef char check_hdd_vmc_sz[(sizeof(retroplore_hdd_vmc_infos_t) == 136) ? 1 : -1];
typedef char check_smb_vmc_sz[(sizeof(retroplore_smb_vmc_infos_t) == 84) ? 1 : -1];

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

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int has_nonempty_file_tail(const char *p)
{
    while (*p == '/' || *p == '\\')
        p++;
    return *p != '\0';
}

int retroplore_vmc_is_same_device(retroplore_bsd_t bsd, const char *path)
{
    const char *colon;

    if (!path || path[0] == '\0')
        return 0;

    switch (bsd) {
    case BSD_USB:
        if (ascii_strncasecmp(path, "mass0:", 6) == 0)
            return has_nonempty_file_tail(path + 6);
        if (ascii_strncasecmp(path, "mass:", 5) == 0)
            return has_nonempty_file_tail(path + 5);
        colon = strchr(path, ':');
        if (colon != NULL)
            return 0;
        return has_nonempty_file_tail(path);

    case BSD_ATA: {
        char part[64];
        char rel[256];

        if (retroplore_parse_pfs_path(path, part, sizeof(part), rel, sizeof(rel)) != 0)
            return 0;
        return has_nonempty_file_tail(rel);
    }

    case BSD_SMB:
        if (ascii_strncasecmp(path, "smb0:", 5) == 0)
            return has_nonempty_file_tail(path + 5);
        if (ascii_strncasecmp(path, "smb:", 4) == 0)
            return has_nonempty_file_tail(path + 4);
        colon = strchr(path, ':');
        if (colon != NULL)
            return 0;
        return has_nonempty_file_tail(path);

    default:
        return 0;
    }
}

int retroplore_vmc_validate_superblock(
    const void *buf,
    size_t len,
    uint64_t file_size,
    int32_t *out_flags,
    retroplore_vmc_spec_t *out_specs)
{
    retroplore_vmc_superblock_t sb;
    uint64_t card_pages;
    uint64_t expected_size;

    if (!buf || len < sizeof(sb) || !out_flags || !out_specs)
        return -1;

    memcpy(&sb, buf, sizeof(sb));

    if (memcmp(sb.magic, RETROPLORE_VMC_MAGIC, RETROPLORE_VMC_MAGIC_LEN) != 0)
        return -1;
    if (sb.mc_type != 0x02u)
        return -1;
    if (sb.page_size == 0u || sb.page_size > 512u ||
        sb.pages_per_cluster == 0u || sb.pages_per_block == 0u ||
        sb.clusters_per_card == 0u) {
        return -1;
    }

    card_pages = (uint64_t)sb.pages_per_cluster * (uint64_t)sb.clusters_per_card;
    if (card_pages == 0ULL || card_pages > 0xFFFFFFFFULL)
        return -1;

    expected_size = card_pages * (uint64_t)sb.page_size;
    if (file_size != expected_size)
        return -1;

    *out_flags = (int32_t)(((uint32_t)sb.mc_flag & 0xFFu) | 0x100u);
    out_specs->page_size = sb.page_size;
    out_specs->block_size = sb.pages_per_block;
    out_specs->card_size = (uint32_t)card_pages;
    return 0;
}

int retroplore_vmc_validate_hdd_extents(
    const retroplore_hdd_pfs_block_t *blocks,
    size_t num_extents,
    uint32_t nsub,
    uint32_t card_size)
{
    uint64_t total_blocks = 0;
    size_t i;

    if (!blocks || num_extents == 0u || num_extents > RETROPLORE_VMC_MAX_HDD_BLOCKS)
        return -1;

    for (i = 0u; i < num_extents; i++) {
        if (blocks[i].subpart > nsub || blocks[i].count == 0u)
            return -1;
        total_blocks += (uint64_t)blocks[i].count;
    }

    if (total_blocks * 16ULL < (uint64_t)card_size)
        return -1;

    return 0;
}

int retroplore_vmc_format_usb_path(
    const char *path,
    char *out_path,
    size_t out_cap)
{
    const char *p = path;
    int written;
    size_t i;

    if (!out_path || out_cap == 0u || !retroplore_vmc_is_same_device(BSD_USB, path))
        return -1;

    if (ascii_strncasecmp(p, "mass0:", 6) == 0)
        p += 6;
    else if (ascii_strncasecmp(p, "mass:", 5) == 0)
        p += 5;

    while (*p == '/' || *p == '\\')
        p++;

    if (*p == '\0')
        return -1;

    written = snprintf(out_path, out_cap, "mass0:/%s", p);
    if (written < 0 || (size_t)written >= out_cap)
        return -1;

    for (i = 7u; out_path[i] != '\0'; i++) {
        if (out_path[i] == '\\')
            out_path[i] = '/';
    }
    return 0;
}

static int normalize_rel_backslash(const char *src, char *dst, size_t cap)
{
    size_t len;
    size_t i;

    if (!src || !dst || cap == 0u)
        return -1;

    while (*src == '/' || *src == '\\')
        src++;

    len = strlen(src);
    while (len > 0u && (src[len - 1u] == '/' || src[len - 1u] == '\\'))
        len--;

    if (len >= cap)
        return -1;

    for (i = 0u; i < len; i++)
        dst[i] = (src[i] == '/') ? '\\' : src[i];
    dst[len] = '\0';
    return 0;
}

int retroplore_vmc_format_smb_fname(
    const char *path,
    const char *smb_prefix,
    char *out_fname,
    size_t fname_cap)
{
    const char *p = path;
    char rel[256];
    char norm_prefix[64];
    size_t plen;
    int written;

    if (!out_fname || fname_cap == 0u || !retroplore_vmc_is_same_device(BSD_SMB, path))
        return -1;

    if (ascii_strncasecmp(p, "smb0:", 5) == 0)
        p += 5;
    else if (ascii_strncasecmp(p, "smb:", 4) == 0)
        p += 4;

    if (normalize_rel_backslash(p, rel, sizeof(rel)) != 0 || rel[0] == '\0')
        return -1;

    norm_prefix[0] = '\0';
    if (smb_prefix && smb_prefix[0] != '\0') {
        if (normalize_rel_backslash(smb_prefix, norm_prefix, sizeof(norm_prefix)) != 0)
            return -1;
    }

    plen = strlen(norm_prefix);
    if (plen > 0u) {
        if (ascii_strncasecmp(rel, norm_prefix, plen) == 0 && rel[plen] == '\\') {
            written = snprintf(out_fname, fname_cap, "%s", rel);
        } else {
            written = snprintf(out_fname, fname_cap, "%s\\%s", norm_prefix, rel);
        }
    } else {
        written = snprintf(out_fname, fname_cap, "%s", rel);
    }

    if (written < 0 || (size_t)written >= fname_cap)
        return -1;

    return 0;
}

int retroplore_patch_mcemu_slot(
    void *mcemu_irx,
    size_t mcemu_size,
    int slot,
    const void *vmc_infos,
    size_t infos_size)
{
    uint8_t *buf = (uint8_t *)mcemu_irx;
    uint32_t marker;
    size_t i;

    if (!buf || !vmc_infos || infos_size == 0u || mcemu_size < 4u)
        return -1;
    if (slot != 0 && slot != 1)
        return -1;

    marker = (slot == 0) ? RETROPLORE_VMC_MARKER_SLOT0 : RETROPLORE_VMC_MARKER_SLOT1;

    for (i = 0u; i + 4u <= mcemu_size; i += 4u) {
        if (rd_le32(buf + i) == marker) {
            if (infos_size > mcemu_size - i)
                return -1;
            memcpy(buf + i, vmc_infos, infos_size);
            return 0;
        }
    }

    return -1;
}

int retroplore_patch_mcemu(
    void *mcemu_irx,
    size_t mcemu_size,
    const void *slot0_infos,
    const void *slot1_infos,
    size_t infos_size)
{
    uint8_t zero_buf[sizeof(retroplore_hdd_vmc_infos_t)];
    const void *s0;
    const void *s1;

    if (!mcemu_irx || infos_size == 0u || infos_size > sizeof(zero_buf))
        return -1;

    memset(zero_buf, 0, sizeof(zero_buf));
    s0 = slot0_infos ? slot0_infos : zero_buf;
    s1 = slot1_infos ? slot1_infos : zero_buf;

    if (retroplore_patch_mcemu_slot(mcemu_irx, mcemu_size, 0, s0, infos_size) != 0)
        return -1;
    if (retroplore_patch_mcemu_slot(mcemu_irx, mcemu_size, 1, s1, infos_size) != 0)
        return -1;

    return 0;
}
