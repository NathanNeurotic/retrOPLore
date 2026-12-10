# retrOPLore Design Document

## 1. Intent & Why
`retrOPLore` ("Ripto's OPL Lore Core") is a standalone, open-source PlayStation 2 game-loader core repository (`c:\Users\natha\Github\retrOPLore`) that preserves the pre-newlib, pre-BDM Official Open PS2 Loader (`0.9.3` and final pre-newlib `0.9.3+`) in-game cores as a single drop-in external ELF (`retrOPLore.elf`).

Modern OPL (`v1.1.0+` and RiptOPL) moved `ee_core` down from `0x00088000` to `0x00084000`, grew `ee_core` to ~73 KB, replaced the zero-BDM monolithic USB driver (`mass_driver.c`) with the BDM stack, and removed per-game Mode 7 (High Module Storage at `0x01C00000`). Packaging both legacy cores in one standalone Neutrino-style external ELF gives RiptOPL, Launchstation, NHDDL, wLaunchELF, and any PS2 frontend access to legacy OPL compatibility without bloating frontend ELFs.

## 2. Goals, Non-Goals, and Anti-Goals
**Goals:**
- Single drop-in `retrOPLore.elf` (packed via `ps2pack`) embedding two selectable in-game cores, **both linked at `0x00088000`** with `VMC + GSM + CHEAT` enabled and `IGS`/`PADEMU` stripped:
  - `093`: Pure Official OPL `0.9.3` (`d3cf63262`, Oct 2015) core (`ee_core` at `0x00088000`, Mode 1-8 including Mode 7 `0x01C00000` and Mode 8 `Hide DEV9`, inline SPU reset, ~40 game patches, monolithic `usb_cdvdman`/`hdd_cdvdman`/`hdd_hdpro_cdvdman`/`smb_cdvdman`, `cdvdfsv`, `udnl`, `imgdrv`, `eesync`, `SMSTCPIP`, `smap-ingame`, `smbinit`, `usbd`, `mcemu`).
  - `093plus` (default): Final pre-newlib Official OPL `0.9.3+` (`3dca735ec`, May 2020) core (738 commits of sp193 fixes in `cdvdman`/`cdvdfsv`/`udnl`/`SMSTCPIP`/`padhook`, 112 game patches, `resetspu.irx`, 4 IOP patch IRXs `apemodpatch`/`cleareffects`/`f2techioppatch`/`iremsndpatch`, pre-BDM monolithic USB/HDD/SMB), linked at `0x00088000` with Mode 7 (`0x01C00000`) supported through `ModStorageStart`/`ModStorageEnd` (no edits to `093plus` core logic).
  - Verified by GCC 15.3.1 `-Os` build spike: with `DISABLE_PATCHED_FUNCTIONS();` and `DISABLE_EXTRA_TIMERS_FUNCTIONS();` in `main.c`, both `eecore_093` and `eecore_093plus` end at `_end_bss = 0x000958fc` (55,548 B used; **5,892 B / 5.75 KB stack headroom** to `0x00097000`, well above `ASSERT(_stack_size >= 0xC00)`).
- Support USB (FAT32 and exFAT via bootstrap LBA resolution feeding raw LBAs to zero-BDM `usb_cdvdman`), Internal APA/HDL HDD, and SMBv1 (`SMSTCPIP` + `smap-ingame`).
- Support both self-resolving path invocation (Neutrino-style CLI flags) and fast-path pre-resolved invocation (caller passes raw LBAs / HDL LBA / disc metadata directly).
- Preserve exact official `0.9.3` (`VMC=1 GSM=1 CHEAT=1`) and `3dca735ec` (`VMC+GSM+CHEAT`, no `PADEMU`) `ee_core` `argv` wire ABIs, plus an optional `-coredir=<path>` per-file override so genuine GCC 3.2.3-compiled `ee_core.elf` or individual `.irx` binaries can be A/B tested on hardware without rebuilding `retrOPLore.elf`.
- Build natively with `ps2build` GCC (`ps2.yaml`), with host unit tests covering CLI parsing, compat mode bitmasking, SMB/UL path parsing, `cdvdman_settings` binary patching, `IOPRP.img` ROMDIR patching, and `093`/`093plus` `argv` serialization.
- Provide `README.md`, `CHANGELOG.md`, `docs/`, and `docs-site/` (GitHub Pages) following the consistent layout, badge styling, and static-site architecture used across `RiptOPL`, `Launchstation`, and `POPSLoader`.

**Non-Goals:**
- No GUI or game browser (headless CLI loader core).
- No modern device stacks in-game: no BDM in-game, no MX4SIO, no MMCE, no iLink, no exFAT-over-ATA, no SMBv2/v3, no UDPBD/UDPFS, no HTTP, no ZSO/CSO/CHD decompression, no PADEMU, no RetroAchievements, no IGR overlay menu.
- No DHCP client in v1 (SMB requires explicit `-ip`/`-nm`/`-gw`; fail fast if omitted).
- No arbitrary SMB share paths (keep `device-smb.c` unmodified; requires OPL `CD/` / `DVD/` or UL root layout).
- No `.cht` cheat-file loader in v1 (`CHEAT` stays compiled into both cores for stock `-coredir=` `argv` ABI parity, with `gCheatList = 0`; `-cht=` can be added later).
- No VMC auto-creation or formatting inside `retrOPLore` (card creation stays in the frontend).
- No RiptOPL frontend UI integration inside this repo (separate follow-up in `RiptOPL` once `retrOPLore.elf` is verified).
- No Docker GCC 3.2.3 toolchain required in v1; LLVM (`--toolchain llvm`) deferred to a follow-up.

**Anti-Goals:**
- Never violate `0x00088000`-`0x00097000` with `_stack_size >= 0xC00` on either `eecore_093` or `eecore_093plus` (enforced via linker `ASSERT`).
- Never leave bootstrap BDM/FATFS/HDD/SMBMAN drivers resident in IOP RAM after handoff; games run strictly on the legacy IOP reset and module set.
- Never modify `093` or `093plus` gameplay/driver logic; edits inside `cores/093/` and `cores/093plus/` are restricted to minimal modern-GCC/PS2SDK portability fixes.

## 3. Constraints
- **Licensing & Attribution:** Derived from Official Open PS2 Loader (Academic Free License v3.0) and PS2SDK components (AFL v2.0 / BSD / MIT). Preserve original copyright headers, `LICENSE`, `CREDITS`, `docs/THIRD_PARTY_CREDITS.md`, and upstream commit hashes (`d3cf63262`, `3dca735ec`).
- **Build System:** Local `ps2build` (`C:\Users\natha\AppData\Local\ps2build\ps2build.exe`) with `ps2.yaml`, GCC default (`--toolchain gcc`), separate build dirs if LLVM is added later.
- **EE Memory Map:** Both `eecore_093` and `eecore_093plus` link at `0x00088000`..`0x00097000` (`ASSERT(_stack_size >= 0xC00)`). Module storage sits at `0x00097000`, or `0x01C00000` when Mode 7 is active. `retrOPLore.elf` bootstrap links at `0x01000000` (above the `0x00080000`-`0x00100000` wipe range and below `0x01C00000`, enforced via `ASSERT(_ftext >= 0x01000000)` and `ASSERT(_end < 0x01C00000)`).
- **USB LBA Limit:** `cdvdman_settings_usb` holds 32-bit LBAs (`u32 LBAs[10]`, up to 10 split UL parts or 1 contiguous ISO). Fragmented ISOs or LBAs above `0xFFFFFFFF` fail fast rather than booting corrupt data.

## 4. Approaches Considered
1. **Approach 1 (Selected): Single Self-Contained ELF (`retrOPLore.elf`) With Dual Embedded Cores + Self-Resolving Bootstrap + `-coredir=` Per-File Override.** One drop-in binary for all frontends, self-resolving USB (FAT32/exFAT -> raw LBAs), APA/HDL HDD, and SMBv1 during bootstrap (wiped before game boot), zero in-game RAM overhead from dual profiles, and single-file GCC 3.2.3 A/B override support.
2. **Approach 2 (Rejected): Separate Thin ELFs, Frontend-Resolved Only.** Breaks direct path launches from wLaunchELF, CLI scripts, and frontends without custom LBA/ISO resolvers.
3. **Approach 3 (Rejected): Tiny Loader ELF + External `cores/` Folder.** Forces multi-file deployment and adds boot-device teardown edge cases.

## 5. Architecture & Technical Specification

### 5.1 Repository Layout (`c:\Users\natha\Github\retrOPLore`)
- `ps2.yaml`:
  - `cores/093/` targets: `eecore_093`, `usb_cdvdman_093`, `hdd_cdvdman_093`, `hdd_hdpro_cdvdman_093`, `smb_cdvdman_093`, `cdvdfsv_093`, `usb_mcemu_093`, `hdd_mcemu_093`, `smb_mcemu_093`, `smstcpip_093`, `smap_ingame_093`, `smbinit_093`, `udnl_093`, `imgdrv_093`, `eesync_093`.
  - `cores/093plus/` targets: `eecore_093plus`, `usb_cdvdman_093plus`, `hdd_cdvdman_093plus`, `hdd_hdpro_cdvdman_093plus`, `smb_cdvdman_093plus`, `cdvdfsv_093plus`, `usb_mcemu_093plus`, `hdd_mcemu_093plus`, `smb_mcemu_093plus`, `smstcpip_093plus`, `smap_ingame_093plus`, `smbinit_093plus`, `resetspu_093plus`, `apemodpatch_093plus`, `cleareffects_093plus`, `f2techioppatch_093plus`, `iremsndpatch_093plus`, `udnl_093plus`, `imgdrv_093plus`, `eesync_093plus`.
  - Shared `cores/shared/IOPRP.img` (SHA-1 `ba958d63766435bbbadc5452f75f807d5dc6e287`) and PS2SDK `usbd` IRX (export slots #4, #6, #7, #9, #10, #11, #12 match `device-usb.c`).
  - `loader/` target (`retroplore` -> packed `retrOPLore.elf`, `pack: true`): Embeds all core ELFs/IRXs plus bootstrap IRXs (`iomanX`, `fileXio`, `bdm`, `bdmfs_fatfs`, `usbd`, `usbmass_bd`, `ps2dev9`, `ps2atad`, `ps2hdd`, `ps2fs`, `netman`, `smap`, `ps2ip`, `smbman`, `poweroff`). When `-coredir=` targets `mc0:`/`mc1:`, load BIOS ROM `rom0:SIO2MAN` and `rom0:MCMAN` on demand.
- `loader/src/`:
  - `main.c`: CLI dispatch, device bootstrap, optional `-coredir=` overrides, teardown, and fatal error handling (prints diagnostic + `[ps2rig] exit=<code>`, holds error `GS_BGCOLOUR` ~1.5s when `-dbc` is set, and returns a nonzero exit code cleanly instead of halting).
  - `cli.c` / `cli.h`: Pure C parser (host-testable).
  - `iso_meta.c` / `iso_meta.h`: Pure C ISO9660 PVD + `SYSTEM.CNF` + DVD9 Layer-1 metadata probe (host-testable).
  - `resolve_usb.c`: Mounts USB via bootstrap BDM/FATFS, opens contiguous ISO or `-ul` parts (`.00`..`.09`), verifies single-extent contiguity and 32-bit LBA bounds, calls `retroplore_probe_iso_meta`. Skipped when `-lba=`, `-elf=`, and `-media=` are provided.
  - `resolve_hdd.c`: For standard ATA, loads `ps2dev9` + `ps2atad` to probe 48-bit LBA (`hddIs48bit()`, unless `-lba48=0|1` is passed) and program ATA DMA (`hddSetTransferMode()`, default `udma4`) + spindown (`hddSetIdleTimeout()`). Sets `cdvdman_settings_hdd.common.media = lba_48bit` and `lba_start` (from `-lba=` fast-path or `hdl:<partition>` via `ps2hdd`). For `-hdpro`, operates in fast-path only (requires `-lba=`, `-elf=`, and `-lba48=`, skipping `ps2dev9`/`ps2atad` completely).
  - `resolve_smb.c`: Keeps `device-smb.c` untouched by parsing `/[prefix/]CD/<file>` or `/[prefix/]DVD/<file>` (or `-ul` base prefix) from `-dvd=` into `smb_prefix[32]`, `media`, and `filename[80]`, failing fast on non-OPL paths or overflows. Mounts SMBv1 via bootstrap `smbman` only when `-elf=` or `-parts=` (for `-ul`) is omitted.
  - `resolve_vmc.c`: Resolves `-mc0=` / `-mc1=` on the same storage backend as `-bsd=` (Phase 2; flags parsed in Phase 1). Missing, fragmented, or cross-device VMC images log a warning and boot without VMC rather than failing or auto-creating cards.
  - `ioprp.c`: Patches `IOPRP.img` with the chosen profile's `cdvdman`, `cdvdfsv`, and `eesync`.
  - `patch_settings.c`: Binary-patches `cdvdman_settings` / `mcemu_settings` inside IRX buffers with bounds verification.
  - `argv_fmt.c`: Formats exact `093` and `093plus` `ee_core` `argv` arrays.
  - `coredir.c`: Loads per-file overrides from `-coredir=<path>` (`host:`, `mass:`, `hdd0:<part>:pfs:/...`, `pfs0:/...` defaulting to `hdd0:+OPL`, `smb:`, `mc0:`/`mc1:`) using flat upstream filenames (`ee_core.elf`, `usb_cdvdman.irx`, `hdd_cdvdman.irx`, `hdd_hdpro_cdvdman.irx`, `smb_cdvdman.irx`, `cdvdfsv.irx`, `udnl.irx`, `imgdrv.irx`, `eesync.irx`, `SMSTCPIP.irx`, `smap_ingame.irx`, `smbinit.irx`, `usbd.irx`, `usb_mcemu.irx`, `hdd_mcemu.irx`, `smb_mcemu.irx`, plus `resetspu.irx` and patch IRXs for `093plus`). Missing files fall back to embedded copies.
  - `launch_093.c` & `launch_093plus.c`: Pack `irxtab_t` at `0x00097000` (or `0x01C00000` with Mode 7), wipe low EE RAM, copy `ee_core` to `0x00088000`, patch kernel `eeloadCopy`/`initUserMemory` on `093plus`, call `ExecPS2`.
- `tests/`: Host unit tests (`test_cli.c`, `test_patch_and_argv.c`, `test_iso_meta.c`, `test_vmc_and_gsm.c`, `run_host_tests.ps1`).
- `docs/`, `docs-site/`, `README.md`, `CHANGELOG.md`, `.github/workflows/`: Documentation, static GitHub Pages site (`docs-site/build.py`), and CI workflows matching `RiptOPL` / `Launchstation` / `POPSLoader`.

### 5.2 CLI Contract
Neutrino-compatible subset:
- `-bsd=usb|ata|smb` (required)
- `-dvd=<path>`:
  - USB ISO: `mass:/DVD/GAME.ISO` or `/DVD/GAME.ISO`
  - USB UL (`-ul`): base prefix `ul.<CRC>.<GameID>` or `<dir>/ul.<CRC>.<GameID>` (strips trailing `.00` if present)
  - HDD APA/HDL: `hdl:PP.HDL.GAME` (or bare partition name)
  - SMB ISO: `/[prefix/]CD/<file.iso>` or `/[prefix/]DVD/<file.iso>` (optional `smb:` prefix)
  - SMB UL (`-ul`): `/[prefix/]ul.<CRC>.<GameID>` (strips trailing `.00` if present)
- `-elf=<startup>` (`cdrom0:\SLUS_200.62;1` or `SLUS_200.62`; auto-detected if omitted)
- `-gc=<digits>` (`1`-`8`: 1=Accurate Reads, 2=Sync/Alt Read, 3=Unhook Syscalls, 4=Skip Videos/0 PSS, 5=Emulate DVD-DL, 6=Disable IGR, 7=High Module Storage `0x01C00000`, 8=Hide DEV9 on `093`, logged-and-ignored on `093plus`)
- `-mc0=<path>` / `-mc1=<path>` (same-device VMC paths; HDD supports `hdd0:<part>:pfs:/...` or `pfs0:/...` defaulting to `hdd0:+OPL`; SMB is share-relative)
- `-logo` (PS2LOGO boot on `093plus`; logged-and-ignored on `093`)
- `-dbc` (EE core debug colors + 1.5s error color on fatal bootstrap error)
- `-exit=<path>` (IGR exit ELF; default `Browser`)

`retrOPLore` extensions:
- `-core=093|093plus` (default `093plus`)
- `-coredir=<path>` (`host:`, `mass:`, `hdd0:<part>:pfs:/...`, `pfs0:/...`, `smb:`, `mc0:`/`mc1:`)
- `-lba=<lba0>[,<lba1>...]` (fast-path raw USB LBAs up to 10 parts, or single APA header LBA on HDD)
- `-lba48=0|1` (HDD 48-bit LBA override; required for `-hdpro`, optional otherwise)
- `-dma=mdma0|mdma1|mdma2|udma0|udma1|udma2|udma3|udma4` (HDD ATA mode; default `udma4`)
- `-hdd-spindown=<minutes>` (default `0`)
- `-hdpro` (select `hdd_hdpro_cdvdman`; fast-path only in v1)
- `-media=cd|dvd` (`0x12` CD vs `0x14` DVD)
- `-layer1=<lsn>` (DVD9 Layer 1 start LSN)
- `-discid=<10 hex chars>` (5-byte DiscID)
- `-ul` (USBExtreme split-part mode)
- `-parts=<1..10>` (part count for SMB `-ul` fast-path)
- `-smb-ip=<ip> -smb-port=<port> -smb-share=<name> [-smb-prefix=<dir>] [-smb-user=<u>] [-smb-pass=<p>]`
- `-ip=<ps2_ip> -nm=<netmask> -gw=<gateway> [-ethmode=0..4]` (required for SMB in v1)
- `-gsm=<interlace>:<mode>:<ffmd>:<display>:<syncv>:<smode2>:<dx>:<dy>[:<k576p>:<dxdy>:<fieldfix>]` (8 fields for `093`; 8 or 11 fields for `093plus`, defaulting the 3 extra flags to `0:0:0`)

## 6. Verification Plan
1. **Build Gate:** `ps2build build` succeeds cleanly with GCC (`build-gcc/`), producing `retrOPLore.elf` with `ASSERT(_stack_size >= 0xC00)` passing at `0x00088000` for both `eecore_093` and `eecore_093plus`, and `ASSERT(_end < 0x01C00000)` passing for `retroplore`.
2. **Host Test Gate:** Automated host tests pass for CLI parsing, `-gc=1..8`, SMB/UL/APA path parsing, `cdvdman_settings` and `mcemu` binary patching, `IOPRP.img` ROMDIR generation, ISO9660/`SYSTEM.CNF` probing, and `093`/`093plus` `argv` encoding.
3. **Docs Gate:** `python docs-site/build.py` succeeds and produces static pages and `search-index.json`.
4. **Hardware Gate (when user authorizes `ps2rig` runs):** Boot a test title on physical PS2 hardware under both `-core=093` and `-core=093plus` and verify `-coredir=host:...`.
