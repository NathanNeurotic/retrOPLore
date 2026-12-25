#define NEWLIB_PORT_AWARE

#include "launch.h"
#include "launch_common.h"
#include "argv_fmt.h"

#include <fileXio_rpc.h>
#include <kernel.h>
#include <sifrpc.h>

#include <stdio.h>
#include <stdlib.h>

/* OPL 0.9.3 module IDs (cores/093/ee_core/include/modules.h). */
enum {
    MOD093_ID_UDNL = 1,
    MOD093_ID_IOPRP,
    MOD093_ID_IMGDRV,
    MOD093_ID_USBD,
    MOD093_ID_SMSTCPIP,
    MOD093_ID_SMAP,
    MOD093_ID_SMBINIT,
    MOD093_ID_MCEMU
};

extern unsigned char eecore_093_irx[];
extern unsigned int size_eecore_093_irx;
extern unsigned char usb_cdvdman_093_irx[];
extern unsigned int size_usb_cdvdman_093_irx;
extern unsigned char bdm_cdvdman_093_irx[];
extern unsigned int size_bdm_cdvdman_093_irx;
extern unsigned char hdd_cdvdman_093_irx[];
extern unsigned int size_hdd_cdvdman_093_irx;
extern unsigned char hdd_hdpro_cdvdman_093_irx[];
extern unsigned int size_hdd_hdpro_cdvdman_093_irx;
extern unsigned char smb_cdvdman_093_irx[];
extern unsigned int size_smb_cdvdman_093_irx;
extern unsigned char cdvdfsv_093_irx[];
extern unsigned int size_cdvdfsv_093_irx;
extern unsigned char udnl_093_irx[];
extern unsigned int size_udnl_093_irx;
extern unsigned char imgdrv_093_irx[];
extern unsigned int size_imgdrv_093_irx;
extern unsigned char eesync_093_irx[];
extern unsigned int size_eesync_093_irx;
extern unsigned char smstcpip_093_irx[];
extern unsigned int size_smstcpip_093_irx;
extern unsigned char smap_ingame_093_irx[];
extern unsigned int size_smap_ingame_093_irx;
extern unsigned char smbinit_093_irx[];
extern unsigned int size_smbinit_093_irx;
extern unsigned char usb_mcemu_093_irx[];
extern unsigned int size_usb_mcemu_093_irx;
extern unsigned char hdd_mcemu_093_irx[];
extern unsigned int size_hdd_mcemu_093_irx;
extern unsigned char smb_mcemu_093_irx[];
extern unsigned int size_smb_mcemu_093_irx;
extern unsigned char usbd_irx[];
extern unsigned int size_usbd_irx;

extern unsigned char IOPRP_img[];
extern unsigned int size_IOPRP_img;

int retroplore_launch_093(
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
    rp_blob_t eecore = {NULL, 0u, 0};
    rp_blob_t udnl = {NULL, 0u, 0};
    rp_blob_t imgdrv = {NULL, 0u, 0};
    rp_blob_t usbd = {NULL, 0u, 0};
    rp_blob_t smap = {NULL, 0u, 0};
    rp_blob_t smstcpip = {NULL, 0u, 0};
    rp_blob_t smbinit = {NULL, 0u, 0};
    rp_blob_t mcemu_blob = {NULL, 0u, 0};
    void *mcemu_rw = NULL;
    unsigned int mcemu_rw_sz = 0u;
    void *patched_ioprp = NULL;
    unsigned int patched_ioprp_sz = 0u;
    rp_irxptr_t entries[10];
    int modcount = 0;
    u32 eecore_entry = 0u;
    unsigned int mod_start;
    unsigned int mod_size;
    unsigned int mod_end;
    unsigned int mem_limit;
    char *argv[6];
    char argv_pool[RETROPLORE_EXECPS2_ARGS_MAX];
    int argc;

    if (!opts || !cdvdman_settings || settings_size == 0u) {
        launch_set_err(errbuf, errlen, "invalid launch_093 arguments");
        return -1;
    }

    if (opts->logo)
        printf("warning: -logo is not supported on -core=093; ignoring\n");
    if (opts->gsm_enabled && opts->gsm_count == 11)
        printf("warning: -gsm= extended fields 9..11 ignored on -core=093\n");

    if (opts->bsd == BSD_USB) {
        cdvdman_name = "usb_cdvdman.irx";
        cdvdman_fb = usb_cdvdman_093_irx;
        cdvdman_fb_sz = size_usb_cdvdman_093_irx;
        mcemu_name = "usb_mcemu.irx";
        mcemu_fb = usb_mcemu_093_irx;
        mcemu_fb_sz = size_usb_mcemu_093_irx;
    } else if (opts->bsd == BSD_ATA) {
        if (opts->hdpro) {
            cdvdman_name = "hdd_hdpro_cdvdman.irx";
            cdvdman_fb = hdd_hdpro_cdvdman_093_irx;
            cdvdman_fb_sz = size_hdd_hdpro_cdvdman_093_irx;
        } else {
            cdvdman_name = "hdd_cdvdman.irx";
            cdvdman_fb = hdd_cdvdman_093_irx;
            cdvdman_fb_sz = size_hdd_cdvdman_093_irx;
        }
        mcemu_name = "hdd_mcemu.irx";
        mcemu_fb = hdd_mcemu_093_irx;
        mcemu_fb_sz = size_hdd_mcemu_093_irx;
    } else if (opts->bsd == BSD_MX4SIO) {
        if (!driver || !driver->data || driver->size == 0u) {
            launch_set_err(errbuf, errlen, "no staged MX4SIO IRX for launch_093");
            return -1;
        }
        cdvdman_name = "bdm_cdvdman.irx";
        cdvdman_fb = bdm_cdvdman_093_irx;
        cdvdman_fb_sz = size_bdm_cdvdman_093_irx;
        mcemu_name = NULL;
        mcemu_fb = NULL;
        mcemu_fb_sz = 0;
    } else if (opts->bsd == BSD_SMB) {
        cdvdman_name = "smb_cdvdman.irx";
        cdvdman_fb = smb_cdvdman_093_irx;
        cdvdman_fb_sz = size_smb_cdvdman_093_irx;
        mcemu_name = "smb_mcemu.irx";
        mcemu_fb = smb_mcemu_093_irx;
        mcemu_fb_sz = size_smb_mcemu_093_irx;
    } else {
        launch_set_err(errbuf, errlen, "unsupported backend for launch_093");
        return -1;
    }

    if (rp_resolve_blob(opts->coredir, "ee_core.elf", eecore_093_irx, size_eecore_093_irx, &eecore, errbuf, errlen) != 0)
        goto fail;
    if (rp_validate_eecore_elf(eecore.ptr, eecore.size, &eecore_entry, errbuf, errlen) != 0)
        goto fail;

    if (rp_resolve_and_patch_cdvdman_and_ioprp(
            opts,
            cdvdman_name, cdvdman_fb, cdvdman_fb_sz,
            cdvdfsv_093_irx, size_cdvdfsv_093_irx,
            eesync_093_irx, size_eesync_093_irx,
            IOPRP_img, size_IOPRP_img,
            cdvdman_settings, settings_size,
            &patched_ioprp, &patched_ioprp_sz,
            errbuf, errlen) != 0) {
        goto fail;
    }

    if (rp_resolve_blob(opts->coredir, "udnl.irx", udnl_093_irx, size_udnl_093_irx, &udnl, errbuf, errlen) != 0 ||
        rp_resolve_blob(opts->coredir, "imgdrv.irx", imgdrv_093_irx, size_imgdrv_093_irx, &imgdrv, errbuf, errlen) != 0) {
        goto fail;
    }

    entries[modcount].info = udnl.size | RP_SET_OPL_MOD_ID(MOD093_ID_UDNL);
    entries[modcount++].ptr = udnl.ptr;
    entries[modcount].info = patched_ioprp_sz | RP_SET_OPL_MOD_ID(MOD093_ID_IOPRP);
    entries[modcount++].ptr = patched_ioprp;
    entries[modcount].info = imgdrv.size | RP_SET_OPL_MOD_ID(MOD093_ID_IMGDRV);
    entries[modcount++].ptr = imgdrv.ptr;

    if (opts->bsd == BSD_USB) {
        if (rp_resolve_blob(opts->coredir, "usbd.irx", usbd_irx, size_usbd_irx, &usbd, errbuf, errlen) != 0)
            goto fail;
        entries[modcount].info = usbd.size | RP_SET_OPL_MOD_ID(MOD093_ID_USBD);
        entries[modcount++].ptr = usbd.ptr;
    } else if (opts->bsd == BSD_MX4SIO) {
        entries[modcount].info = driver->size | RP_SET_OPL_MOD_ID(RETROPLORE_MODULE_ID_BDM_TRANSPORT);
        entries[modcount++].ptr = driver->data;
    } else if (opts->bsd == BSD_SMB) {
        if (rp_resolve_blob(opts->coredir, "smap_ingame.irx", smap_ingame_093_irx, size_smap_ingame_093_irx, &smap, errbuf, errlen) != 0 ||
            rp_resolve_blob(opts->coredir, "SMSTCPIP.irx", smstcpip_093_irx, size_smstcpip_093_irx, &smstcpip, errbuf, errlen) != 0 ||
            rp_resolve_blob(opts->coredir, "smbinit.irx", smbinit_093_irx, size_smbinit_093_irx, &smbinit, errbuf, errlen) != 0) {
            goto fail;
        }
        entries[modcount].info = smap.size | RP_SET_OPL_MOD_ID(MOD093_ID_SMAP);
        entries[modcount++].ptr = smap.ptr;
        entries[modcount].info = smstcpip.size | RP_SET_OPL_MOD_ID(MOD093_ID_SMSTCPIP);
        entries[modcount++].ptr = smstcpip.ptr;
        entries[modcount].info = smbinit.size | RP_SET_OPL_MOD_ID(MOD093_ID_SMBINIT);
        entries[modcount++].ptr = smbinit.ptr;
    }

    if (mcemu_name && (!mcemu_irx || mcemu_size == 0u)) {
        if (rp_resolve_mcemu_blob(opts, mcemu_name, mcemu_fb, mcemu_fb_sz, &mcemu_blob, errbuf, errlen) != 0)
            goto fail;
    }

    retroplore_coredir_shutdown();

    if (mcemu_irx && mcemu_size > 0u) {
        entries[modcount].info = mcemu_size | RP_SET_OPL_MOD_ID(MOD093_ID_MCEMU);
        entries[modcount++].ptr = (void *)mcemu_irx;
    } else if (mcemu_blob.ptr && mcemu_blob.size > 0u) {
        rp_patch_mcemu_blob(opts, &mcemu_blob, &mcemu_rw, &mcemu_rw_sz);
        if (mcemu_rw && mcemu_rw_sz > 0u) {
            entries[modcount].info = mcemu_rw_sz | RP_SET_OPL_MOD_ID(MOD093_ID_MCEMU);
            entries[modcount++].ptr = mcemu_rw;
        }
    }

    if (opts->compat_mask & RETROPLORE_COMPAT_MODE_7) {
        unsigned int mem_sz = (unsigned int)GetMemorySize();
        mod_start = RP_MOD_STORAGE_HI;
        mem_limit = (mem_sz > 0x4000u) ? (mem_sz - 0x4000u) : 0u;
    } else {
        mod_start = RP_MOD_STORAGE;
        mem_limit = RP_LOW_MEM_LIMIT;
    }

    mod_size = rp_calc_mod_storage_size(entries, modcount);
    mod_end = mod_start + mod_size;
    if (mod_end < mod_start || mod_end > mem_limit) {
        launch_set_err(errbuf, errlen, "093 module storage (0x%08x..0x%08x) exceeds limit 0x%08x", mod_start, mod_end, mem_limit);
        goto fail;
    }

    argc = retroplore_format_093_argv(opts, mod_start, mod_end, argv, argv_pool, sizeof(argv_pool));
    if (argc < 0) {
        launch_set_err(errbuf, errlen, "failed to format 093 ee_core argv (exceeds 256-byte ExecPS2 limit or invalid opts)");
        goto fail;
    }

    /* Wipe low user memory (0x00082000-0x00100000) before placing ee_core & ModuleStorage. */
    memset((void *)0x00082000u, 0, 0x00100000u - 0x00082000u);

    rp_pack_mod_storage((void *)(uintptr_t)mod_start, entries, modcount);
    rp_copy_eecore_elf(eecore.ptr);

    free(mcemu_rw);
    rp_blob_free(&mcemu_blob);
    free(patched_ioprp);
    rp_blob_free(&smbinit);
    rp_blob_free(&smstcpip);
    rp_blob_free(&smap);
    rp_blob_free(&usbd);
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
    rp_blob_free(&smbinit);
    rp_blob_free(&smstcpip);
    rp_blob_free(&smap);
    rp_blob_free(&usbd);
    rp_blob_free(&imgdrv);
    rp_blob_free(&udnl);
    rp_blob_free(&eecore);
    return -1;
}
