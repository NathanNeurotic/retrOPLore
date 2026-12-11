#include "argv_fmt.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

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

static int pool_appendf(
    char *pool,
    size_t pool_cap,
    size_t *offset,
    char **out_ptr,
    const char *fmt,
    ...)
{
    va_list ap;
    size_t avail;
    int written;

    if (*offset >= pool_cap)
        return -1;
    avail = pool_cap - *offset;

    va_start(ap, fmt);
    written = vsnprintf(pool + *offset, avail, fmt, ap);
    va_end(ap);

    if (written < 0 || (size_t)written >= avail)
        return -1;

    *out_ptr = pool + *offset;
    *offset += (size_t)written + 1u;
    return 0;
}

static const char *bsd_mode_str(retroplore_bsd_t bsd)
{
    switch (bsd) {
    case BSD_USB:
    case BSD_MX4SIO:
        return "USB_MODE";
    case BSD_ATA:
        return "HDD_MODE";
    case BSD_SMB:
        return "ETH_MODE";
    default:
        return NULL;
    }
}

static int strip_cdrom_and_ver(const char *elf, const char **out_start, size_t *out_len)
{
    const char *p = elf;
    size_t len;

    if (!elf || elf[0] == '\0')
        return -1;

    if (ascii_strncasecmp(p, "cdrom0:", 7) == 0) {
        p += 7;
        while (*p == '\\' || *p == '/')
            p++;
    }

    len = strlen(p);
    if (len >= 2u && p[len - 2] == ';' && p[len - 1] == '1')
        len -= 2u;

    if (len == 0u)
        return -1;

    *out_start = p;
    *out_len = len;
    return 0;
}

static int extract_bare_startup(const char *elf, char *out, size_t cap)
{
    const char *p;
    const char *base;
    size_t len;
    size_t i;

    if (cap < 12u || strip_cdrom_and_ver(elf, &p, &len) != 0)
        return -1;

    base = p;
    for (i = 0u; i < len; i++) {
        if (p[i] == '\\' || p[i] == '/')
            base = p + i + 1u;
    }

    len -= (size_t)(base - p);
    if (len == 0u)
        return -1;
    if (len > 11u)
        len = 11u;

    memcpy(out, base, len);
    out[len] = '\0';
    return 0;
}

static int format_elf_path(const char *elf, char *out, size_t cap)
{
    const char *p;
    size_t len;
    int written;
    size_t i;

    if (cap == 0u || strip_cdrom_and_ver(elf, &p, &len) != 0)
        return -1;

    written = snprintf(out, cap, "cdrom0:\\%.*s;1", (int)len, p);
    if (written < 0 || (size_t)written >= cap)
        return -1;

    for (i = 8u; i < 8u + len; i++) {
        if (out[i] == '/')
            out[i] = '\\';
    }
    return 0;
}

static int append_config_arg0(
    const retroplore_opts_t *opts,
    char *pool,
    size_t pool_cap,
    size_t *off,
    char **out_ptr)
{
    const char *mode_str = bsd_mode_str(opts->bsd);
    const char *exit_path = opts->exit_path[0] != '\0' ? opts->exit_path : "Browser";
    const char *ip = "0.0.0.0";
    const char *nm = "0.0.0.0";
    const char *gw = "0.0.0.0";
    unsigned int eth_mode = 0u;
    int disable_debug = opts->dbc ? 0 : 1;
    int gsm_on = opts->gsm_enabled ? 1 : 0;

    if (!mode_str)
        return -1;

    if (opts->bsd == BSD_SMB) {
        if (opts->ps2_ip[0] == '\0' || opts->ps2_nm[0] == '\0' || opts->ps2_gw[0] == '\0')
            return -1;
        ip = opts->ps2_ip;
        nm = opts->ps2_nm;
        gw = opts->ps2_gw;
        eth_mode = (unsigned int)opts->eth_mode;
    }

    return pool_appendf(
        pool, pool_cap, off, out_ptr,
        "%s %d %s %d %s %s %s %u 0 %d",
        mode_str,
        disable_debug,
        exit_path,
        opts->hdd_spindown,
        ip,
        nm,
        gw,
        eth_mode,
        gsm_on);
}

int retroplore_format_093_argv(
    const retroplore_opts_t *opts,
    unsigned int mod_start,
    unsigned int mod_end,
    char *argv_out[6],
    char *pool,
    size_t pool_cap)
{
    size_t cap;
    char startup[12];
    size_t off = 0;

    if (!opts || !argv_out || !pool || pool_cap == 0u)
        return -1;
    cap = (pool_cap > RETROPLORE_EXECPS2_ARGS_MAX) ? RETROPLORE_EXECPS2_ARGS_MAX : pool_cap;
    if (extract_bare_startup(opts->elf, startup, sizeof(startup)) != 0)
        return -1;

    if (append_config_arg0(opts, pool, cap, &off, &argv_out[0]) != 0)
        return -1;
    if (pool_appendf(pool, cap, &off, &argv_out[1], "%u %u", mod_start, mod_end) != 0)
        return -1;
    if (pool_appendf(pool, cap, &off, &argv_out[2], "%s", startup) != 0)
        return -1;
    if (pool_appendf(pool, cap, &off, &argv_out[3], "%u", (unsigned int)(opts->compat_mask & 0xFFu)) != 0)
        return -1;

    if (opts->gsm_enabled) {
        if (pool_appendf(
                pool, cap, &off, &argv_out[4],
                "%d %d %d %llu %llu %u %d %d",
                (int)opts->gsm.interlace,
                (int)opts->gsm.mode,
                (int)opts->gsm.ffmd,
                (unsigned long long)opts->gsm.display,
                (unsigned long long)opts->gsm.syncv,
                (unsigned int)opts->gsm.smode2,
                (int)opts->gsm.dx,
                (int)opts->gsm.dy) != 0)
            return -1;
    } else {
        if (pool_appendf(pool, cap, &off, &argv_out[4], "0") != 0)
            return -1;
    }

    argv_out[5] = NULL;
    return 5;
}

int retroplore_format_093plus_argv(
    const retroplore_opts_t *opts,
    unsigned int eeload_copy,
    unsigned int init_user_mem,
    unsigned int mod_start,
    unsigned int mod_end,
    char *argv_out[8],
    char *pool,
    size_t pool_cap)
{
    size_t cap;
    char startup[12];
    char elf_path[64];
    size_t off = 0;

    if (!opts || !argv_out || !pool || pool_cap == 0u)
        return -1;
    cap = (pool_cap > RETROPLORE_EXECPS2_ARGS_MAX) ? RETROPLORE_EXECPS2_ARGS_MAX : pool_cap;
    if (extract_bare_startup(opts->elf, startup, sizeof(startup)) != 0)
        return -1;
    if (format_elf_path(opts->elf, elf_path, sizeof(elf_path)) != 0)
        return -1;

    if (append_config_arg0(opts, pool, cap, &off, &argv_out[0]) != 0)
        return -1;
    if (pool_appendf(pool, cap, &off, &argv_out[1], "%u %u", eeload_copy, init_user_mem) != 0)
        return -1;
    if (pool_appendf(pool, cap, &off, &argv_out[2], "%u %u", mod_start, mod_end) != 0)
        return -1;
    if (pool_appendf(pool, cap, &off, &argv_out[3], "%s", startup) != 0)
        return -1;
    if (pool_appendf(pool, cap, &off, &argv_out[4], "%u", (unsigned int)(opts->compat_mask & 0x7Fu)) != 0)
        return -1;

    if (opts->gsm_enabled) {
        if (pool_appendf(
                pool, cap, &off, &argv_out[5],
                "%d %d %d %llu %llu %u %d %d %d %d %d",
                (int)opts->gsm.interlace,
                (int)opts->gsm.mode,
                (int)opts->gsm.ffmd,
                (unsigned long long)opts->gsm.display,
                (unsigned long long)opts->gsm.syncv,
                (unsigned int)opts->gsm.smode2,
                (int)opts->gsm.dx,
                (int)opts->gsm.dy,
                (int)opts->gsm.k576p,
                (int)opts->gsm.dxdy,
                (int)opts->gsm.fieldfix) != 0)
            return -1;
    } else {
        if (pool_appendf(pool, cap, &off, &argv_out[5], "0") != 0)
            return -1;
    }

    if (opts->logo) {
        if (pool_appendf(pool, cap, &off, &argv_out[6], "rom0:PS2LOGO") != 0)
            return -1;
        if (pool_appendf(pool, cap, &off, &argv_out[7], "%s", elf_path) != 0)
            return -1;
        return 8;
    }

    if (pool_appendf(pool, cap, &off, &argv_out[6], "%s", elf_path) != 0)
        return -1;
    argv_out[7] = NULL;
    return 7;
}
