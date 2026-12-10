#define NEWLIB_PORT_AWARE

#include "cli.h"
#include "coredir.h"
#include "launch.h"
#include "patch_settings.h"
#include "resolvers.h"

#include <delaythread.h>
#include <fileXio_rpc.h>
#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifrpc.h>
#include <slib.h>
#include <smod.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned char iomanx_irx[];
extern unsigned int size_iomanx_irx;
extern unsigned char filexio_irx[];
extern unsigned int size_filexio_irx;

static int has_dbc_flag(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        if (argv[i] && strcmp(argv[i], "-dbc") == 0)
            return 1;
    }
    return 0;
}

static int ensure_base_filexio(char *errbuf, size_t errlen)
{
    slib_exp_lib_t exp;
    smod_mod_info_t info;
    int mod_res = 0;
    int id;

    if (slib_get_exp_lib("iomanx", &exp) == 0) {
        id = SifExecModuleBuffer(iomanx_irx, size_iomanx_irx, 0, NULL, &mod_res);
        if (id < 0) {
            snprintf(errbuf, errlen, "failed to load iomanx IRX (%d)", id);
            return -1;
        }
    }

    if (smod_get_mod_by_name("IOX/File_Manager_Rpc", &info) == 0) {
        id = SifExecModuleBuffer(filexio_irx, size_filexio_irx, 0, NULL, &mod_res);
        if (id < 0) {
            snprintf(errbuf, errlen, "failed to load filexio IRX (%d)", id);
            return -1;
        }
    }

    if (fileXioInit() < 0) {
        snprintf(errbuf, errlen, "fileXioInit failed");
        return -1;
    }

    return 0;
}

int main(int argc, char **argv)
{
    retroplore_opts_t opts;
    union {
        struct cdvdman_settings_usb usb;
        struct cdvdman_settings_hdd hdd;
        struct cdvdman_settings_smb smb;
        struct cdvdman_settings_bdm bdm;
    } settings;
    retroplore_external_driver_t driver = {NULL, 0u};
    size_t settings_size = 0u;
    char errbuf[256];
    int dbc = has_dbc_flag(argc, argv);
    int sif_inited = 0;
    int filexio_inited = 0;
    int rc = 1;
    int i;

    errbuf[0] = '\0';

    if (retroplore_parse_cli(argc, argv, &opts, errbuf, sizeof(errbuf)) != 0)
        goto fail;

    dbc = opts.dbc;

    SifInitRpc(0);
    sif_inited = 1;

    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();

    if (ensure_base_filexio(errbuf, sizeof(errbuf)) != 0)
        goto fail;
    filexio_inited = 1;

    memset(&settings, 0, sizeof(settings));
    switch (opts.bsd) {
    case BSD_USB:
        if (retroplore_resolve_usb(&opts, &settings.usb, sizeof(settings.usb), errbuf, sizeof(errbuf)) != 0)
            goto fail;
        settings_size = sizeof(settings.usb);
        break;
    case BSD_ATA:
        if (retroplore_resolve_hdd(&opts, &settings.hdd, sizeof(settings.hdd), errbuf, sizeof(errbuf)) != 0)
            goto fail;
        settings_size = sizeof(settings.hdd);
        break;
    case BSD_SMB:
        if (retroplore_resolve_smb(&opts, &settings.smb, sizeof(settings.smb), errbuf, sizeof(errbuf)) != 0)
            goto fail;
        settings_size = sizeof(settings.smb);
        break;
    case BSD_MX4SIO:
        if (retroplore_resolve_mx4sio(&opts, &settings.bdm, &driver, errbuf, sizeof(errbuf)) != 0)
            goto fail;
        settings_size = sizeof(settings.bdm);
        break;
    default:
        snprintf(errbuf, sizeof(errbuf), "unsupported -bsd= backend");
        goto fail;
    }

    if (retroplore_coredir_init(&opts, errbuf, sizeof(errbuf)) != 0)
        goto fail;

    if (opts.core == CORE_093) {
        retroplore_launch_093(&opts, &settings, settings_size, NULL, 0u, &driver, errbuf, sizeof(errbuf));
    } else {
        retroplore_launch_093plus(&opts, &settings, settings_size, NULL, 0u, &driver, errbuf, sizeof(errbuf));
    }

fail:
    free(driver.data);
    printf("retrOPLore: error: %s\n", errbuf[0] != '\0' ? errbuf : "unknown error");
    printf("[ps2rig] exit=%d\n", rc);
    fflush(stdout);

    if (dbc) {
        *((volatile u32 *)0x120000E0u) = 0x0000FFu;
        for (i = 0; i < 15; i++)
            DelayThread(100000);
    }

    retroplore_coredir_shutdown();
    if (filexio_inited)
        fileXioExit();
    if (sif_inited)
        SifExitRpc();

    return rc;
}
