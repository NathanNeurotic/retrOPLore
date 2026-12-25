#include "cli.h"

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *errbuf, size_t errlen, const char *fmt, ...)
{
    va_list ap;

    if (!errbuf || errlen == 0)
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

static int ascii_strcasecmp(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = ascii_tolower((unsigned char)*a);
        int cb = ascii_tolower((unsigned char)*b);
        if (ca != cb)
            return ca - cb;
        a++;
        b++;
    }
    return ascii_tolower((unsigned char)*a) - ascii_tolower((unsigned char)*b);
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

static int copy_bounded(char *dst, size_t cap, const char *src)
{
    size_t len;

    if (!dst || !src || cap == 0)
        return -1;
    len = strlen(src);
    if (len >= cap)
        return -1;
    memcpy(dst, src, len + 1);
    return 0;
}

static int is_ascii_digit(char c)
{
    return c >= '0' && c <= '9';
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F')
        return 10 + (c - 'A');
    return -1;
}

static int parse_u64_token(const char *tok, uint64_t *out)
{
    char *end = NULL;
    unsigned long long val;
    int base = 10;

    if (!tok || tok[0] == '\0' || !is_ascii_digit(tok[0]))
        return -1;

    if (tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X')) {
        if (hex_nibble(tok[2]) < 0)
            return -1;
        base = 16;
    }

    errno = 0;
    val = strtoull(tok, &end, base);
    if (errno != 0 || end == tok || *end != '\0')
        return -1;

    *out = (uint64_t)val;
    return 0;
}

static int parse_u32_token(const char *tok, uint32_t *out)
{
    uint64_t val = 0;

    if (parse_u64_token(tok, &val) != 0 || val > 0xFFFFFFFFULL)
        return -1;

    *out = (uint32_t)val;
    return 0;
}

static int parse_i32_token(const char *tok, int32_t *out)
{
    char *end = NULL;
    long long val;
    const char *p = tok;
    int base = 10;

    if (!tok || tok[0] == '\0')
        return -1;
    if (*p == '-')
        p++;
    if (!is_ascii_digit(*p))
        return -1;

    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        if (hex_nibble(p[2]) < 0)
            return -1;
        base = 16;
    }

    errno = 0;
    val = strtoll(tok, &end, base);
    if (errno != 0 || end == tok || *end != '\0')
        return -1;
    if (val < (long long)INT32_MIN || val > (long long)INT32_MAX)
        return -1;

    *out = (int32_t)val;
    return 0;
}

static int parse_ipv4(const char *s, char *out, size_t cap)
{
    int octets = 0;
    const char *p = s;

    if (!s || s[0] == '\0')
        return -1;

    while (*p) {
        int val = 0;
        int digits = 0;

        while (is_ascii_digit(*p)) {
            val = val * 10 + (*p - '0');
            if (val > 255)
                return -1;
            digits++;
            p++;
        }
        if (digits == 0 || digits > 3)
            return -1;

        octets++;
        if (*p == '.') {
            if (octets >= 4)
                return -1;
            p++;
            if (*p == '\0')
                return -1;
        } else if (*p != '\0') {
            return -1;
        }
    }

    if (octets != 4)
        return -1;
    return copy_bounded(out, cap, s);
}

static void normalize_slashes_to_back(char *s)
{
    while (*s) {
        if (*s == '/')
            *s = '\\';
        s++;
    }
}

static void normalize_slashes_to_fwd(char *s)
{
    while (*s) {
        if (*s == '\\')
            *s = '/';
        s++;
    }
}

static void strip_ul_dot00(char *path)
{
    size_t len;
    const char *base;
    const char *s;

    if (!path)
        return;

    len = strlen(path);
    if (len < 6 || strcmp(path + len - 3, ".00") != 0)
        return;

    base = path;
    for (s = path; *s; s++) {
        if (*s == '/' || *s == '\\' || *s == ':')
            base = s + 1;
    }

    if (strncmp(base, "ul.", 3) == 0)
        path[len - 3] = '\0';
}

static int normalize_elf_path(const char *val, char *out, size_t cap, char *errbuf, size_t errlen)
{
    char inner[64];
    const char *p = val;
    size_t len;
    int written;

    if (!val || val[0] == '\0') {
        set_err(errbuf, errlen, "-elf= cannot be empty");
        return -1;
    }

    if (ascii_strncasecmp(p, "cdrom0:", 7) == 0)
        p += 7;
    while (*p == '/' || *p == '\\')
        p++;

    if (copy_bounded(inner, sizeof(inner), p) != 0) {
        set_err(errbuf, errlen, "-elf= path is too long");
        return -1;
    }
    normalize_slashes_to_back(inner);

    len = strlen(inner);
    if (len >= 2 && strcmp(inner + len - 2, ";1") == 0)
        inner[len - 2] = '\0';

    if (inner[0] == '\0') {
        set_err(errbuf, errlen, "-elf= path is empty");
        return -1;
    }

    written = snprintf(out, cap, "cdrom0:\\%s;1", inner);
    if (written < 0 || (size_t)written >= cap) {
        set_err(errbuf, errlen, "-elf= normalized path exceeds %zu bytes", cap - 1);
        return -1;
    }
    return 0;
}

static int normalize_prefix_buf(const char *src, char *dst, size_t cap)
{
    char tmp[256];
    size_t start = 0;
    size_t len;

    if (!src || src[0] == '\0') {
        if (cap == 0)
            return -1;
        dst[0] = '\0';
        return 0;
    }

    if (copy_bounded(tmp, sizeof(tmp), src) != 0)
        return -1;

    normalize_slashes_to_back(tmp);
    while (tmp[start] == '\\')
        start++;

    len = strlen(tmp + start);
    while (len > 0 && tmp[start + len - 1] == '\\')
        len--;
    tmp[start + len] = '\0';

    return copy_bounded(dst, cap, tmp + start);
}

static int merge_prefixes(
    const char *path_prefix,
    const char *cli_prefix,
    char *out_prefix,
    size_t prefix_cap,
    char *errbuf,
    size_t errlen)
{
    char p1[256];
    char p2[256];

    if (normalize_prefix_buf(path_prefix, p1, sizeof(p1)) != 0) {
        set_err(errbuf, errlen, "SMB prefix exceeds buffer");
        return -1;
    }
    if (normalize_prefix_buf(cli_prefix, p2, sizeof(p2)) != 0) {
        set_err(errbuf, errlen, "CLI -smb-prefix exceeds buffer");
        return -1;
    }

    if (p1[0] != '\0' && p2[0] != '\0' && strcmp(p1, p2) != 0) {
        set_err(errbuf, errlen, "conflicting SMB prefix: '%s' vs '%s'", p1, p2);
        return -1;
    }

    if (copy_bounded(out_prefix, prefix_cap, p1[0] != '\0' ? p1 : p2) != 0) {
        set_err(errbuf, errlen, "SMB prefix exceeds %zu bytes", prefix_cap - 1);
        return -1;
    }
    return 0;
}

int retroplore_parse_smb_dvd_path(
    const char *dvd,
    int is_ul,
    const char *cli_prefix,
    char *out_prefix,
    size_t prefix_cap,
    uint8_t *out_media,
    char *out_filename,
    size_t fn_cap,
    char *errbuf,
    size_t errlen)
{
    char norm[512];
    const char *p;

    if (!dvd || !out_prefix || prefix_cap == 0 || !out_filename || fn_cap == 0) {
        set_err(errbuf, errlen, "invalid SMB path parser arguments");
        return -1;
    }
    if (copy_bounded(norm, sizeof(norm), dvd) != 0) {
        set_err(errbuf, errlen, "SMB -dvd= path is too long");
        return -1;
    }

    normalize_slashes_to_fwd(norm);
    p = norm;
    if (ascii_strncasecmp(p, "smb:", 4) == 0)
        p += 4;
    while (*p == '/')
        p++;

    if (*p == '\0') {
        set_err(errbuf, errlen, "SMB -dvd= path is empty");
        return -1;
    }

    if (is_ul) {
        char path_prefix[512];
        char base[512];
        const char *slash = strrchr(p, '/');

        if (slash) {
            size_t plen = (size_t)(slash - p);
            memcpy(path_prefix, p, plen);
            path_prefix[plen] = '\0';
            if (copy_bounded(base, sizeof(base), slash + 1) != 0)
                return -1;
        } else {
            path_prefix[0] = '\0';
            if (copy_bounded(base, sizeof(base), p) != 0)
                return -1;
        }

        strip_ul_dot00(base);
        if (base[0] == '\0' || strncmp(base, "ul.", 3) != 0) {
            set_err(errbuf, errlen, "SMB -ul path must name a ul.<CRC>.<GameID> image");
            return -1;
        }
        if (merge_prefixes(path_prefix, cli_prefix, out_prefix, prefix_cap, errbuf, errlen) != 0)
            return -1;
        if (copy_bounded(out_filename, fn_cap, base) != 0) {
            set_err(errbuf, errlen, "SMB filename exceeds %zu bytes", fn_cap - 1);
            return -1;
        }
        return 0;
    }

    /* Non-UL SMB path must contain /[prefix/]CD/<file> or /[prefix/]DVD/<file>. */
    {
        const char *seg = p;
        const char *media_pos = NULL;
        uint8_t media = RETROPLORE_MEDIA_UNSET;
        size_t media_len = 0;

        while (*seg) {
            if (ascii_strncasecmp(seg, "CD/", 3) == 0) {
                media_pos = seg;
                media = RETROPLORE_MEDIA_CD;
                media_len = 3;
                break;
            }
            if (ascii_strncasecmp(seg, "DVD/", 4) == 0) {
                media_pos = seg;
                media = RETROPLORE_MEDIA_DVD;
                media_len = 4;
                break;
            }
            seg = strchr(seg, '/');
            if (!seg)
                break;
            seg++;
        }

        if (!media_pos) {
            set_err(errbuf, errlen, "SMB path '%s' must contain CD/ or DVD/", dvd);
            return -1;
        }

        {
            char path_prefix[512];
            char fname[512];
            const char *fn_start = media_pos + media_len;
            size_t plen = (size_t)(media_pos - p);

            while (*fn_start == '/')
                fn_start++;
            if (*fn_start == '\0') {
                set_err(errbuf, errlen, "SMB path '%s' is missing filename", dvd);
                return -1;
            }

            memcpy(path_prefix, p, plen);
            path_prefix[plen] = '\0';

            if (copy_bounded(fname, sizeof(fname), fn_start) != 0)
                return -1;
            normalize_slashes_to_back(fname);

            if (merge_prefixes(path_prefix, cli_prefix, out_prefix, prefix_cap, errbuf, errlen) != 0)
                return -1;
            if (copy_bounded(out_filename, fn_cap, fname) != 0) {
                set_err(errbuf, errlen, "SMB filename exceeds %zu bytes", fn_cap - 1);
                return -1;
            }
            if (out_media)
                *out_media = media;
        }
    }

    return 0;
}

int retroplore_parse_pfs_path(
    const char *path,
    char *out_part,
    size_t part_cap,
    char *out_rel,
    size_t rel_cap)
{
    const char *rel = NULL;

    if (!path || !out_part || part_cap == 0 || !out_rel || rel_cap == 0)
        return -1;

    if (strncmp(path, "hdd0:", 5) == 0) {
        const char *p = path + 5;
        const char *marker = strstr(p, ":pfs:");
        size_t marker_len = 5;
        size_t plen;

        if (!marker) {
            marker = strstr(p, ":pfs0:");
            marker_len = 6;
        }
        if (!marker || marker == p)
            return -1;

        plen = (size_t)(marker - p);
        if (plen >= part_cap)
            return -1;
        memcpy(out_part, p, plen);
        out_part[plen] = '\0';
        rel = marker + marker_len;
    } else if (strncmp(path, "pfs0:", 5) == 0) {
        if (copy_bounded(out_part, part_cap, "+OPL") != 0)
            return -1;
        rel = path + 5;
    } else if (strncmp(path, "pfs:", 4) == 0) {
        if (copy_bounded(out_part, part_cap, "+OPL") != 0)
            return -1;
        rel = path + 4;
    } else {
        return -1;
    }

    if (*rel == '\0')
        return copy_bounded(out_rel, rel_cap, "/");

    if (*rel == '/')
        return copy_bounded(out_rel, rel_cap, rel);

    {
        int n = snprintf(out_rel, rel_cap, "/%s", rel);
        if (n < 0 || (size_t)n >= rel_cap)
            return -1;
    }
    return 0;
}

static int parse_gc(const char *val, uint32_t *out_mask, char *errbuf, size_t errlen)
{
    uint32_t mask = 0;
    const char *p = val;

    if (!val || val[0] == '\0') {
        set_err(errbuf, errlen, "-gc= requires one or more digits in 1..8");
        return -1;
    }

    while (*p) {
        if (*p < '1' || *p > '8') {
            set_err(errbuf, errlen, "invalid -gc= digit '%c' (expected 1..8)", *p);
            return -1;
        }
        mask |= (1u << (*p - '1'));
        p++;
    }

    *out_mask = mask;
    return 0;
}

static int parse_lba_list(const char *val, retroplore_opts_t *out, char *errbuf, size_t errlen)
{
    char buf[256];
    char *p;
    int count = 0;

    if (!val || val[0] == '\0') {
        set_err(errbuf, errlen, "-lba= cannot be empty");
        return -1;
    }
    if (copy_bounded(buf, sizeof(buf), val) != 0) {
        set_err(errbuf, errlen, "-lba= string is too long");
        return -1;
    }

    p = buf;
    for (;;) {
        char *comma = strchr(p, ',');
        uint32_t lba = 0;

        if (comma)
            *comma = '\0';

        if (count >= RETROPLORE_MAX_LBAS) {
            set_err(errbuf, errlen, "-lba= accepts at most %d entries", RETROPLORE_MAX_LBAS);
            return -1;
        }
        if (parse_u32_token(p, &lba) != 0) {
            set_err(errbuf, errlen, "invalid 32-bit -lba= value '%s'", p);
            return -1;
        }
        out->lbas[count++] = lba;

        if (!comma)
            break;
        p = comma + 1;
    }

    out->lba_count = count;
    return 0;
}

static int parse_dma(const char *val, uint8_t *out_dma, char *errbuf, size_t errlen)
{
    struct dma_entry {
        const char *name;
        uint8_t mode;
    };
    static const struct dma_entry table[] = {
        {"mdma0", RETROPLORE_DMA_MDMA0},
        {"mdma1", RETROPLORE_DMA_MDMA1},
        {"mdma2", RETROPLORE_DMA_MDMA2},
        {"udma0", RETROPLORE_DMA_UDMA0},
        {"udma1", RETROPLORE_DMA_UDMA1},
        {"udma2", RETROPLORE_DMA_UDMA2},
        {"udma3", RETROPLORE_DMA_UDMA3},
        {"udma4", RETROPLORE_DMA_UDMA4},
    };
    size_t i;

    for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (ascii_strcasecmp(val, table[i].name) == 0) {
            *out_dma = table[i].mode;
            return 0;
        }
    }

    set_err(errbuf, errlen, "invalid -dma= mode '%s'", val);
    return -1;
}

static int parse_discid(const char *val, uint8_t out_id[5], char *errbuf, size_t errlen)
{
    size_t i;

    if (!val || strlen(val) != 10) {
        set_err(errbuf, errlen, "-discid= must be exactly 10 hex characters");
        return -1;
    }

    for (i = 0; i < 5; i++) {
        int hi = hex_nibble(val[i * 2]);
        int lo = hex_nibble(val[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            set_err(errbuf, errlen, "-discid= contains invalid hex character");
            return -1;
        }
        out_id[i] = (uint8_t)((hi << 4) | lo);
    }
    return 0;
}

static int parse_gsm(const char *val, retroplore_opts_t *out, char *errbuf, size_t errlen)
{
    char buf[256];
    char *tokens[12];
    char *p;
    int count = 0;

    if (!val || val[0] == '\0') {
        set_err(errbuf, errlen, "-gsm= cannot be empty");
        return -1;
    }
    if (copy_bounded(buf, sizeof(buf), val) != 0) {
        set_err(errbuf, errlen, "-gsm= string is too long");
        return -1;
    }

    p = buf;
    for (;;) {
        char *colon = strchr(p, ':');
        if (colon)
            *colon = '\0';
        if (count >= 12) {
            set_err(errbuf, errlen, "-gsm= has too many fields (expected 8 or 11)");
            return -1;
        }
        tokens[count++] = p;
        if (!colon)
            break;
        p = colon + 1;
    }

    if (count != 8 && count != 11) {
        set_err(errbuf, errlen, "-gsm= requires 8 or 11 colon-separated fields (got %d)", count);
        return -1;
    }

    memset(&out->gsm, 0, sizeof(out->gsm));
    if (parse_i32_token(tokens[0], &out->gsm.interlace) != 0 ||
        parse_i32_token(tokens[1], &out->gsm.mode) != 0 ||
        parse_i32_token(tokens[2], &out->gsm.ffmd) != 0 ||
        parse_u64_token(tokens[3], &out->gsm.display) != 0 ||
        parse_u64_token(tokens[4], &out->gsm.syncv) != 0 ||
        parse_u32_token(tokens[5], &out->gsm.smode2) != 0 ||
        parse_i32_token(tokens[6], &out->gsm.dx) != 0 ||
        parse_i32_token(tokens[7], &out->gsm.dy) != 0) {
        set_err(errbuf, errlen, "-gsm= contains invalid numeric token");
        return -1;
    }

    if (count == 11) {
        if (parse_i32_token(tokens[8], &out->gsm.k576p) != 0 ||
            parse_i32_token(tokens[9], &out->gsm.dxdy) != 0 ||
            parse_i32_token(tokens[10], &out->gsm.fieldfix) != 0) {
            set_err(errbuf, errlen, "-gsm= contains invalid extended numeric token");
            return -1;
        }
    }

    out->gsm_enabled = 1;
    out->gsm_count = count;
    return 0;
}

const char *retroplore_mx4sio_path(const char *dvd, int *slot)
{
    size_t len;

    if (!dvd || !slot)
        return NULL;
    *slot = -1;
    if (ascii_strncasecmp(dvd, "mx4sio:", 7) == 0)
        dvd += 7;
    else if (ascii_strncasecmp(dvd, "mass:", 5) == 0)
        dvd += 5;
    else if (ascii_strncasecmp(dvd, "mass", 4) == 0 && is_ascii_digit(dvd[4]) && dvd[5] == ':') {
        *slot = dvd[4] - '0';
        dvd += 6;
    }

    while (*dvd == '/' || *dvd == '\\')
        dvd++;
    len = strlen(dvd);
    if (strchr(dvd, ':') || len <= 4u || ascii_strcasecmp(dvd + len - 4u, ".iso") != 0)
        return NULL;
    return dvd;
}

static int parse_single_flag(const char *arg, retroplore_opts_t *out, char *errbuf, size_t errlen)
{
    if (strncmp(arg, "-bsd=", 5) == 0) {
        const char *v = arg + 5;
        if (strcmp(v, "usb") == 0)
            out->bsd = BSD_USB;
        else if (strcmp(v, "ata") == 0)
            out->bsd = BSD_ATA;
        else if (strcmp(v, "smb") == 0)
            out->bsd = BSD_SMB;
        else if (strcmp(v, "mx4sio") == 0)
            out->bsd = BSD_MX4SIO;
        else {
            set_err(errbuf, errlen, "invalid -bsd= '%s' (expected usb, ata, smb, or mx4sio)", v);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-core=", 6) == 0) {
        const char *v = arg + 6;
        if (strcmp(v, "093") == 0)
            out->core = CORE_093;
        else if (strcmp(v, "093plus") == 0)
            out->core = CORE_093PLUS;
        else {
            set_err(errbuf, errlen, "invalid -core= '%s' (expected 093 or 093plus)", v);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-dvd=", 5) == 0) {
        if (arg[5] == '\0' || copy_bounded(out->dvd, sizeof(out->dvd), arg + 5) != 0) {
            set_err(errbuf, errlen, "invalid or oversized -dvd= path");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-elf=", 5) == 0)
        return normalize_elf_path(arg + 5, out->elf, sizeof(out->elf), errbuf, errlen);
    if (strncmp(arg, "-gc=", 4) == 0)
        return parse_gc(arg + 4, &out->compat_mask, errbuf, errlen);
    if (strncmp(arg, "-mc0=", 5) == 0) {
        if (arg[5] == '\0' || copy_bounded(out->mc0, sizeof(out->mc0), arg + 5) != 0) {
            set_err(errbuf, errlen, "invalid or oversized -mc0= path");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-mc1=", 5) == 0) {
        if (arg[5] == '\0' || copy_bounded(out->mc1, sizeof(out->mc1), arg + 5) != 0) {
            set_err(errbuf, errlen, "invalid or oversized -mc1= path");
            return -1;
        }
        return 0;
    }
    if (strcmp(arg, "-logo") == 0) {
        out->logo = 1;
        return 0;
    }
    if (strcmp(arg, "-dbc") == 0) {
        out->dbc = 1;
        return 0;
    }
    if (strncmp(arg, "-exit=", 6) == 0) {
        const char *v = arg + 6;
        if (v[0] == '\0') {
            set_err(errbuf, errlen, "invalid or oversized -exit= path");
            return -1;
        }
        if (strchr(v, ' ') != NULL || strchr(v, '\t') != NULL) {
            set_err(errbuf, errlen, "-exit= path cannot contain spaces or tabs");
            return -1;
        }
        if (copy_bounded(out->exit_path, sizeof(out->exit_path), v) != 0) {
            set_err(errbuf, errlen, "oversized -exit= path (max %zu bytes)", sizeof(out->exit_path) - 1u);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-coredir=", 9) == 0) {
        if (arg[9] == '\0' || copy_bounded(out->coredir, sizeof(out->coredir), arg + 9) != 0) {
            set_err(errbuf, errlen, "invalid or oversized -coredir= path");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-moddir=", 8) == 0) {
        if (arg[8] == '\0' || copy_bounded(out->moddir, sizeof(out->moddir), arg + 8) != 0) {
            set_err(errbuf, errlen, "invalid or oversized -moddir= path");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-lba=", 5) == 0)
        return parse_lba_list(arg + 5, out, errbuf, errlen);
    if (strncmp(arg, "-lba48=", 7) == 0) {
        if (strcmp(arg + 7, "0") == 0)
            out->lba48 = 0;
        else if (strcmp(arg + 7, "1") == 0)
            out->lba48 = 1;
        else {
            set_err(errbuf, errlen, "invalid -lba48= '%s' (expected 0 or 1)", arg + 7);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-dma=", 5) == 0)
        return parse_dma(arg + 5, &out->dma_mode, errbuf, errlen);
    if (strncmp(arg, "-hdd-spindown=", 14) == 0) {
        uint32_t v = 0;
        if (parse_u32_token(arg + 14, &v) != 0 || v > 255u) {
            set_err(errbuf, errlen, "invalid -hdd-spindown= '%s' (expected 0..255)", arg + 14);
            return -1;
        }
        out->hdd_spindown = (int)v;
        return 0;
    }
    if (strcmp(arg, "-hdpro") == 0) {
        out->hdpro = 1;
        return 0;
    }
    if (strncmp(arg, "-media=", 7) == 0) {
        if (ascii_strcasecmp(arg + 7, "cd") == 0)
            out->media = RETROPLORE_MEDIA_CD;
        else if (ascii_strcasecmp(arg + 7, "dvd") == 0)
            out->media = RETROPLORE_MEDIA_DVD;
        else {
            set_err(errbuf, errlen, "invalid -media= '%s' (expected cd or dvd)", arg + 7);
            return -1;
        }
        out->media_explicit = 1;
        return 0;
    }
    if (strncmp(arg, "-layer1=", 8) == 0) {
        if (parse_u32_token(arg + 8, &out->layer1) != 0) {
            set_err(errbuf, errlen, "invalid -layer1= '%s'", arg + 8);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-discid=", 8) == 0) {
        if (parse_discid(arg + 8, out->discid, errbuf, errlen) != 0)
            return -1;
        out->has_discid = 1;
        return 0;
    }
    if (strcmp(arg, "-ul") == 0) {
        out->is_ul = 1;
        return 0;
    }
    if (strncmp(arg, "-parts=", 7) == 0) {
        uint32_t v = 0;
        if (parse_u32_token(arg + 7, &v) != 0 || v < 1u || v > (uint32_t)RETROPLORE_MAX_LBAS) {
            set_err(errbuf, errlen, "invalid -parts= '%s' (expected 1..10)", arg + 7);
            return -1;
        }
        out->ul_parts = (int)v;
        return 0;
    }
    if (strncmp(arg, "-smb-ip=", 8) == 0) {
        if (parse_ipv4(arg + 8, out->smb_ip, sizeof(out->smb_ip)) != 0) {
            set_err(errbuf, errlen, "invalid -smb-ip= '%s'", arg + 8);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-smb-port=", 10) == 0) {
        uint32_t v = 0;
        if (parse_u32_token(arg + 10, &v) != 0 || v < 1u || v > 65535u) {
            set_err(errbuf, errlen, "invalid -smb-port= '%s' (expected 1..65535)", arg + 10);
            return -1;
        }
        out->smb_port = (uint16_t)v;
        return 0;
    }
    if (strncmp(arg, "-smb-share=", 11) == 0) {
        if (arg[11] == '\0' || copy_bounded(out->smb_share, sizeof(out->smb_share), arg + 11) != 0) {
            set_err(errbuf, errlen, "invalid or oversized -smb-share=");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-smb-prefix=", 12) == 0) {
        if (normalize_prefix_buf(arg + 12, out->smb_prefix, sizeof(out->smb_prefix)) != 0) {
            set_err(errbuf, errlen, "oversized -smb-prefix= (max 31 bytes)");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-smb-user=", 10) == 0) {
        if (copy_bounded(out->smb_user, sizeof(out->smb_user), arg + 10) != 0) {
            set_err(errbuf, errlen, "oversized -smb-user= (max 31 bytes)");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-smb-pass=", 10) == 0) {
        if (copy_bounded(out->smb_pass, sizeof(out->smb_pass), arg + 10) != 0) {
            set_err(errbuf, errlen, "oversized -smb-pass= (max 31 bytes)");
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-ip=", 4) == 0) {
        if (parse_ipv4(arg + 4, out->ps2_ip, sizeof(out->ps2_ip)) != 0) {
            set_err(errbuf, errlen, "invalid -ip= '%s'", arg + 4);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-nm=", 4) == 0) {
        if (parse_ipv4(arg + 4, out->ps2_nm, sizeof(out->ps2_nm)) != 0) {
            set_err(errbuf, errlen, "invalid -nm= '%s'", arg + 4);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-gw=", 4) == 0) {
        if (parse_ipv4(arg + 4, out->ps2_gw, sizeof(out->ps2_gw)) != 0) {
            set_err(errbuf, errlen, "invalid -gw= '%s'", arg + 4);
            return -1;
        }
        return 0;
    }
    if (strncmp(arg, "-ethmode=", 9) == 0) {
        uint32_t v = 0;
        if (parse_u32_token(arg + 9, &v) != 0 || v > 4u) {
            set_err(errbuf, errlen, "invalid -ethmode= '%s' (expected 0..4)", arg + 9);
            return -1;
        }
        out->eth_mode = (uint8_t)v;
        return 0;
    }
    if (strncmp(arg, "-gsm=", 5) == 0)
        return parse_gsm(arg + 5, out, errbuf, errlen);

    set_err(errbuf, errlen, "unknown argument: %s", arg);
    return -1;
}

static int validate_opts(retroplore_opts_t *out, char *errbuf, size_t errlen)
{
    if (out->bsd == BSD_NONE) {
        set_err(errbuf, errlen, "-bsd=usb|ata|smb|mx4sio is required");
        return -1;
    }

    if (out->bsd == BSD_MX4SIO) {
        int slot;

        if (!retroplore_mx4sio_path(out->dvd, &slot) || out->is_ul || out->lba_count != 0) {
            set_err(errbuf, errlen, "-bsd=mx4sio requires an ISO -dvd= path (no -ul or -lba=)");
            return -1;
        }
        if (out->mc0[0] || out->mc1[0]) {
            set_err(errbuf, errlen, "-bsd=mx4sio requires physical save cards; VMC options are unsupported");
            return -1;
        }
        if (out->hdpro) {
            set_err(errbuf, errlen, "-hdpro requires -bsd=ata");
            return -1;
        }
        if (!out->moddir[0] || out->coredir[0]) {
            set_err(errbuf, errlen, "-bsd=mx4sio requires -moddir= and the bundled core (no -coredir=)");
            return -1;
        }
        return 0;
    }
    if (out->moddir[0]) {
        set_err(errbuf, errlen, "-moddir= requires -bsd=mx4sio");
        return -1;
    }

    if (out->is_ul && out->dvd[0] != '\0')
        strip_ul_dot00(out->dvd);

    if (out->hdpro) {
        if (out->bsd != BSD_ATA) {
            set_err(errbuf, errlen, "-hdpro requires -bsd=ata");
            return -1;
        }
        if (out->lba_count != 1) {
            set_err(errbuf, errlen, "-hdpro requires exactly 1 -lba= value");
            return -1;
        }
        if (out->elf[0] == '\0') {
            set_err(errbuf, errlen, "-hdpro requires -elf=");
            return -1;
        }
        if (out->lba48 != 0 && out->lba48 != 1) {
            set_err(errbuf, errlen, "-hdpro requires -lba48=0 or -lba48=1");
            return -1;
        }
        return 0;
    }

    if (out->bsd == BSD_SMB) {
        char parsed_prefix[32];
        char parsed_fn[80];
        uint8_t parsed_media = out->media;

        if (out->ps2_ip[0] == '\0' || out->ps2_nm[0] == '\0' || out->ps2_gw[0] == '\0') {
            set_err(errbuf, errlen, "-bsd=smb requires -ip=, -nm=, and -gw=");
            return -1;
        }
        if (out->smb_ip[0] == '\0' || out->smb_share[0] == '\0') {
            set_err(errbuf, errlen, "-bsd=smb requires -smb-ip= and -smb-share=");
            return -1;
        }
        if (out->dvd[0] == '\0') {
            set_err(errbuf, errlen, "-bsd=smb requires -dvd=");
            return -1;
        }
        if (retroplore_parse_smb_dvd_path(
                out->dvd, out->is_ul, out->smb_prefix,
                parsed_prefix, sizeof(parsed_prefix),
                &parsed_media, parsed_fn, sizeof(parsed_fn),
                errbuf, errlen) != 0) {
            return -1;
        }
        if (copy_bounded(out->smb_prefix, sizeof(out->smb_prefix), parsed_prefix) != 0) {
            set_err(errbuf, errlen, "SMB prefix exceeds buffer");
            return -1;
        }
        if (out->media == RETROPLORE_MEDIA_UNSET)
            out->media = parsed_media;
        return 0;
    }

    if (out->bsd == BSD_USB) {
        int fast_path = (out->lba_count > 0 && out->elf[0] != '\0' && out->media != RETROPLORE_MEDIA_UNSET);
        if (!fast_path && out->dvd[0] == '\0') {
            set_err(errbuf, errlen, "-bsd=usb requires -dvd= (or -lba=, -elf=, and -media=)");
            return -1;
        }
        return 0;
    }

    if (out->bsd == BSD_ATA) {
        if (out->lba_count == 0 && out->dvd[0] == '\0') {
            set_err(errbuf, errlen, "-bsd=ata requires -dvd= or -lba=");
            return -1;
        }
        if (out->lba_count > 1) {
            set_err(errbuf, errlen, "-bsd=ata accepts at most 1 -lba= value");
            return -1;
        }
        return 0;
    }

    return 0;
}

int retroplore_parse_cli(int argc, char **argv, retroplore_opts_t *out, char *errbuf, size_t errlen)
{
    int i;

    if (!out || argc <= 0 || !argv) {
        set_err(errbuf, errlen, "invalid CLI arguments");
        return -1;
    }

    memset(out, 0, sizeof(*out));
    out->core = CORE_093PLUS;
    out->dma_mode = RETROPLORE_DMA_UDMA4;
    copy_bounded(out->exit_path, sizeof(out->exit_path), "Browser");
    out->smb_port = 445;
    out->lba48 = -1;

    if (errbuf && errlen > 0)
        errbuf[0] = '\0';

    for (i = 1; i < argc; i++) {
        if (!argv[i]) {
            set_err(errbuf, errlen, "null argv[%d]", i);
            return -1;
        }
        if (parse_single_flag(argv[i], out, errbuf, errlen) != 0)
            return -1;
    }

    return validate_opts(out, errbuf, errlen);
}
