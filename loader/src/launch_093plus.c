#define NEWLIB_PORT_AWARE

#include "launch.h"
#include "launch_common.h"
#include "argv_fmt.h"

#include <fileXio_rpc.h>
#include <kernel.h>
#include <loadfile.h>
#include <sifrpc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* OPL 0.9.3+ (3dca735ec) module IDs (cores/093plus/ee_core/include/modules.h). */
enum {
    MOD093P_ID_UDNL = 1,
    MOD093P_ID_IOPRP,
    MOD093P_ID_IMGDRV,
    MOD093P_ID_RESETSPU,
    MOD093P_ID_USBD,
    MOD093P_ID_SMSTCPIP,
    MOD093P_ID_SMAP,
    MOD093P_ID_SMBINIT,
    MOD093P_ID_MCEMU,
    MOD093P_ID_PADEMU,
    MOD093P_ID_UDPTTY,
    MOD093P_ID_IOPTRAP,
    MOD093P_ID_DRVTIF,
    MOD093P_ID_TIFINET,
    MOD093P_ID_IOP_PATCH
};

extern unsigned char eecore_093plus_irx[];
extern unsigned int size_eecore_093plus_irx;
extern unsigned char usb_cdvdman_093plus_irx[];
extern unsigned int size_usb_cdvdman_093plus_irx;
extern unsigned char bdm_cdvdman_093plus_irx[];
extern unsigned int size_bdm_cdvdman_093plus_irx;
extern unsigned char hdd_cdvdman_093plus_irx[];
extern unsigned int size_hdd_cdvdman_093plus_irx;
extern unsigned char hdd_hdpro_cdvdman_093plus_irx[];
extern unsigned int size_hdd_hdpro_cdvdman_093plus_irx;
extern unsigned char smb_cdvdman_093plus_irx[];
extern unsigned int size_smb_cdvdman_093plus_irx;
extern unsigned char cdvdfsv_093plus_irx[];
extern unsigned int size_cdvdfsv_093plus_irx;
extern unsigned char udnl_093plus_irx[];
extern unsigned int size_udnl_093plus_irx;
extern unsigned char imgdrv_093plus_irx[];
extern unsigned int size_imgdrv_093plus_irx;
extern unsigned char eesync_093plus_irx[];
extern unsigned int size_eesync_093plus_irx;
extern unsigned char resetspu_093plus_irx[];
extern unsigned int size_resetspu_093plus_irx;
extern unsigned char cleareffects_093plus_irx[];
extern unsigned int size_cleareffects_093plus_irx;
extern unsigned char apemodpatch_093plus_irx[];
extern unsigned int size_apemodpatch_093plus_irx;
extern unsigned char f2techioppatch_093plus_irx[];
extern unsigned int size_f2techioppatch_093plus_irx;
extern unsigned char iremsndpatch_093plus_irx[];
extern unsigned int size_iremsndpatch_093plus_irx;
extern unsigned char smstcpip_093plus_irx[];
extern unsigned int size_smstcpip_093plus_irx;
extern unsigned char smap_ingame_093plus_irx[];
extern unsigned int size_smap_ingame_093plus_irx;
extern unsigned char smbinit_093plus_irx[];
extern unsigned int size_smbinit_093plus_irx;
extern unsigned char usb_mcemu_093plus_irx[];
extern unsigned int size_usb_mcemu_093plus_irx;
extern unsigned char hdd_mcemu_093plus_irx[];
extern unsigned int size_hdd_mcemu_093plus_irx;
extern unsigned char smb_mcemu_093plus_irx[];
extern unsigned int size_smb_mcemu_093plus_irx;
extern unsigned char usbd_irx[];
extern unsigned int size_usbd_irx;

extern unsigned char IOPRP_img[];
extern unsigned int size_IOPRP_img;

typedef struct {
    const char *game_id;
    const char *filename;
    const void *fallback;
    unsigned int *fallback_size;
} iop_patch_entry_t;

static const iop_patch_entry_t g_iop_patch_list[] = {
    {"SLUS_205.61", "iremsndpatch.irx", iremsndpatch_093plus_irx, &size_iremsndpatch_093plus_irx},
    {"SLES_513.01", "iremsndpatch.irx", iremsndpatch_093plus_irx, &size_iremsndpatch_093plus_irx},
    {"SLPS_251.13", "iremsndpatch.irx", iremsndpatch_093plus_irx, &size_iremsndpatch_093plus_irx},
    {"SLES_535.08", "apemodpatch.irx", apemodpatch_093plus_irx, &size_apemodpatch_093plus_irx},
    {"SLUS_204.13", "f2techioppatch.irx", f2techioppatch_093plus_irx, &size_f2techioppatch_093plus_irx},
    {"SLES_504.46", "f2techioppatch.irx", f2techioppatch_093plus_irx, &size_f2techioppatch_093plus_irx},
    {"SLES_506.08", "f2techioppatch.irx", f2techioppatch_093plus_irx, &size_f2techioppatch_093plus_irx},
    {NULL, NULL, NULL, NULL}
};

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

static const iop_patch_entry_t *find_iop_patch(const char *game_id)
{
    int i;

    for (i = 0; g_iop_patch_list[i].game_id != NULL; i++) {
        if (ascii_strcasecmp(g_iop_patch_list[i].game_id, game_id) == 0)
            return &g_iop_patch_list[i];
    }
    return NULL;
}

static unsigned int get_mod_storage_addr(const char *game_id, uint32_t compat_mask)
{
    if (compat_mask & RETROPLORE_COMPAT_MODE_7)
        return RP_MOD_STORAGE_HI;
    if (ascii_strcasecmp(game_id, "SLUS_209.77") == 0 || ascii_strcasecmp(game_id, "SLPM_656.32") == 0)
        return 0x01FC7000u;
    return RP_MOD_STORAGE;
}

/* Kernel patchers verbatim from Open-PS2-Loader 3dca735ec:src/system.c.
 * Probe read-only before cleareffects/low-RAM wipe so unsupported kernels
 * or oversized argv fail cleanly before mutating memory.
 */
static u32 *findLoadExecPS2(void)
{
    static const unsigned int initEELOADCopyPattern[] = {
        0x8FA30010u,
        0x0240302Du,
        0x8FA50014u,
        0x8C67000Cu,
        0x18E00009u
    };
    u32 *p;

    for (p = (u32 *)0x80001000u; p + 5 <= (u32 *)0x80030000u; p++) {
        if (memcmp(p, initEELOADCopyPattern, sizeof(initEELOADCopyPattern)) == 0)
            return p;
    }
    return NULL;
}

static u32 *findInitializeUserMemory(void)
{
    u32 *p;

    for (p = (u32 *)0x80001000u; p + 3 <= (u32 *)0x80030000u; p++) {
        if (p[0] == 0x3C040008u && (p[1] & 0xFC000000u) == 0x0C000000u && p[2] == 0x34842000u)
            return p;
    }
    return NULL;
}

static int probeKernel(void **eeloadCopy, void **initUserMemory)
{
    DI();
    ee_kmode_enter();

    *eeloadCopy = (void *)findLoadExecPS2();
    *initUserMemory = (void *)findInitializeUserMemory();

    ee_kmode_exit();
    EI();

    return (*eeloadCopy != NULL && *initUserMemory != NULL) ? 0 : -1;
}

static void patchKernel(void *eeloadCopy, void *new_eeload, void *initUserMemory, void *modStorageEnd)
{
    u32 *p_eeload = (u32 *)eeloadCopy;
    u32 *p_usermem = (u32 *)initUserMemory;

    DI();
    ee_kmode_enter();

    p_eeload[1] = 0x3C120000u | (u16)((u32)(uintptr_t)new_eeload >> 16);
    p_eeload[2] = 0x36520000u | (u16)((u32)(uintptr_t)new_eeload & 0xFFFFu);
    p_eeload[3] = 0x24070000u;

    p_usermem[0] = 0x3C040000u | ((u32)(uintptr_t)modStorageEnd >> 16);
    p_usermem[2] = 0x34840000u | ((u32)(uintptr_t)modStorageEnd & 0xFFFFu);

    ee_kmode_exit();
    EI();
}

int retroplore_launch_093plus(
    const retroplore_opts_t *opts,
    const void *cdvdman_settings,
    size_t settings_size,
    const void *mcemu_irx,
    unsigned int mcemu_size,
    const retroplore_external_driver_t *driver,
    char *errbuf,
    size_t errlen)
{
    const char *cdvdman_name;
    const void *cdvdman_fb;
    unsigned int cdvdman_fb_sz;
    const char *mcemu_name;
    const void *mcemu_fb;
    unsigned int mcemu_fb_sz;
    char game_id[16];
    const iop_patch_entry_t *patch_ent;
    rp_blob_t eecore = {NULL, 0u, 0};
    rp_blob_t udnl = {NULL, 0u, 0};
    rp_blob_t imgdrv = {NULL, 0u, 0};
    rp_blob_t resetspu = {NULL, 0u, 0};
    rp_blob_t cleareffects = {NULL, 0u, 0};
    rp_blob_t usbd = {NULL, 0u, 0};
    rp_blob_t smap = {NULL, 0u, 0};
    rp_blob_t smstcpip = {NULL, 0u, 0};
    rp_blob_t smbinit = {NULL, 0u, 0};
    rp_blob_t iop_patch = {NULL, 0u, 0};
    rp_blob_t mcemu_blob = {NULL, 0u, 0};
    void *mcemu_rw = NULL;
    unsigned int mcemu_rw_sz = 0u;
    void *patched_ioprp = NULL;
    unsigned int patched_ioprp_sz = 0u;
    rp_irxptr_t entries[12];
    int modcount = 0;
    u32 eecore_entry = 0u;
    unsigned int mod_start;
    unsigned int mod_size;
    unsigned int mod_end;
    unsigned int mem_limit;
    void *eeload_copy = NULL;
    void *init_user_mem = NULL;
    char *argv[8];
    char argv_pool[RETROPLORE_EXECPS2_ARGS_MAX];
    int argc;
    int mod_res = 0;

    if (!opts || !cdvdman_settings || settings_size == 0u) {
        launch_set_err(errbuf, errlen, "invalid launch_093plus arguments");
        return -1;
    }

    if (opts->compat_mask & RETROPLORE_COMPAT_MODE_8)
        printf("warning: compat mode 8 (Hide DEV9) is ignored on -core=093plus\n");

    if (rp_extract_bare_game_id(opts->elf, game_id, sizeof(game_id)) != 0) {
        launch_set_err(errbuf, errlen, "invalid startup ELF '%s'", opts->elf);
        return -1;
    }

    if (opts->bsd == BSD_USB) {
        cdvdman_name = "usb_cdvdman.irx";
        cdvdman_fb = usb_cdvdman_093plus_irx;
        cdvdman_fb_sz = size_usb_cdvdman_093plus_irx;
        mcemu_name = "usb_mcemu.irx";
        mcemu_fb = usb_mcemu_093plus_irx;
        mcemu_fb_sz = size_usb_mcemu_093plus_irx;
    } else if (opts->bsd == BSD_ATA) {
        if (opts->hdpro) {
            cdvdman_name = "hdd_hdpro_cdvdman.irx";
            cdvdman_fb = hdd_hdpro_cdvdman_093plus_irx;
            cdvdman_fb_sz = size_hdd_hdpro_cdvdman_093plus_irx;
        } else {
            cdvdman_name = "hdd_cdvdman.irx";
            cdvdman_fb = hdd_cdvdman_093plus_irx;
            cdvdman_fb_sz = size_hdd_cdvdman_093plus_irx;
        }
        mcemu_name = "hdd_mcemu.irx";
        mcemu_fb = hdd_mcemu_093plus_irx;
        mcemu_fb_sz = size_hdd_mcemu_093plus_irx;
    } else if (opts->bsd == BSD_MX4SIO) {
        if (!driver || !driver->data || driver->size == 0u) {
            launch_set_err(errbuf, errlen, "no staged MX4SIO IRX for launch_093plus");
            return -1;
        }
        cdvdman_name = "bdm_cdvdman.irx";
        cdvdman_fb = bdm_cdvdman_093plus_irx;
        cdvdman_fb_sz = size_bdm_cdvdman_093plus_irx;
        mcemu_name = NULL;
        mcemu_fb = NULL;
        mcemu_fb_sz = 0;
    } else if (opts->bsd == BSD_SMB) {
        cdvdman_name = "smb_cdvdman.irx";
        cdvdman_fb = smb_cdvdman_093plus_irx;
        cdvdman_fb_sz = size_smb_cdvdman_093plus_irx;
        mcemu_name = "smb_mcemu.irx";
        mcemu_fb = smb_mcemu_093plus_irx;
        mcemu_fb_sz = size_smb_mcemu_093plus_irx;
    } else {
        launch_set_err(errbuf, errlen, "unsupported backend for launch_093plus");
        return -1;
    }

    if (rp_resolve_blob(opts->coredir, "ee_core.elf", eecore_093plus_irx, size_eecore_093plus_irx, &eecore, errbuf, errlen) != 0)
        goto fail;
    if (rp_validate_eecore_elf(eecore.ptr, eecore.size, &eecore_entry, errbuf, errlen) != 0)
        goto fail;

    if (rp_resolve_and_patch_cdvdman_and_ioprp(
            opts,
            cdvdman_name, cdvdman_fb, cdvdman_fb_sz,
            cdvdfsv_093plus_irx, size_cdvdfsv_093plus_irx,
            eesync_093plus_irx, size_eesync_093plus_irx,
            IOPRP_img, size_IOPRP_img,
            cdvdman_settings, settings_size,
            &patched_ioprp, &patched_ioprp_sz,
            errbuf, errlen) != 0) {
        goto fail;
    }

    if (rp_resolve_blob(opts->coredir, "udnl.irx", udnl_093plus_irx, size_udnl_093plus_irx, &udnl, errbuf, errlen) != 0 ||
        rp_resolve_blob(opts->coredir, "imgdrv.irx", imgdrv_093plus_irx, size_imgdrv_093plus_irx, &imgdrv, errbuf, errlen) != 0 ||
        rp_resolve_blob(opts->coredir, "resetspu.irx", resetspu_093plus_irx, size_resetspu_093plus_irx, &resetspu, errbuf, errlen) != 0 ||
        rp_resolve_blob(opts->coredir, "cleareffects.irx", cleareffects_093plus_irx, size_cleareffects_093plus_irx, &cleareffects, errbuf, errlen) != 0) {
        goto fail;
    }

    entries[modcount].info = udnl.size | RP_SET_OPL_MOD_ID(MOD093P_ID_UDNL);
    entries[modcount++].ptr = udnl.ptr;
    entries[modcount].info = patched_ioprp_sz | RP_SET_OPL_MOD_ID(MOD093P_ID_IOPRP);
    entries[modcount++].ptr = patched_ioprp;
    entries[modcount].info = imgdrv.size | RP_SET_OPL_MOD_ID(MOD093P_ID_IMGDRV);
    entries[modcount++].ptr = imgdrv.ptr;
    entries[modcount].info = resetspu.size | RP_SET_OPL_MOD_ID(MOD093P_ID_RESETSPU);
    entries[modcount++].ptr = resetspu.ptr;

    if (opts->bsd == BSD_USB) {
        if (rp_resolve_blob(opts->coredir, "usbd.irx", usbd_irx, size_usbd_irx, &usbd, errbuf, errlen) != 0)
            goto fail;
        entries[modcount].info = usbd.size | RP_SET_OPL_MOD_ID(MOD093P_ID_USBD);
        entries[modcount++].ptr = usbd.ptr;
    } else if (opts->bsd == BSD_MX4SIO) {
        entries[modcount].info = driver->size | RP_SET_OPL_MOD_ID(RETROPLORE_MODULE_ID_BDM_TRANSPORT);
        entries[modcount++].ptr = driver->data;
    } else if (opts->bsd == BSD_SMB) {
        if (rp_resolve_blob(opts->coredir, "smap_ingame.irx", smap_ingame_093plus_irx, size_smap_ingame_093plus_irx, &smap, errbuf, errlen) != 0 ||
            rp_resolve_blob(opts->coredir, "SMSTCPIP.irx", smstcpip_093plus_irx, size_smstcpip_093plus_irx, &smstcpip, errbuf, errlen) != 0 ||
            rp_resolve_blob(opts->coredir, "smbinit.irx", smbinit_093plus_irx, size_smbinit_093plus_irx, &smbinit, errbuf, errlen) != 0) {
            goto fail;
        }
        entries[modcount].info = smap.size | RP_SET_OPL_MOD_ID(MOD093P_ID_SMAP);
        entries[modcount++].ptr = smap.ptr;
        entries[modcount].info = smstcpip.size | RP_SET_OPL_MOD_ID(MOD093P_ID_SMSTCPIP);
        entries[modcount++].ptr = smstcpip.ptr;
        entries[modcount].info = smbinit.size | RP_SET_OPL_MOD_ID(MOD093P_ID_SMBINIT);
        entries[modcount++].ptr = smbinit.ptr;
    }

    patch_ent = find_iop_patch(game_id);
    if (patch_ent) {
        if (rp_resolve_blob(opts->coredir, patch_ent->filename, patch_ent->fallback, *patch_ent->fallback_size, &iop_patch, errbuf, errlen) != 0)
            goto fail;
        entries[modcount].info = iop_patch.size | RP_SET_OPL_MOD_ID(MOD093P_ID_IOP_PATCH);
        entries[modcount++].ptr = iop_patch.ptr;
    }

    if (mcemu_name && (!mcemu_irx || mcemu_size == 0u)) {
        if (rp_resolve_mcemu_blob(opts, mcemu_name, mcemu_fb, mcemu_fb_sz, &mcemu_blob, errbuf, errlen) != 0)
            goto fail;
    }

    retroplore_coredir_shutdown();

    if (mcemu_irx && mcemu_size > 0u) {
        entries[modcount].info = mcemu_size | RP_SET_OPL_MOD_ID(MOD093P_ID_MCEMU);
        entries[modcount++].ptr = (void *)mcemu_irx;
    } else if (mcemu_blob.ptr && mcemu_blob.size > 0u) {
        rp_patch_mcemu_blob(opts, &mcemu_blob, &mcemu_rw, &mcemu_rw_sz);
        if (mcemu_rw && mcemu_rw_sz > 0u) {
            entries[modcount].info = mcemu_rw_sz | RP_SET_OPL_MOD_ID(MOD093P_ID_MCEMU);
            entries[modcount++].ptr = mcemu_rw;
        }
    }

    mod_start = get_mod_storage_addr(game_id, opts->compat_mask);
    if (mod_start >= RP_MOD_STORAGE_HI) {
        unsigned int mem_sz = (unsigned int)GetMemorySize();
        mem_limit = (mem_sz > 0x4000u) ? (mem_sz - 0x4000u) : 0u;
    } else {
        mem_limit = RP_LOW_MEM_LIMIT;
    }
    mod_size = rp_calc_mod_storage_size(entries, modcount);
    mod_end = mod_start + mod_size;
    if (mod_end < mod_start || mod_end > mem_limit) {
        launch_set_err(errbuf, errlen, "093plus module storage (0x%08x..0x%08x) exceeds limit 0x%08x", mod_start, mod_end, mem_limit);
        goto fail;
    }

    if (probeKernel(&eeload_copy, &init_user_mem) != 0) {
        launch_set_err(errbuf, errlen, "unsupported EE kernel (LoadExecPS2/InitializeUserMemory not found)");
        goto fail;
    }

    argc = retroplore_format_093plus_argv(
        opts,
        (unsigned int)(uintptr_t)eeload_copy,
        (unsigned int)(uintptr_t)init_user_mem,
        mod_start,
        mod_end,
        argv,
        argv_pool,
        sizeof(argv_pool));
    if (argc < 0) {
        launch_set_err(errbuf, errlen, "failed to format 093plus ee_core argv (exceeds 256-byte ExecPS2 limit or invalid opts)");
        goto fail;
    }

    /* Run cleareffects on IOP before wiping/teardown, matching 3dca735ec. */
    SifExecModuleBuffer(cleareffects.ptr, cleareffects.size, 0, NULL, &mod_res);

    /* Wipe low user memory (0x00084000-0x00100000) before placing ee_core & ModuleStorage. */
    memset((void *)0x00084000u, 0, 0x00100000u - 0x00084000u);

    rp_pack_mod_storage((void *)(uintptr_t)mod_start, entries, modcount);
    rp_copy_eecore_elf(eecore.ptr);

    patchKernel(eeload_copy, (void *)(uintptr_t)eecore_entry, init_user_mem, (void *)(uintptr_t)mod_end);

    free(mcemu_rw);
    rp_blob_free(&mcemu_blob);
    free(patched_ioprp);
    rp_blob_free(&iop_patch);
    rp_blob_free(&smbinit);
    rp_blob_free(&smstcpip);
    rp_blob_free(&smap);
    rp_blob_free(&usbd);
    rp_blob_free(&cleareffects);
    rp_blob_free(&resetspu);
    rp_blob_free(&imgdrv);
    rp_blob_free(&udnl);
    rp_blob_free(&eecore);

    fileXioExit();
    SifExitRpc();

    FlushCache(0);
    FlushCache(2);

    ExecPS2((void *)(uintptr_t)eecore_entry, NULL, argc, argv);
    launch_set_err(errbuf, errlen, "ExecPS2 returned unexpectedly");
    return -1;

fail:
    free(mcemu_rw);
    rp_blob_free(&mcemu_blob);
    free(patched_ioprp);
    rp_blob_free(&iop_patch);
    rp_blob_free(&smbinit);
    rp_blob_free(&smstcpip);
    rp_blob_free(&smap);
    rp_blob_free(&usbd);
    rp_blob_free(&cleareffects);
    rp_blob_free(&resetspu);
    rp_blob_free(&imgdrv);
    rp_blob_free(&udnl);
    rp_blob_free(&eecore);
    return -1;
}
