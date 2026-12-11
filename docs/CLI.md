# retrOPLore CLI Reference

`retrOPLore.elf` uses a Neutrino-compatible command-line interface (`loader/src/cli.c`) paired with extensions for selecting between the embedded OPL `0.9.3` and `0.9.3+` cores, passing pre-resolved LBAs, configuring SMBv1 static networking, enabling GSM, and overriding core binaries via `-coredir=`.

See [frontend setup and argument passing](FRONTENDS.md) for tested USB setup, example arguments, and how to map a game library to the supported backends.

## Quick Flag Summary

| Flag | Default | Description |
| --- | --- | --- |
| `-bsd=usb\|ata\|smb\|mx4sio` | Required | Game storage backend |
| `-dvd=<path>` | Empty | Disc image path, HDL partition, or SMB share path (max 255 bytes) |
| `-elf=<startup>` | Auto-probed | Startup ELF (`cdrom0:\SLUS_200.62;1` or `SLUS_200.62`, max 63 bytes) |
| `-core=093\|093plus` | `093plus` | Embedded OPL core profile |
| `-coredir=<path>` | Empty | Runtime override folder for individual legacy core ELF/IRX files (max 255 bytes) |
| `-moddir=<path>` | Empty | Directory containing `mx4sio_bd_mini.irx`, required with `-bsd=mx4sio` (max 255 bytes) |
| `-gc=<digits>` | None (`0`) | Compatibility mode digits in `1..8` (bitmask) |
| `-mc0=<path>` | Empty | Slot 0 VMC image on the active `-bsd=` device (max 255 bytes) |
| `-mc1=<path>` | Empty | Slot 1 VMC image on the active `-bsd=` device (max 255 bytes) |
| `-logo` | Off | Boot `rom0:PS2LOGO` before game ELF (`093plus` only) |
| `-dbc` | Off | Enable EE core debug colors and 1.5s red screen (`0x0000FF`) on fatal bootstrap error |
| `-exit=<path>` | `Browser` | In-Game Reset (IGR) exit ELF path (max 31 bytes, no spaces or tabs) |
| `-lba=<lba0>[,...]` | None | Pre-resolved 32-bit LBA(s): 1..10 on USB, max 1 on ATA |
| `-lba48=0\|1` | Auto-probed | Force 28-bit (`0`) or 48-bit (`1`) ATA LBA mode |
| `-dma=<mode>` | `udma4` | ATA DMA token (`mdma0..2`, `udma0..4`); see caveat below |
| `-hdd-spindown=<0..255>` | `0` | HDD idle standby timeout in minutes (converted to ATA `HDIOC_IDLE` units) |
| `-hdpro` | Off | Use `hdd_hdpro_cdvdman.irx` (`-bsd=ata` fast-path only) |
| `-media=cd\|dvd` | Auto-probed | Disc media type (`0x12` CD or `0x14` DVD) |
| `-layer1=<lsn>` | Auto-probed | DVD9 Layer 1 start sector (`uint32_t`) |
| `-discid=<10 hex>` | `0000000000` | 5-byte DiscID in hex (10 hex digits) |
| `-ul` | Off | USBExtreme split-part `.00`..`.09` mode |
| `-parts=<1..10>` | Auto-probed | Part count for SMB `-ul` fast-path |
| `-smb-ip=<ipv4>` | Empty | SMBv1 server IPv4 address |
| `-smb-port=<1..65535>` | `445` | SMBv1 TCP port |
| `-smb-share=<name>` | Empty | SMBv1 share name (max 31 bytes) |
| `-smb-prefix=<dir>` | Empty | Optional subfolder inside the SMB share (max 31 bytes) |
| `-smb-user=<user>` | Empty | SMBv1 username (max 31 bytes) |
| `-smb-pass=<pass>` | Empty | SMBv1 password (max 31 bytes) |
| `-ip=<ipv4>` | Empty | Static PS2 IPv4 address (required for `-bsd=smb`) |
| `-nm=<ipv4>` | Empty | Static PS2 netmask (required for `-bsd=smb`) |
| `-gw=<ipv4>` | Empty | Static PS2 gateway (required for `-bsd=smb`) |
| `-ethmode=<0..4>` | `0` | Ethernet link mode (`0`=Auto, `1`=10M HDX, `2`=10M FDX, `3`=100M HDX, `4`=100M FDX) |
| `-gsm=<fields>` | Off | 8 or 11 colon-separated GSM video parameters |

---

## Core and Backend Selection

### `-bsd=usb|ata|smb|mx4sio`
Required. Selects the in-game storage driver family:
- `usb`: Bootstrap mounts FAT32/exFAT via `usbd` + `bdm` + `usbmass_bd` + `bdmfs_fatfs`, resolves single-extent 32-bit LBAs, and boots zero-BDM `usb_cdvdman`.
- `ata`: Bootstrap probes `ps2dev9` + `ps2atad` + `ps2hdd` (unless `-hdpro` is set), resolves `hdl:<part>` or uses `-lba=`, and boots `hdd_cdvdman` (or `hdd_hdpro_cdvdman`).
- `smb`: Bootstrap parses OPL share paths (and connects via `smbman` if metadata probing is needed), then boots `SMSTCPIP` + `smap-ingame` + `smbinit` + `smb_cdvdman`.
- `mx4sio` (experimental): Bootstrap loads the external PS2SDK transport, finds the MX4SIO mount, and resolves a contiguous ISO. Both bundled cores reload the transport after each IOP reset. Use a physical memory card for saves.

### `-core=093|093plus`
Selects which embedded OPL core boots the game:
- `093plus` (default): Official OPL `0.9.3+` (`3dca735ec`).
- `093`: Official OPL `0.9.3` (`d3cf63262`).

### `-coredir=<path>`
Specifies an optional directory containing flat upstream overrides (`ee_core.elf`, `usb_cdvdman.irx`, `udnl.irx`, etc.). Supported prefixes:
- `host:` (PS2Link host filesystem)
- `mass:` or `mass0:` through `mass9:`
- `hdd0:<partition>:pfs:/<dir>` or `pfs0:/<dir>` / `pfs:/<dir>` (bare `pfs0:`/`pfs:` defaults to partition `+OPL`)
- `smb:` (reuses `-smb-ip=`, `-smb-share=`, `-ip=`, `-nm=`, `-gw=`, credentials)
- `mc0:` or `mc1:` (loads `rom0:SIO2MAN` and `rom0:MCMAN` on demand)

Missing override files fall back to the embedded copies. Loaded override files are capped at 4 MiB.

### `-moddir=<path>`

For `-bsd=mx4sio`, point to the release `modules/` directory on `host:`, `mass:` (or an explicit `mass0:` through `mass9:` slot), `mc0:`, or `mc1:`. The path must be readable before loading `mx4sio_bd_mini.irx`. This backend uses the bundled cores and rejects `-coredir=`, `-ul`, `-lba=`, and VMC options.

---

## Disc Image, Executable, and Metadata Flags

### `-dvd=<path>`
Path to the disc image or partition:
- **USB ISO:** `mass:/DVD/GAME.ISO`, `mass0:/CD/GAME.ISO`, or `/DVD/GAME.ISO`. Normalized to `mass0:/...`.
- **MX4SIO ISO:** `mx4sio:/DVD/GAME.ISO`, `mass:/DVD/GAME.ISO`, or `/DVD/GAME.ISO` search for the ISO on a detected MX4SIO volume. Use `mass0:` through `mass9:` to specify a slot explicitly. Explicit slots are also checked for MX4SIO identity.
- **USB `-ul`:** `mass:/ul.<CRC>.<GameID>` (a trailing `.00` is stripped automatically).
- **ATA HDD:** `hdl:<partition>` or bare partition name (for example `PP.HDL.GAME`). Optional when `-lba=` is given.
- **SMB ISO:** Must contain `CD/<file>` or `DVD/<file>` (with optional `smb:` prefix and optional subfolder prefix, for example `/PS2/DVD/GAME.ISO`).
- **SMB `-ul`:** `/[prefix/]ul.<CRC>.<GameID>` (strips trailing `.00`).

### `-elf=<startup>`
Sets the startup executable inside the disc image (for example `SLUS_200.62` or `cdrom0:\SLUS_200.62;1`). Normalized internally to `cdrom0:\<path>;1` (`\` separators). The bare filename (truncated to 11 characters) is passed to `ee_core` as `GameID` for per-game patches and IOP patch matching.

If omitted, `retrOPLore` probes `SYSTEM.CNF` (`BOOT2 = ...`) from the ISO9660 filesystem (USB/SMB) or the HDL APA header (`startup[60]`, ATA).

### `-media=cd|dvd`
Explicitly sets the disc type (`cd` = `0x12`, `dvd` = `0x14`). When omitted:
- On USB, inferred from `/cd/` or `/dvd/` in the path, or from probed ISO sector count (`> 360000` sectors or DVD9 Layer 1 present selects DVD).
- On SMB, inferred from the `CD/` or `DVD/` directory segment in `-dvd=`, or from ISO9660 probing in `-ul` mode.
- On ATA, read from `hdl_apa_header_t.discType` unless overridden.

### `-layer1=<lsn>`
Sets the DVD9 Layer 1 start LSN (`uint32_t`). If `0` on a DVD image, `retrOPLore` probes the ISO9660 Primary Volume Descriptor `vol_space_size` for a second PVD at `vol_space_size` or `vol_space_size + 16`.

### `-discid=<10 hex chars>`
Sets the 5-byte `DiscID` in `cdvdman_settings_common.DiscID` (must be exactly 10 hexadecimal digits). Defaults to `0000000000`.

---

## Compatibility, Boot, and Debug Flags

### `-gc=<digits>`
Compatibility mode bitmask composed of digits `1` through `8` (order-independent, for example `-gc=1367`). Any digit outside `1`..`8` fails CLI parsing.

| Digit | Bit | Name | Behavior |
| --- | --- | --- | --- |
| `1` | `0x01` | Accurate Reads | `IOPCORE_COMPAT_ACCU_READS` (`0x0008` in `cdvdman` flags) |
| `2` | `0x02` | Synchronous / Alt Read | `IOPCORE_COMPAT_ALT_READ` (`0x0001` in `cdvdman` flags) |
| `3` | `0x04` | Unhook Syscalls | Prevents `ee_core` from keeping syscall hooks active post-load |
| `4` | `0x08` | Skip Videos (0 PSS) | `IOPCORE_COMPAT_0_PSS` (`0x0002`); `093plus` also hooks Bink/MPEG skip |
| `5` | `0x10` | Emulate DVD-DL | `IOPCORE_COMPAT_EMU_DVDDL` (`0x0004` in `cdvdman` flags) |
| `6` | `0x20` | Disable IGR | Clears `IOPCORE_ENABLE_POFF` (`0x0100`) and disables In-Game Reset |
| `7` | `0x40` | High Module Storage | Places `ModuleStorage` at `0x01C00000` instead of `0x00097000` |
| `8` | `0x80` | Hide DEV9 | Supported on `-core=093`; **logged and ignored** on `-core=093plus` (`mask & 0x7Fu`) |

### `-logo`
Prepends `rom0:PS2LOGO` before the game ELF in `ee_core` `argv` on `-core=093plus`. On `-core=093`, `-logo` prints a warning and is ignored.

### `-dbc`
Enables debug screen colors in `ee_core` (`DisableDebug = 0`). During bootstrap, if a fatal error occurs with `-dbc` set, `retrOPLore` sets `GS_BGCOLOUR` (`0x120000E0`) to red (`0x0000FF`) for ~1.5 seconds (`15 * 100000` us), prints `[ps2rig] exit=1`, and returns `1`.

### `-exit=<path>`
Sets the ELF path executed on IGR (`Browser` by default, max 31 bytes, no spaces or tabs). Passing `Browser` clears `ExitPath` in `ee_core` so IGR returns to the PS2 Browser / OSDSYS.

---

## USB, ATA HDD, and SMB Flags

### `-lba=<lba0>[,<lba1>...]`
Accepts 1 to 10 comma-separated 32-bit unsigned decimal or `0x`-hex LBAs (`<= 0xFFFFFFFF`).
- **USB fast-path:** When `-lba=`, `-elf=`, and `-media=` are all present, `resolve_usb.c` skips loading the bootstrap USB/FATFS drivers. Non-`-ul` USB requires 1 LBA; `-ul` accepts up to 10 LBAs.
- **ATA fast-path:** Accepts at most 1 LBA (pointing to the HDL APA partition header).

### `-ul` and `-parts=<1..10>`
Enables USBExtreme split-part mode (`.00` through `.09`, each part `0x80000` 2048-byte sectors = 1 GiB).
- On USB, `resolve_usb.c` opens `.00`..`.09` until the end of parts and fails if `.0a` (an 11th part) exists.
- On SMB, when `-elf=`, explicit `-media=` (`cd` or `-layer1=` for DVD), and `-parts=<1..10>` (for `-ul`) are all present, `resolve_smb.c` skips connecting to the SMB share during bootstrap.

### `-lba48=0|1`
Overrides 48-bit ATA LBA detection (`0` = 28-bit LBA, `1` = 48-bit LBA). Required for `-hdpro`; optional for standard ATA (which otherwise probes `HDIOC_ISLBA48`).

### `-dma=mdma0|mdma1|mdma2|udma0|udma1|udma2|udma3|udma4`
Parses and validates the ATA DMA mode into `opts.dma_mode` (default `udma4` / `0x44`).

> **Caveat:** `resolve_hdd.c` does not bundle `xhdd.irx` ATAD pre-init or issue `HDIOC_SETMODE` during bootstrap, and `cdvdman_settings_hdd` carries no DMA field. `atad.c` in `hdd_cdvdman` runs with its built-in DMA configuration.

### `-hdd-spindown=<0..255>`
Sets the ATA idle standby timeout in minutes (default `0`). `resolve_hdd.c` converts minutes to ATA `HDIOC_IDLE` Sector Count units before issuing the ioctl to `hdd0:` (`0` = disabled, `1..20` min -> `minutes * 12` in 5-second steps, `21..29` min -> `240` for 20 minutes, `30..255` min -> `240 + (minutes / 30)` in 30-minute steps, capped at `251`), and passes the raw minute value to `ee_core` via `argv[0]`.

### `-hdpro`
Selects `hdd_hdpro_cdvdman.irx`. Fast-path only in v1: requires `-bsd=ata`, exactly 1 `-lba=`, `-elf=`, and `-lba48=0|1`. Skips loading `ps2dev9`/`ps2atad`/`ps2hdd` during bootstrap. VMC (`-mc0=`/`-mc1=`) is unsupported with `-hdpro` and skipped with a warning.

### SMBv1 Flags
All SMBv1 options validate bounds strictly (`cli.c` + `resolve_smb.c`):
- `-smb-ip=<ipv4>`: SMB server IPv4 address (required for `-bsd=smb`).
- `-smb-port=<1..65535>`: SMB TCP port (default `445`).
- `-smb-share=<name>`: Share name (required, max 31 bytes).
- `-smb-prefix=<dir>`: Optional subfolder prefix inside the share (max 31 bytes). Must not conflict if `-dvd=` already carries a prefix.
- `-smb-user=<user>` / `-smb-pass=<pass>`: Optional credentials (each max 31 bytes). Empty password sends `NO_PASSWORD`.
- `-ip=<ipv4>` / `-nm=<ipv4>` / `-gw=<ipv4>`: Static PS2 IP, netmask, and gateway (**all three required** for `-bsd=smb`; v1 has no DHCP client).
- `-ethmode=<0..4>`: Link speed (`0`=Auto, `1`=10M HDX, `2`=10M FDX, `3`=100M HDX, `4`=100M FDX).

---

## VMC and GSM Flags

### `-mc0=<path>` and `-mc1=<path>`
Maps virtual memory card images into `mcemu` slot 0 or slot 1. Cards must live on the **same storage device** as `-bsd=`, exist on disk, pass 512-byte PS2 Memory Card superblock validation (`"Sony PS2 Memory Card Format "`, `mc_type == 0x02`, exact `file_size`), and meet backend contiguity/extent limits:
- **USB:** `mass0:/...`, `mass:/...`, or relative path; single contiguous extent within 32-bit LBA bounds.
- **ATA:** `hdd0:<part>:pfs:/...`, `pfs0:/...`, or `pfs:/...` (`pfs0:`/`pfs:` default to `+OPL`); at most 4 APA subpartitions (`hdr->nsub < 5`) and 1 PFS segment (`number_segdesg == 1`, `number_data` 2..11 -> max 10 extents).
- **SMB:** `smb0:\...`, `smb:\...`, or share-relative path (prepends `-smb-prefix=` if omitted); final `fname` max 63 bytes.

Missing, cross-device, fragmented, or invalid VMC images log a warning and boot without that slot instead of aborting.

### `-gsm=<interlace>:<mode>:<ffmd>:<display>:<syncv>:<smode2>:<dx>:<dy>[:<k576p>:<dxdy>:<fieldfix>]`
Passes raw GS Mode Selector parameters to `ee_core`:
- **8 fields:** `interlace:mode:ffmd:display:syncv:smode2:dx:dy`. Accepted by both cores (`093plus` appends `:0:0:0`).
- **11 fields:** Adds `k576p:dxdy:fieldfix`. On `-core=093`, fields 9..11 are ignored with a warning.

> **Caveat (`093plus` negative offsets):** `093plus/ee_core/src/main.c` parses `dx_offset` and `dy_offset` using `_strtoui`, which converts negative `-gsm=` `dx`/`dy` integers into unsigned 32-bit values on `093plus`. `093/ee_core/src/main.c` parses `dx_offset` and `dy_offset` with signed `_strtoi`.
