#include <types.h>

#include "cdvd_config.h"
#include "bdm_settings.h"
#include "device.h"
#include "smsutils.h"

#include <bdm.h>
#include <intrman.h>
#include <loadcore.h>
#include <sysclib.h>
#include <thbase.h>
#include <thsemap.h>

#define DISC_SECTOR_BYTES (RETROPLORE_BDM_SECTOR_SIZE * RETROPLORE_BDM_SECTORS_PER_DISC_SECTOR)
#define MAX_READ_SECTORS 32u

extern struct cdvdman_settings_bdm cdvdman_settings;
extern struct irx_export_table _exp_bdm;

static struct block_device *volatile disc_device;
static int disc_removed;
static int read_lock = -1;

/* The transport imports these two entry points from the in-game CDVDMAN. */
void bdm_connect_bd(struct block_device *bd)
{
    u64 image_end = (u64)cdvdman_settings.first_lba +
                    (u64)cdvdman_settings.disc_sectors * RETROPLORE_BDM_SECTORS_PER_DISC_SECTOR;
    int interrupt_state;

    if (!bd || !bd->name || !bd->read || bd->parNr != 0 || bd->sectorOffset != 0 ||
        bd->devNr != cdvdman_settings.device_id || bd->sectorSize != RETROPLORE_BDM_SECTOR_SIZE ||
        bd->sectorCount < image_end || strncmp(bd->name, cdvdman_settings.driver, sizeof(cdvdman_settings.driver)) != 0)
        return;

    /* MX4SIO calls BDM while holding SIO2. The read semaphore must stay out of the callbacks. */
    CpuSuspendIntr(&interrupt_state);
    if (!disc_removed && !disc_device)
        disc_device = bd;
    CpuResumeIntr(interrupt_state);
}

void bdm_disconnect_bd(struct block_device *bd)
{
    int interrupt_state;

    CpuSuspendIntr(&interrupt_state);
    if (bd && disc_device == bd) {
        disc_device = NULL;
        /* Only the card whose ISO was resolved by the loader may supply sectors. */
        disc_removed = 1;
    }
    CpuResumeIntr(interrupt_state);
}

void DeviceInit(void)
{
    iop_sema_t sema = {.attr = SA_THPRI, .initial = 1, .max = 1};

    read_lock = CreateSema(&sema);
    if (read_lock < 0)
        return;
    if (RegisterLibraryEntries(&_exp_bdm) != 0) {
        DeleteSema(read_lock);
        read_lock = -1;
    }
}

void DeviceDeinit(void)
{
}

void DeviceFSInit(void)
{
    int attempt;

    for (attempt = 0; attempt < 50 && read_lock >= 0 && !disc_device; attempt++)
        DelayThread(100000);
}

void DeviceLock(void)
{
    if (read_lock >= 0)
        WaitSema(read_lock);
}

void DeviceUnmount(void)
{
}

void DeviceStop(void)
{
    struct block_device *bd = disc_device;

    if (bd && bd->stop)
        bd->stop(bd);
}

int DeviceReadSectors(u32 lsn, void *buffer, unsigned int sectors)
{
    static u8 bounce[DISC_SECTOR_BYTES] __attribute__((aligned(64)));
    u8 *dst = buffer;
    struct block_device *bd;
    int result = -1;

    if (lsn > cdvdman_settings.disc_sectors || sectors > cdvdman_settings.disc_sectors - lsn ||
        read_lock < 0 || WaitSema(read_lock) < 0)
        return -1;

    /* The MX4SIO driver owns a static descriptor for the whole IOP session. */
    bd = disc_device;
    if (bd) {
        int aligned = ((unsigned long)buffer & 3u) == 0;
        u64 sector = (u64)cdvdman_settings.first_lba + (u64)lsn * RETROPLORE_BDM_SECTORS_PER_DISC_SECTOR;

        result = 0;
        while (sectors > 0) {
            unsigned int chunk = aligned ? (sectors > MAX_READ_SECTORS ? MAX_READ_SECTORS : sectors) : 1;
            u16 count = chunk * RETROPLORE_BDM_SECTORS_PER_DISC_SECTOR;

            if (disc_device != bd || bd->read(bd, sector, aligned ? dst : bounce, count) != count) {
                result = -1;
                break;
            }
            if (!aligned)
                mips_memcpy(dst, bounce, DISC_SECTOR_BYTES);
            dst += chunk * DISC_SECTOR_BYTES;
            sector += count;
            sectors -= chunk;
        }
    }
    SignalSema(read_lock);
    return result;
}
