# Cores, Memory Map, and Wire ABI

`retrOPLore` embeds two isolated legacy Open PS2 Loader cores compiled from unmodified gameplay/driver logic (aside from minimal GCC 15 / PS2SDK portability fixes) and linked at `0x00088000`.

## Upstream Provenance

| Attribute | `093plus` (Default) | `093` |
| --- | --- | --- |
| Upstream repo | `Open-PS2-Loader` | `Open-PS2-Loader` |
| Upstream commit | `3dca735ec` (May 2020, pre-newlib) | `d3cf63262` (Oct 2015, v0.9.3) |
| `ps2.yaml` targets | 21 targets (`eecore_093plus` + 20 IRXs) | 16 targets (`eecore_093` + 15 IRXs) |
| Compile flags | `VMC + GSM + CHEAT` (`IGS`/`PADEMU` omitted) | `VMC + GSM + CHEAT` (`IGS` omitted) |
| `ee_core` `_ftext` | `0x00088000` | `0x00088000` |
| `ee_core` `_end_bss` | `0x000959fc` (`55,804` bytes used) | `0x000959fc` (`55,804` bytes used) |
| `ee_core` `_stack_size` | `0x00001604` (`5,636` bytes to `0x00097000`) | `0x00001604` (`5,636` bytes to `0x00097000`) |
| Low EE RAM wipe | `0x00084000`..`0x00100000` | `0x00082000`..`0x00100000` |
| SPU reset | External `resetspu.irx` | Inline in `ee_core/src/spu.c` |
| IOP pre-wipe helper | `cleareffects.irx` executed before wipe | None |
| Per-game IOP patches | `apemodpatch`, `f2techioppatch`, `iremsndpatch` | None |
| EE `patch_list` entries | 83 entries + Bink/MPEG video skip | 52 entries |
| Kernel hooks | `initLoadExecPS2` + `initInitializeUserMemory` | Inline `ee_core` kernel hooks |
| Special module placement | `SLUS_209.77` / `SLPM_656.32` at `0x01FC7000` | Standard `0x00097000` (or Mode 7) |
| Startup ELF path | Full `cdrom0:\<path>;1` (`argv[6]`/`argv[7]`) | Root `cdrom0:\<11-char>;1` only (`argv[2]`, ignores subdirs) |
| Mode 8 (`Hide DEV9`) | Logged and ignored (`compat_mask & 0x7Fu`) | Supported |
| `-logo` (`rom0:PS2LOGO`) | Supported (`argv[6] = rom0:PS2LOGO`) | Logged and ignored |

---

## EE Memory Map

```text
0x00000000 - 0x00081FFF   EE Kernel & Syscalls
0x00082000 - 0x00087FFF   Wiped before handoff (093 wipes from 0x00082000; 093plus from 0x00084000)
0x00088000 - 0x000959FC   eecore_093plus / eecore_093 (.text .. .bss)
0x000959FC - 0x00097000   ee_core stack (5,636 B on each core; ASSERT(_stack_size >= 0xC00))
0x00097000 - 0x00FFFFFF   ModuleStorage (default; up to 0x01000000)
0x01000000 - _end        retrOPLore.elf bootstrap (ASSERT(_end < 0x01C00000))
0x01C00000 - (RAM - 16K)  Mode 7 High ModuleStorage (-gc=7)
0x01FC7000                093plus special ModuleStorage for SLUS_209.77 & SLPM_656.32
```

Because `retrOPLore.elf` links at `0x01000000` and asserts `_end < 0x01C00000`, wiping `0x00082000..0x00100000`, copying `ee_core` to `0x00088000`, and packing `ModuleStorage` at either `0x00097000` or `0x01C00000` never corrupts the running bootstrap loader before `ExecPS2`.

---

## Embedded Core Targets (`ps2.yaml`)

### Shared Assets
- `cores/shared/IOPRP.img` (244 bytes on disk; SHA-1 `ba958d63766435bbbadc5452f75f807d5dc6e287`). `retroplore_patch_ioprp()` replaces `CDVDMAN`, `CDVDFSV`, and `EESYNC` entries while preserving other ROMDIR entries and 16-byte alignment padding.
- `usbd.irx` from PS2SDK (export slots #4, #6, #7, #9, #10, #11, #12 match legacy `device-usb.c`).

### `093` Core Binaries (16 targets)
- `eecore_093` (`ee_core.elf`)
- `usb_cdvdman_093`, `bdm_cdvdman_093`, `hdd_cdvdman_093`, `hdd_hdpro_cdvdman_093`, `smb_cdvdman_093`
- `cdvdfsv_093`, `udnl_093`, `imgdrv_093`, `eesync_093`
- `usb_mcemu_093`, `hdd_mcemu_093`, `smb_mcemu_093`
- `smstcpip_093`, `smap_ingame_093`, `smbinit_093`

### `093plus` Core Binaries (21 targets)
- All 16 equivalents (`*_093plus`) plus:
  - `resetspu_093plus` (`resetspu.irx`, loaded after `imgdrv.irx`)
  - `cleareffects_093plus` (`cleareffects.irx`, executed on IOP before low-RAM wipe)
  - `iremsndpatch_093plus` (`iremsndpatch.irx`, loaded for `SLUS_205.61`, `SLES_513.01`, `SLPS_251.13`)
  - `apemodpatch_093plus` (`apemodpatch.irx`, loaded for `SLES_535.08`)
  - `f2techioppatch_093plus` (`f2techioppatch.irx`, loaded for `SLUS_204.13`, `SLES_504.46`, `SLES_506.08`)

---

## External MX4SIO Transport

With `-bsd=mx4sio`, the loader stages `mx4sio_bd_mini.irx` from `-moddir=` before resolving the ISO. It passes the selected raw device ID, driver name, start LBA, and disc size to the profile's `bdm_cdvdman`. That module provides the BDM callbacks. The EE core loads the staged transport after each IOP reset. Both profiles use their original `USB_MODE` argument so the argument format stays the same.

## `ee_core` `argv` Wire ABI

`loader/src/argv_fmt.c` emits the exact `argv` arrays expected by stock `093` and `093plus` `ee_core` binaries so genuine GCC 3.2.3 `-coredir=` overrides work drop-in:

### `093` Wire Layout (`argc = 5`)
- `argv[0]`: `"<MODE> <DisableDebug> <ExitPath> <HDDSpindown> <IP> <NM> <GW> <EthMode> 0 <EnableGSM>"`
- `argv[1]`: `"<ModStorageStart> <ModStorageEnd>"`
- `argv[2]`: `"<GameID>"` (bare root filename without `cdrom0:\` or `;1`, max 11 chars; `093` always builds `cdrom0:\<11-char>;1` and cannot launch subdirectory ELFs)
- `argv[3]`: `"<CompatMask>"` (`0..255`)
- `argv[4]`: `"0"` when GSM is off, or 8 space-separated fields `"<interlace> <mode> <ffmd> <display> <syncv> <smode2> <dx> <dy>"`

### `093plus` Wire Layout (`argc = 7`, or `8` with `-logo`)
- `argv[0]`: Same 10-token config string as `093` (`gCheatList` serialized as `0`)
- `argv[1]`: `"<eeloadCopy> <initUserMemory>"` (addresses returned by kernel pattern scan in `launch_093plus.c`)
- `argv[2]`: `"<ModStorageStart> <ModStorageEnd>"`
- `argv[3]`: `"<GameID>"` (bare startup name, max 11 chars)
- `argv[4]`: `"<CompatMask>"` (`compat_mask & 0x7Fu`)
- `argv[5]`: `"0"` when GSM is off, or 11 space-separated fields `"<interlace> <mode> <ffmd> <display> <syncv> <smode2> <dx> <dy> <k576p> <dxdy> <fieldfix>"`
- `argv[6]`: `"rom0:PS2LOGO"` (if `-logo`) or normalized `"cdrom0:\<path>;1"`
- `argv[7]`: normalized `"cdrom0:\<path>;1"` (only when `-logo` is set)

---

## Kernel Patching (`093plus`)

`launch_093plus.c` enters EE kernel mode (`DI()`, `ee_kmode_enter()`) and scans `0x80001000..0x80030000` verbatim from OPL `3dca735ec`:
1. `initLoadExecPS2`: Patches the kernel `LoadExecPS2` EELOAD copy target to `0x00088000` (`eecore_093plus` entry) so game `LoadExecPS2` calls re-enter `ee_core`.
2. `initInitializeUserMemory`: Adjusts the user memory start address to `ModStorageEnd` so `ee_core` and packed IOP modules stay protected.

---

## Using `-coredir=` for GCC 3.2.3 A/B Testing

To verify whether a difference in behavior comes from the modern GCC 15 build vs original GCC 3.2.3 `ee_core` / IRXs:

1. Place one or more stock binaries (for example `ee_core.elf` or `usb_cdvdman.irx`) in `mass:/retroplore_test/` or a `host:` folder.
2. Launch `retrOPLore.elf` with `-coredir=mass:/retroplore_test` (or `-coredir=host:`).
3. Watch console stdout for `coredir: loaded override '<path>' (<size> bytes)`. Any module not found in `-coredir=` falls back cleanly to the embedded binary.
