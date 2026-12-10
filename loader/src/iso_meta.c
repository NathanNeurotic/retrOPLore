#include "iso_meta.h"
#include "cli.h"

#include <stdio.h>
#include <string.h>

#define ISO_SECTOR_SIZE    2048u
#define ISO_PVD_LSN        16u
#define ISO_CD_MAX_SECTORS 360000u
#define ISO_MAX_ROOT_SECS  128u

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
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

static int is_valid_pvd(const uint8_t *sec)
{
    return sec[0] == 0x01u && memcmp(sec + 1, "CD001", 5) == 0;
}

static int match_system_cnf(const uint8_t *name, uint8_t name_len)
{
    static const char target[] = "SYSTEM.CNF";
    const size_t tlen = sizeof(target) - 1u;

    if (name_len < tlen)
        return 0;
    if (ascii_strncasecmp((const char *)name, target, tlen) != 0)
        return 0;
    if (name_len == tlen)
        return 1;
    return name[tlen] == ';';
}

static int find_system_cnf(
    iso_read_sectors_fn reader,
    void *ctx,
    const uint8_t *pvd,
    uint32_t *out_lba,
    uint32_t *out_size)
{
    uint32_t root_lba;
    uint32_t root_len;
    uint32_t num_secs;
    uint32_t s;
    uint8_t sec[ISO_SECTOR_SIZE];

    if (pvd[156] < 34u)
        return -1;

    root_lba = rd_le32(pvd + 156 + 2);
    root_len = rd_le32(pvd + 156 + 10);
    if (root_len == 0u)
        return -1;

    num_secs = (root_len + ISO_SECTOR_SIZE - 1u) / ISO_SECTOR_SIZE;
    if (num_secs > ISO_MAX_ROOT_SECS)
        num_secs = ISO_MAX_ROOT_SECS;

    for (s = 0; s < num_secs; s++) {
        size_t off = 0;

        if (reader(ctx, root_lba + s, 1u, sec) != 0)
            return -1;

        while (off < ISO_SECTOR_SIZE) {
            uint8_t rec_len = sec[off];
            uint8_t flags;
            uint8_t name_len;

            if (rec_len == 0u)
                break;
            if (rec_len < 34u || off + rec_len > ISO_SECTOR_SIZE)
                break;

            flags = sec[off + 25];
            name_len = sec[off + 32];
            if ((size_t)33u + name_len <= rec_len && !(flags & 0x02u)) {
                if (match_system_cnf(sec + off + 33, name_len)) {
                    *out_lba = rd_le32(sec + off + 2);
                    *out_size = rd_le32(sec + off + 10);
                    return (*out_size > 0u) ? 0 : -1;
                }
            }
            off += rec_len;
        }
    }

    return -1;
}

static int normalize_boot2_value(const char *raw, char *out_startup, size_t startup_cap)
{
    char inner[64];
    const char *p = raw;
    size_t len;
    size_t i;
    int written;

    if (!raw || raw[0] == '\0' || !out_startup || startup_cap == 0u)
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

    written = snprintf(out_startup, startup_cap, "cdrom0:\\%s;1", inner);
    if (written < 0 || (size_t)written >= startup_cap)
        return -1;

    return 0;
}

static int parse_boot2_from_cnf(const char *cnf, size_t len, char *out_startup, size_t startup_cap)
{
    size_t pos = 0;

    while (pos < len) {
        size_t line_end = pos;
        size_t cur;

        while (line_end < len && cnf[line_end] != '\n' && cnf[line_end] != '\r')
            line_end++;

        cur = pos;
        while (cur < line_end && (cnf[cur] == ' ' || cnf[cur] == '\t'))
            cur++;

        if (line_end - cur >= 5u && memcmp(cnf + cur, "BOOT2", 5) == 0) {
            cur += 5u;
            if (cur < line_end && (cnf[cur] == ' ' || cnf[cur] == '\t' || cnf[cur] == '=')) {
                char val[64];
                size_t vlen = 0;

                while (cur < line_end && (cnf[cur] == ' ' || cnf[cur] == '\t'))
                    cur++;
                if (cur >= line_end || cnf[cur] != '=')
                    return -1;
                cur++;
                while (cur < line_end && (cnf[cur] == ' ' || cnf[cur] == '\t'))
                    cur++;

                while (cur < line_end && cnf[cur] != ' ' && cnf[cur] != '\t') {
                    if (vlen + 1u >= sizeof(val))
                        return -1;
                    val[vlen++] = cnf[cur++];
                }
                val[vlen] = '\0';
                return normalize_boot2_value(val, out_startup, startup_cap);
            }
        }

        pos = line_end;
        while (pos < len && (cnf[pos] == '\r' || cnf[pos] == '\n'))
            pos++;
    }

    return -1;
}

int retroplore_probe_iso_meta(
    iso_read_sectors_fn reader,
    void *ctx,
    uint32_t total_sectors,
    char *out_startup,
    size_t startup_cap,
    uint8_t *out_media,
    uint32_t *out_layer1,
    uint8_t out_discid[5])
{
    uint8_t pvd[ISO_SECTOR_SIZE];
    uint8_t probe[ISO_SECTOR_SIZE];
    uint32_t vol_space_size;
    uint32_t layer1 = 0;
    uint32_t ref_sectors;

    if (!reader)
        return -1;
    if (out_startup && startup_cap == 0u)
        return -1;

    if (reader(ctx, ISO_PVD_LSN, 1u, pvd) != 0)
        return -1;
    if (!is_valid_pvd(pvd))
        return -1;

    vol_space_size = rd_le32(pvd + 80);

    if (out_startup) {
        uint32_t cnf_lba = 0;
        uint32_t cnf_size = 0;
        char cnf_buf[ISO_SECTOR_SIZE + 1u];
        size_t to_read;

        if (find_system_cnf(reader, ctx, pvd, &cnf_lba, &cnf_size) != 0)
            return -1;
        if (reader(ctx, cnf_lba, 1u, probe) != 0)
            return -1;

        to_read = cnf_size < ISO_SECTOR_SIZE ? (size_t)cnf_size : ISO_SECTOR_SIZE;
        memcpy(cnf_buf, probe, to_read);
        cnf_buf[to_read] = '\0';

        if (parse_boot2_from_cnf(cnf_buf, to_read, out_startup, startup_cap) != 0)
            return -1;
    }

    if (vol_space_size >= 16u) {
        if ((total_sectors == 0u || vol_space_size < total_sectors) &&
            reader(ctx, vol_space_size, 1u, probe) == 0 &&
            is_valid_pvd(probe)) {
            layer1 = vol_space_size - 16u;
        } else if ((total_sectors == 0u || (vol_space_size <= 0xFFFFFFFFu - 16u && vol_space_size + 16u < total_sectors)) &&
                   reader(ctx, vol_space_size + 16u, 1u, probe) == 0 &&
                   is_valid_pvd(probe)) {
            layer1 = vol_space_size;
        }
    }

    ref_sectors = (total_sectors > 0u) ? total_sectors : vol_space_size;
    if (out_media) {
        if (layer1 > 0u || ref_sectors > ISO_CD_MAX_SECTORS)
            *out_media = RETROPLORE_MEDIA_DVD;
        else
            *out_media = RETROPLORE_MEDIA_CD;
    }

    if (out_layer1)
        *out_layer1 = layer1;

    if (out_discid)
        memset(out_discid, 0, 5);

    return 0;
}
