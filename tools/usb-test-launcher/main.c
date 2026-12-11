#define NEWLIB_PORT_AWARE

#include <debug.h>
#include <delaythread.h>
#include <elf.h>
#include <fileXio_rpc.h>
#include <io_common.h>
#include <iopcontrol.h>
#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifrpc.h>
#include <startup.h>
#include <stdio.h>
#include <string.h>

#define USB_DIR "mass0:/RETROPLORE/"

extern unsigned char iomanx_irx[], filexio_irx[], usbd_irx[], bdm_irx[], usbmass_bd_irx[], bdmfs_fatfs_irx[];
extern unsigned int size_iomanx_irx, size_filexio_irx, size_usbd_irx, size_bdm_irx, size_usbmass_bd_irx, size_bdmfs_fatfs_irx;

static char loader_path[] = USB_DIR "retrOPLore.elf";
static char config[1025];
static char *args[MAX_ARGS] = {loader_path};

static const char *mount_usb(void)
{
    const struct {
        const char *name;
        void *data;
        const unsigned int *size;
    } modules[] = {
        {"iomanx", iomanx_irx, &size_iomanx_irx},
        {"filexio", filexio_irx, &size_filexio_irx},
        {"usbd", usbd_irx, &size_usbd_irx},
        {"bdm", bdm_irx, &size_bdm_irx},
        {"usbmass_bd", usbmass_bd_irx, &size_usbmass_bd_irx},
        {"bdmfs_fatfs", bdmfs_fatfs_irx, &size_bdmfs_fatfs_irx},
    };
    unsigned int i;

    SifInitRpc(0);
    for (i = 0; i < 100 && !SifIopReset("", 0); ++i)
        DelayThread(20000);
    if (i == 100)
        return "IOP reset did not start";
    for (i = 0; i < 250 && !SifIopSync(); ++i)
        DelayThread(20000);
    if (i == 250)
        return "IOP reset did not finish";

    SifInitRpc(0);
    if (SifLoadFileInit() < 0)
        return "Could not bind LOADFILE";
    if (sbv_patch_enable_lmb() < 0 || sbv_patch_disable_prefix_check() < 0)
        return "Could not patch LOADFILE";
    for (i = 0; i < sizeof(modules) / sizeof(modules[0]); ++i) {
        int result = 0;
        int id = SifExecModuleBuffer(modules[i].data, *modules[i].size, 0, NULL, &result);
        if (id < 0 || result == 1) {
            scr_printf("%s IRX: id %d, result %d\n", modules[i].name, id, result);
            return "Could not start the USB stack";
        }
    }
    if (fileXioInit() < 0)
        return "Could not bind fileXio";

    for (i = 0; i < 100; ++i) {
        int dir = fileXioDopen("mass0:/");
        if (dir >= 0) {
            fileXioDclose(dir);
            return NULL;
        }
        DelayThread(100000);
    }
    return "USB drive did not mount at mass0:/";
}

static const char *read_args(int *argc)
{
    int fd = fileXioOpen(USB_DIR "ARGS.TXT", FIO_O_RDONLY, 0);
    size_t length = 0;
    size_t bytes = sizeof(loader_path);
    char *line;
    int count = 1;

    if (fd < 0)
        return "Put ARGS.TXT in mass0:/RETROPLORE/";
    while (length < sizeof(config)) {
        int n = fileXioRead(fd, config + length, sizeof(config) - length);
        if (n < 0) {
            fileXioClose(fd);
            return "Could not read ARGS.TXT";
        }
        if (n == 0)
            break;
        length += (size_t)n;
    }
    fileXioClose(fd);
    if (length == sizeof(config) || memchr(config, '\0', length) != NULL)
        return "ARGS.TXT must be plain text and at most 1024 bytes";
    config[length] = '\0';
    line = config;
    if (length >= 3 && memcmp(line, "\xef\xbb\xbf", 3) == 0)
        line += 3;

    for (line = strtok(line, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char *end;
        line += strspn(line, " \t");
        if (*line == '\0' || *line == '#')
            continue;
        end = line + strlen(line);
        while (end > line && (end[-1] == ' ' || end[-1] == '\t'))
            *--end = '\0';
        if (*line != '-')
            return "Put one retrOPLore switch on each line of ARGS.TXT";
        bytes += (size_t)(end - line) + 1;
        /* Keep the last slot free. ExecPS2 copies at most 15 strings. */
        if (count == MAX_ARGS - 1 || bytes > MAX_ARGLEN)
            return "ARGS.TXT exceeds the PS2 ExecPS2 argument limit";
        args[count++] = line;
    }
    if (count == 1)
        return "Put the storage and game switches in ARGS.TXT";
    *argc = count;
    return NULL;
}

static const char *check_loader(void)
{
    Elf32_Ehdr elf;
    Elf32_Phdr load;
    int size;
    int fd = fileXioOpen(loader_path, FIO_O_RDONLY, 0);
    if (fd < 0)
        return "Put the packed retrOPLore.elf in mass0:/RETROPLORE/";

    size = fileXioLseek(fd, 0, FIO_SEEK_END);
    if (size < (int)(sizeof(elf) + sizeof(load)) || fileXioLseek(fd, 0, FIO_SEEK_SET) != 0 ||
        fileXioRead(fd, &elf, sizeof(elf)) != sizeof(elf) ||
        fileXioRead(fd, &load, sizeof(load)) != sizeof(load)) {
        fileXioClose(fd);
        return "The loader ELF is incomplete";
    }
    fileXioClose(fd);

    /* ps2pack emits one load segment. Keep it clear of this program and its stack. */
    if (memcmp(elf.e_ident, ELFMAG, SELFMAG) != 0 || elf.e_ident[EI_CLASS] != ELFCLASS32 ||
        elf.e_ident[EI_DATA] != ELFDATA2LSB || elf.e_type != ET_EXEC || elf.e_machine != EM_MIPS ||
        elf.e_phoff != sizeof(elf) || elf.e_phnum != 1 || elf.e_phentsize != sizeof(load) ||
        load.p_type != PT_LOAD || !(load.p_flags & PF_X) || load.p_paddr != load.p_vaddr ||
        load.p_vaddr < 0x01000000 || load.p_vaddr >= 0x01e00000 ||
        load.p_memsz > 0x01e00000 - load.p_vaddr || load.p_filesz > load.p_memsz ||
        load.p_offset > (unsigned int)size || load.p_filesz > (unsigned int)size - load.p_offset ||
        elf.e_entry < load.p_vaddr || elf.e_entry - load.p_vaddr >= load.p_filesz)
        return "Expected the packed retrOPLore.elf from the rolling release";
    return NULL;
}

int main(void)
{
    const char *error;
    int argc = 0;
    int result;
    t_ExecData target = {0};

    init_scr();
    scr_printf("retrOPLore USB test launcher\n\nMounting the USB drive...\n");
    error = mount_usb();
    if (error == NULL)
        error = read_args(&argc);
    if (error == NULL)
        error = check_loader();
    if (error == NULL) {
        scr_printf("Loading %s\n", loader_path);
        FlushCache(WRITEBACK_DCACHE);
        result = SifLoadElf(loader_path, &target);
        if (result == 0 && target.epc != 0) {
            scr_printf("Starting retrOPLore (%d switches)...\n", argc - 1);
            printf("RETROTEST: ExecPS2 with %d switches\n", argc - 1);
            fflush(stdout);
            fileXioExit();
            SifLoadFileExit();
            SifExitRpc();
            FlushCache(WRITEBACK_DCACHE);
            FlushCache(INVALIDATE_ICACHE);
            ExecPS2((void *)target.epc, (void *)target.gp, argc, args);
            error = "ExecPS2 unexpectedly returned";
        } else {
            scr_printf("SifLoadElf returned %d\n", result);
            error = "Put the packed retrOPLore.elf in mass0:/RETROPLORE/";
        }
    }

    scr_printf("\n%s\nReset the PS2 to retry.\n", error);
    printf("RETROTEST: %s\n", error);
    fflush(stdout);
    SleepThread();
    return 1;
}
