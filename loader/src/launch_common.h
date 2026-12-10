#ifndef RETROPLORE_LAUNCH_COMMON_H
#define RETROPLORE_LAUNCH_COMMON_H

#include "cli.h"
#include "coredir.h"
#include "ioprp.h"
#include "patch_settings.h"
#include "resolve_vmc.h"

#include <tamtypes.h>

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RP_ELF_MAGIC        0x464C457Fu
#define RP_ELF_PT_LOAD      1u
#define RP_EECORE_MIN_ADDR  0x00088000u
#define RP_EECORE_MAX_ADDR  0x00097000u
#define RP_MOD_STORAGE      0x00097000u
#define RP_MOD_STORAGE_HI   0x01C00000u
#define RP_LOW_MEM_LIMIT    0x01000000u

typedef struct {
    u8 ident[16];
    u16 type;
    u16 machine;
    u32 version;
    u32 entry;
    u32 phoff;
    u32 shoff;
    u32 flags;
    u16 ehsize;
    u16 phentsize;
    u16 phnum;
    u16 shentsize;
    u16 shnum;
    u16 shstrndx;
} rp_elf_ehdr_t;

typedef struct {
    u32 type;
    u32 offset;
    u32 vaddr;
    u32 paddr;
    u32 filesz;
    u32 memsz;
    u32 flags;
    u32 align;
} rp_elf_phdr_t;

typedef struct {
    void *ptr;
    unsigned int info;
} rp_irxptr_t;

typedef struct {
    rp_irxptr_t *modules;
    int count;
} rp_irxtab_t;

#define RP_SET_OPL_MOD_ID(x)   (((unsigned int)(x)) << 24)
#define RP_GET_OPL_MOD_SIZE(x) ((unsigned int)(x) & 0x00FFFFFFu)

typedef struct {
    void *ptr;
    unsigned int size;
    int owned;
} rp_blob_t;

static void launch_set_err(char *errbuf, size_t errlen, const char *fmt, ...)
{
    va_list ap;

    if (!errbuf || errlen == 0u)
        return;
    va_start(ap, fmt);
    vsnprintf(errbuf, errlen, fmt, ap);
    va_end(ap);
}

static void rp_blob_free(rp_blob_t *b)
{
    if (b && b->owned && b->ptr)
        free(b->ptr);
    if (b) {
        b->ptr = NULL;
        b->size = 0u;
        b->owned = 0;
    }
}

static int rp_resolve_blob(
    const char *coredir,
    const char *filename,
    const void *fallback_ptr,
    unsigned int fallback_size,
    rp_blob_t *out,
    char *errbuf,
    size_t errlen)
{
    if (retroplore_coredir_resolve_blob(
            coredir, filename, fallback_ptr, fallback_size,
            &out->ptr, &out->size, &out->owned) != 0) {
        launch_set_err(errbuf, errlen, "failed to load override '%s'", filename);
        return -1;
    }
    return 0;
}

static int rp_resolve_and_patch_cdvdman_and_ioprp(
    const retroplore_opts_t *opts,
    const char *cdvdman_filename,
    const void *cdvdman_fallback,
    unsigned int cdvdman_fallback_size,
    const void *cdvdfsv_fallback,
    unsigned int cdvdfsv_fallback_size,
    const void *eesync_fallback,
    unsigned int eesync_fallback_size,
    const void *ioprp_fallback,
    unsigned int ioprp_fallback_size,
    const void *cdvdman_settings,
    size_t settings_size,
    void **out_patched_ioprp,
    unsigned int *out_patched_ioprp_size,
    char *errbuf,
    size_t errlen)
{
    rp_blob_t cdvdman_raw = {NULL, 0u, 0};
    rp_blob_t cdvdfsv = {NULL, 0u, 0};
    rp_blob_t eesync = {NULL, 0u, 0};
    rp_blob_t ioprp_base = {NULL, 0u, 0};
    void *cdvdman_rw = NULL;
    void *ioprp_padded = NULL;
    const void *ioprp_src = NULL;
    void *patched_ioprp = NULL;
    size_t patched_cap;
    unsigned int patched_size;

    *out_patched_ioprp = NULL;
    *out_patched_ioprp_size = 0u;

    if (rp_resolve_blob(opts->coredir, cdvdman_filename, cdvdman_fallback, cdvdman_fallback_size, &cdvdman_raw, errbuf, errlen) != 0 ||
        rp_resolve_blob(opts->coredir, "cdvdfsv.irx", cdvdfsv_fallback, cdvdfsv_fallback_size, &cdvdfsv, errbuf, errlen) != 0 ||
        rp_resolve_blob(opts->coredir, "eesync.irx", eesync_fallback, eesync_fallback_size, &eesync, errbuf, errlen) != 0 ||
        rp_resolve_blob(opts->coredir, "IOPRP.img", ioprp_fallback, ioprp_fallback_size, &ioprp_base, errbuf, errlen) != 0) {
        goto fail;
    }

    if (!cdvdman_raw.ptr || cdvdman_raw.size == 0u) {
        launch_set_err(errbuf, errlen, "empty cdvdman module");
        goto fail;
    }

    cdvdman_rw = malloc(cdvdman_raw.size);
    if (!cdvdman_rw) {
        launch_set_err(errbuf, errlen, "out of memory copying cdvdman (%u bytes)", cdvdman_raw.size);
        goto fail;
    }
    memcpy(cdvdman_rw, cdvdman_raw.ptr, cdvdman_raw.size);

    if (retroplore_patch_cdvdman_settings(cdvdman_rw, cdvdman_raw.size, cdvdman_settings, settings_size) != 0) {
        launch_set_err(errbuf, errlen, "failed to patch cdvdman_settings in '%s'", cdvdman_filename);
        goto fail;
    }

    /* Enforce >= 16-byte zero tail padding precondition on base_ioprp. */
    if (ioprp_base.owned) {
        ioprp_src = ioprp_base.ptr; /* coredir_resolve_blob appends 16 zero bytes */
    } else {
        ioprp_padded = malloc((size_t)ioprp_base.size + 16u);
        if (!ioprp_padded) {
            launch_set_err(errbuf, errlen, "out of memory padding IOPRP.img");
            goto fail;
        }
        memcpy(ioprp_padded, ioprp_base.ptr, ioprp_base.size);
        memset((uint8_t *)ioprp_padded + ioprp_base.size, 0, 16u);
        ioprp_src = ioprp_padded;
    }

    patched_cap = (size_t)ioprp_base.size + (size_t)cdvdman_raw.size +
                  (size_t)cdvdfsv.size + (size_t)eesync.size + 512u;
    patched_ioprp = malloc(patched_cap);
    if (!patched_ioprp) {
        launch_set_err(errbuf, errlen, "out of memory allocating patched IOPRP (%zu bytes)", patched_cap);
        goto fail;
    }

    patched_size = retroplore_patch_ioprp(
        ioprp_src,
        patched_ioprp,
        patched_cap,
        cdvdman_rw,
        cdvdman_raw.size,
        cdvdfsv.ptr,
        cdvdfsv.size,
        eesync.ptr,
        eesync.size);
    if (patched_size == 0u) {
        launch_set_err(errbuf, errlen, "retroplore_patch_ioprp failed");
        goto fail;
    }

    free(ioprp_padded);
    free(cdvdman_rw);
    rp_blob_free(&ioprp_base);
    rp_blob_free(&eesync);
    rp_blob_free(&cdvdfsv);
    rp_blob_free(&cdvdman_raw);

    *out_patched_ioprp = patched_ioprp;
    *out_patched_ioprp_size = patched_size;
    return 0;

fail:
    free(patched_ioprp);
    free(ioprp_padded);
    free(cdvdman_rw);
    rp_blob_free(&ioprp_base);
    rp_blob_free(&eesync);
    rp_blob_free(&cdvdfsv);
    rp_blob_free(&cdvdman_raw);
    return -1;
}

static int rp_validate_eecore_elf(
    const void *elf_buf,
    unsigned int elf_size,
    u32 *out_entry,
    char *errbuf,
    size_t errlen)
{
    const rp_elf_ehdr_t *eh;
    const rp_elf_phdr_t *eph;
    u16 i;
    int has_load = 0;

    if (!elf_buf || elf_size < sizeof(*eh)) {
        launch_set_err(errbuf, errlen, "invalid ee_core ELF buffer");
        return -1;
    }

    eh = (const rp_elf_ehdr_t *)elf_buf;
    if (*(const u32 *)eh->ident != RP_ELF_MAGIC) {
        launch_set_err(errbuf, errlen, "ee_core ELF bad magic");
        return -1;
    }
    if (eh->phentsize != sizeof(rp_elf_phdr_t) || eh->phnum == 0u ||
        eh->phoff > elf_size ||
        (size_t)eh->phnum * sizeof(rp_elf_phdr_t) > (size_t)(elf_size - eh->phoff)) {
        launch_set_err(errbuf, errlen, "ee_core ELF truncated program headers");
        return -1;
    }

    eph = (const rp_elf_phdr_t *)((const uint8_t *)elf_buf + eh->phoff);
    for (i = 0u; i < eh->phnum; i++) {
        if (eph[i].type != RP_ELF_PT_LOAD)
            continue;
        has_load = 1;
        if (eph[i].filesz > eph[i].memsz ||
            eph[i].offset > elf_size ||
            eph[i].filesz > elf_size - eph[i].offset) {
            launch_set_err(errbuf, errlen, "ee_core ELF segment %u exceeds file bounds", (unsigned int)i);
            return -1;
        }
        if (eph[i].vaddr < RP_EECORE_MIN_ADDR ||
            eph[i].memsz > RP_EECORE_MAX_ADDR - RP_EECORE_MIN_ADDR ||
            eph[i].vaddr > RP_EECORE_MAX_ADDR - eph[i].memsz) {
            launch_set_err(
                errbuf, errlen,
                "ee_core ELF segment %u (0x%08lx + 0x%lx) outside 0x00088000..0x00097000",
                (unsigned int)i, (unsigned long)eph[i].vaddr, (unsigned long)eph[i].memsz);
            return -1;
        }
    }

    if (!has_load || eh->entry < RP_EECORE_MIN_ADDR || eh->entry >= RP_EECORE_MAX_ADDR) {
        launch_set_err(errbuf, errlen, "ee_core ELF entry point 0x%08lx invalid", (unsigned long)eh->entry);
        return -1;
    }

    *out_entry = eh->entry;
    return 0;
}

static void rp_copy_eecore_elf(const void *elf_buf)
{
    const rp_elf_ehdr_t *eh = (const rp_elf_ehdr_t *)elf_buf;
    const rp_elf_phdr_t *eph = (const rp_elf_phdr_t *)((const uint8_t *)elf_buf + eh->phoff);
    u16 i;

    for (i = 0u; i < eh->phnum; i++) {
        uint8_t *dst;
        if (eph[i].type != RP_ELF_PT_LOAD)
            continue;
        dst = (uint8_t *)(uintptr_t)eph[i].vaddr;
        if (eph[i].filesz > 0u)
            memcpy(dst, (const uint8_t *)elf_buf + eph[i].offset, eph[i].filesz);
        if (eph[i].memsz > eph[i].filesz)
            memset(dst + eph[i].filesz, 0, eph[i].memsz - eph[i].filesz);
    }
}

static unsigned int rp_calc_mod_storage_size(const rp_irxptr_t *entries, int count)
{
    unsigned int total = (unsigned int)((sizeof(rp_irxtab_t) + sizeof(rp_irxptr_t) * (size_t)count + 0xFu) & ~0xFu);
    int i;

    for (i = 0; i < count; i++) {
        unsigned int sz = RP_GET_OPL_MOD_SIZE(entries[i].info);
        if (sz > 0u)
            total += (sz + 0xFu) & ~0xFu;
    }
    return (total + 0x3Fu) & ~0x3Fu;
}

static int rp_resolve_mcemu_blob(
    const retroplore_opts_t *opts,
    const char *mcemu_filename,
    const void *mcemu_fallback,
    unsigned int mcemu_fallback_size,
    rp_blob_t *out_blob,
    char *errbuf,
    size_t errlen)
{
    if (!opts || (opts->mc0[0] == '\0' && opts->mc1[0] == '\0')) {
        out_blob->ptr = NULL;
        out_blob->size = 0u;
        out_blob->owned = 0;
        return 0;
    }

    return rp_resolve_blob(
        opts->coredir,
        mcemu_filename,
        mcemu_fallback,
        mcemu_fallback_size,
        out_blob,
        errbuf,
        errlen);
}

static void rp_patch_mcemu_blob(
    const retroplore_opts_t *opts,
    rp_blob_t *mcemu_blob,
    void **out_mcemu_rw,
    unsigned int *out_mcemu_size)
{
    void *rw;
    int active_slots = 0;

    *out_mcemu_rw = NULL;
    *out_mcemu_size = 0u;

    if (!mcemu_blob || !mcemu_blob->ptr || mcemu_blob->size == 0u)
        return;

    rw = malloc(mcemu_blob->size);
    if (!rw) {
        printf("warning: out of memory allocating mcemu buffer (%u bytes); skipping VMC\n",
               mcemu_blob->size);
        rp_blob_free(mcemu_blob);
        return;
    }

    memcpy(rw, mcemu_blob->ptr, mcemu_blob->size);
    if (retroplore_resolve_vmc(opts, rw, mcemu_blob->size, &active_slots) != 0) {
        printf("warning: failed to patch mcemu IRX; skipping VMC\n");
        free(rw);
        rp_blob_free(mcemu_blob);
        return;
    }

    if (active_slots == 0) {
        free(rw);
        rp_blob_free(mcemu_blob);
        return;
    }

    *out_mcemu_rw = rw;
    *out_mcemu_size = mcemu_blob->size;
    rp_blob_free(mcemu_blob);
}

static void rp_pack_mod_storage(void *mod_storage, const rp_irxptr_t *entries, int count)
{
    rp_irxtab_t *irxtable = (rp_irxtab_t *)mod_storage;
    rp_irxptr_t *irxptr_tab = (rp_irxptr_t *)((uint8_t *)irxtable + sizeof(rp_irxtab_t));
    uint8_t *irxptr;
    int i;

    for (i = 0; i < count; i++)
        irxptr_tab[i] = entries[i];

    irxtable->modules = irxptr_tab;
    irxtable->count = count;

    irxptr = (uint8_t *)((((uintptr_t)irxptr_tab + sizeof(rp_irxptr_t) * (size_t)count) + 0xFu) & ~0xFu);
    for (i = 0; i < count; i++) {
        unsigned int cur_size = RP_GET_OPL_MOD_SIZE(irxptr_tab[i].info);
        if (cur_size > 0u) {
            memcpy(irxptr, irxptr_tab[i].ptr, cur_size);
            irxptr_tab[i].ptr = irxptr;
            irxptr += (cur_size + 0xFu) & ~0xFu;
        } else {
            irxptr_tab[i].ptr = NULL;
        }
    }
}

static inline int rp_extract_bare_game_id(const char *elf, char *out, size_t cap)
{
    const char *p = elf;
    const char *base;
    size_t len;
    size_t i;

    if (!elf || elf[0] == '\0' || cap < 12u)
        return -1;

    if ((p[0] == 'c' || p[0] == 'C') && (p[1] == 'd' || p[1] == 'D') &&
        (p[2] == 'r' || p[2] == 'R') && (p[3] == 'o' || p[3] == 'O') &&
        (p[4] == 'm' || p[4] == 'M') && p[5] == '0' && p[6] == ':') {
        p += 7;
        while (*p == '\\' || *p == '/')
            p++;
    }

    len = strlen(p);
    if (len >= 2u && p[len - 2u] == ';' && p[len - 1u] == '1')
        len -= 2u;
    if (len == 0u)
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

#endif /* RETROPLORE_LAUNCH_COMMON_H */
