#include "ioprp.h"

#include <stdint.h>
#include <string.h>

#define ROMDIR_ENTRY_SIZE 16u

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u16_le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static int align16(size_t size, size_t *out_aligned)
{
    if (size > SIZE_MAX - 15u)
        return -1;
    *out_aligned = (size + 15u) & ~(size_t)15u;
    return 0;
}

unsigned int retroplore_patch_ioprp(
    const void *base_ioprp,
    void *out_buf,
    size_t out_cap,
    const void *cdvdman,
    unsigned int cdvdman_size,
    const void *cdvdfsv,
    unsigned int cdvdfsv_size,
    const void *eesync,
    unsigned int eesync_size)
{
    const uint8_t *base = (const uint8_t *)base_ioprp;
    uint8_t *out = (uint8_t *)out_buf;
    size_t offset_in = 0;
    size_t offset_out = 0;
    size_t entry_idx = 0;

    if (!base || !out || out_cap < ROMDIR_ENTRY_SIZE)
        return 0;
    if ((cdvdman_size > 0u && !cdvdman) ||
        (cdvdfsv_size > 0u && !cdvdfsv) ||
        (eesync_size > 0u && !eesync))
        return 0;

    for (;;) {
        const uint8_t *in_ent;
        uint8_t *out_ent;
        char entry_name[11];
        uint16_t extinfo_size;
        uint32_t in_file_size;
        const void *src;
        size_t out_file_size;
        size_t aligned_in;
        size_t aligned_out;
        size_t name_len;

        if (entry_idx > (SIZE_MAX / ROMDIR_ENTRY_SIZE) - 1u)
            return 0;
        if ((entry_idx + 1u) * ROMDIR_ENTRY_SIZE > out_cap)
            return 0;

        in_ent = base + entry_idx * ROMDIR_ENTRY_SIZE;
        out_ent = out + entry_idx * ROMDIR_ENTRY_SIZE;

        if (in_ent[0] == '\0') {
            if (entry_idx == 0)
                return 0;
            memset(out_ent, 0, ROMDIR_ENTRY_SIZE);
            break;
        }

        memcpy(entry_name, in_ent, 10);
        entry_name[10] = '\0';
        extinfo_size = read_u16_le(in_ent + 10);
        in_file_size = read_u32_le(in_ent + 12);

        if (strcmp(entry_name, "CDVDMAN") == 0) {
            src = cdvdman;
            out_file_size = cdvdman_size;
        } else if (strcmp(entry_name, "CDVDFSV") == 0) {
            src = cdvdfsv;
            out_file_size = cdvdfsv_size;
        } else if (strcmp(entry_name, "EESYNC") == 0) {
            src = eesync;
            out_file_size = eesync_size;
        } else {
            src = base + offset_in;
            out_file_size = in_file_size;
        }

        if (align16(out_file_size, &aligned_out) != 0)
            return 0;
        if (align16(in_file_size, &aligned_in) != 0)
            return 0;

        if (offset_out > out_cap || aligned_out > out_cap - offset_out)
            return 0;

        if (out_file_size > 0u)
            memcpy(out + offset_out, src, out_file_size);
        if (aligned_out > out_file_size)
            memset(out + offset_out + out_file_size, 0, aligned_out - out_file_size);

        /* Write ROMDIR entry after payload copy so ROMDIR self-entry copy stays intact. */
        memset(out_ent, 0, ROMDIR_ENTRY_SIZE);
        name_len = strlen(entry_name);
        memcpy(out_ent, entry_name, name_len);
        write_u16_le(out_ent + 10, extinfo_size);
        write_u32_le(out_ent + 12, (uint32_t)out_file_size);

        offset_in += aligned_in;
        offset_out += aligned_out;
        entry_idx++;
    }

    if (offset_out > 0xFFFFFFFFu)
        return 0;
    return (unsigned int)offset_out;
}
