<p align="center">
  <img src="docs-site/static/assets/retroplore-logo.svg" alt="retrOPLore: Legacy OPL 0.9.3 and 0.9.3+ External Loader Core" width="640">
</p>

# retrOPLore

**A standalone PlayStation 2 external loader core embedding Official Open PS2 Loader `0.9.3` (`d3cf63262`) and final pre-newlib `0.9.3+` (`3dca735ec`) at `0x00088000`.**

Based on [Open PS2 Loader](https://github.com/ps2homebrew/Open-PS2-Loader) · Copyright 2009, Ifcaro &amp; jimmikaelkael<br>
Licensed under Academic Free License version 3.0 ([LICENSE](LICENSE))<br>
Built with [PS2BUILD](https://git.techwritescode.dev/ps2) (`GCC`)

[![CI](https://github.com/NathanNeurotic/retrOPLore/actions/workflows/ps2build.yml/badge.svg)](https://github.com/NathanNeurotic/retrOPLore/actions/workflows/ps2build.yml)
[![Pages](https://github.com/NathanNeurotic/retrOPLore/actions/workflows/pages.yml/badge.svg)](https://github.com/NathanNeurotic/retrOPLore/actions/workflows/pages.yml)
[![License: AFL-3.0](https://img.shields.io/badge/License-AFL--3.0-skyblue?style=flat&labelColor=navy&logo=opensourceinitiative&logoColor=white)](LICENSE)
![Platform](https://img.shields.io/badge/Platform-PlayStation%202-skyblue?style=flat&labelColor=navy&logo=playstation2&logoColor=white)
![SDK](https://img.shields.io/badge/SDK-ps2build-skyblue?style=flat&labelColor=navy)
![Toolchain](https://img.shields.io/badge/Toolchain-GCC-skyblue?style=flat&labelColor=navy)
![Repo Size](https://img.shields.io/github/repo-size/NathanNeurotic/retrOPLore?style=flat&labelColor=navy&color=skyblue&logo=github&label=Repo%20Size)

![Last Commit](https://img.shields.io/github/last-commit/NathanNeurotic/retrOPLore?style=flat&labelColor=navy&color=skyblue&logo=git&logoColor=white&label=Last%20Commit)
![Contributors](https://img.shields.io/github/contributors/NathanNeurotic/retrOPLore?style=flat&labelColor=navy&color=skyblue&logo=github&label=Contributors)
[![Open Issues](https://img.shields.io/github/issues/NathanNeurotic/retrOPLore?style=flat&labelColor=navy&color=skyblue&logo=github&label=Open%20Issues)](https://github.com/NathanNeurotic/retrOPLore/issues)
[![Stars](https://img.shields.io/github/stars/NathanNeurotic/retrOPLore?style=flat&labelColor=navy&color=skyblue&logo=github&label=Stars)](https://github.com/NathanNeurotic/retrOPLore/stargazers)

![Backends](https://img.shields.io/badge/Backends-USB%20%C2%B7%20ATA%20%C2%B7%20SMB%20%C2%B7%20MX4SIO-2ea043?style=flat&labelColor=0b3d18)
![Cores](https://img.shields.io/badge/Cores-OPL%200.9.3%2B%20%C2%B7%20OPL%200.9.3-2ea043?style=flat&labelColor=0b3d18)
![VMC](https://img.shields.io/badge/VMC-mcemu%20%C2%B7%20FAT32%20%C2%B7%20exFAT%20%C2%B7%20APA-2ea043?style=flat&labelColor=0b3d18)

[![Discord](https://img.shields.io/discord/1275875800318476381?style=flat&logo=discord)](https://tinyurl.com/PS2SPACE)
[![Documentation](https://img.shields.io/badge/Documentation-retrOPLore-skyblue?style=flat&logo=githubpages&logoColor=white&labelColor=navy)](https://nathanneurotic.github.io/retrOPLore/)
[![CLI Reference](https://img.shields.io/badge/Docs-CLI%20Reference-skyblue?style=flat&labelColor=navy)](docs/CLI.md)
[![Cores Guide](https://img.shields.io/badge/Docs-Cores%20%26%20Memory-skyblue?style=flat&labelColor=navy)](docs/CORES.md)
[![Changelog](https://img.shields.io/badge/Changelog-Rolling-skyblue?style=flat&labelColor=navy)](CHANGELOG.md)

> [!WARNING]
> **Pending Hardware Validation:** `retrOPLore.elf` builds with `ps2build` GCC and passes the host unit tests (4 C99 suites under both `gcc` and `clang -pedantic -std=c99`). Physical PlayStation 2 console validation has not run yet.

[Documentation](https://nathanneurotic.github.io/retrOPLore/) · [CLI Reference](docs/CLI.md) · [Cores Guide](docs/CORES.md) · [Changelog](CHANGELOG.md) · [Credits](docs/THIRD_PARTY_CREDITS.md) · [Report an issue](https://github.com/NathanNeurotic/retrOPLore/issues)

- [Overview](#overview)
- [Quick Start](#quick-start)
- [Core Selection (`093plus` vs `093`)](#core-selection-093plus-vs-093)
- [Per-File `-coredir=` Overrides](#per-file--coredir-overrides)
- [Build from Source](#build-from-source)
- [Known Limitations](#known-limitations)
- [Credits and License](#credits-and-license)

## Overview

`retrOPLore` packages two legacy Open PS2 Loader in-game cores into a single drop-in ELF (`retrOPLore.elf`):

- **`093plus` (default):** Final pre-newlib Official OPL `0.9.3+` ([`3dca735ec`](https://github.com/ps2homebrew/Open-PS2-Loader/tree/3dca735ec), May 2020) with `resetspu.irx`, 4 per-game IOP patch IRXs, 83 EE game patch entries, `initLoadExecPS2` / `initInitializeUserMemory` kernel hooks, and pre-BDM monolithic `cdvdman` drivers.
- **`093`:** Official OPL `0.9.3` ([`d3cf63262`](https://github.com/ps2homebrew/Open-PS2-Loader/tree/d3cf63262), Oct 2015) with inline SPU reset, 52 EE game patch entries, Mode 8 (`Hide DEV9`), and original `0.9.3` IOP reset/module behavior.

Modern OPL (`v1.1.0+` and [RiptOPL](https://github.com/NathanNeurotic/RiptOPL)) moved `ee_core` down to `0x00084000`, replaced the zero-BDM monolithic USB driver (`mass_driver.c`) with the BDM stack, and dropped Mode 7 high module storage (`0x01C00000`). Keeping `0.9.3` and pre-newlib `0.9.3+` in one headless Neutrino-style external ELF lets frontends such as RiptOPL, Launchstation, NHDDL, and wLaunchELF launch legacy-sensitive titles without bloating their own binaries.

Both `eecore_093` and `eecore_093plus` link at `0x00088000` with `VMC + GSM + CHEAT` compiled in (`IGS` and `PADEMU` omitted). The linker enforces at least `0xC00` bytes of stack headroom below `0x00097000`. The bootstrap loader links at `0x01000000` and asserts `_end < 0x01C00000` to leave space for Mode 7 module storage.

## Quick Start

Extract the rolling `retrOPLore.zip` and copy `retrOPLore.elf` to a device your PS2 launcher can read. The ELF contains both cores. The archive also includes the external MX4SIO driver, `docs/index.html`, license files, and credits. [Download retrOPLore.zip](https://github.com/NathanNeurotic/retrOPLore/releases/download/rolling/retrOPLore.zip)

Invoke `retrOPLore.elf` from a launcher or script using Neutrino-style CLI flags.

For a console smoke test, use the separate [USB test kit](https://github.com/NathanNeurotic/retrOPLore/releases/download/rolling/retrOPLore-usb-test.zip). It includes a launcher, a homebrew ISO, and editable examples. See the [frontend handoff guide](docs/FRONTENDS.md) and the [complete argument reference](docs/CLI.md) for integration.

### USB ISO (FAT32 or exFAT)

Bootstrap drivers (`usbd`, `bdm`, `usbmass_bd`, `bdmfs_fatfs`) resolve contiguous single-extent LBAs and probe `SYSTEM.CNF` / DVD9 Layer 1 metadata, then wipe low EE RAM and reset the IOP into the zero-BDM `usb_cdvdman` driver:

```sh
retrOPLore.elf -bsd=usb -dvd=mass:/DVD/SLUS_200.62.ISO
```

Pre-resolved fast path (skips bootstrap USB filesystem mounting):

```sh
retrOPLore.elf -bsd=usb -lba=123456 -elf=SLUS_200.62 -media=dvd
```

USBExtreme split parts (`ul.<CRC>.<GameID>.00` .. `.09`, up to 10 parts):

```sh
retrOPLore.elf -bsd=usb -ul -dvd=mass:/ul.AABBCCDD.SLUS_200.62
```

### MX4SIO ISO (experimental)

Put a contiguous ISO on the MX4SIO card. Keep the release's `modules/` directory on a device the loader can already read, such as a USB drive, a physical memory card, or an active PS2Link `host:` device.

```sh
retrOPLore.elf -core=093plus -bsd=mx4sio -dvd=mx4sio:/DVD/SLUS_200.62.ISO -moddir=mass:/retrOPLore/modules
```

Use `-core=093` to select the other bundled core. Use a physical memory card for saves. This path requires a plain ISO in one contiguous extent and still needs a console test.

### Internal APA / HDL HDD

Resolve an HDLoader partition by name (`hdl:<partition>`) or pass its APA header LBA directly:

```sh
retrOPLore.elf -bsd=ata -dvd=hdl:PP.HDL.GAME -gc=7 -mc0=hdd0:+OPL:pfs:/VMC/SLUS_200.62_0.bin
```

### SMBv1 Network Share

SMBv1 requires static PS2 IP configuration (`-ip=`, `-nm=`, `-gw=`) and an OPL `CD/` or `DVD/` folder layout (or `-ul` root layout):

```sh
retrOPLore.elf -bsd=smb -dvd=/DVD/SLUS_200.62.ISO \
  -smb-ip=192.168.1.10 -smb-share=PS2SMB -smb-user=guest \
  -ip=192.168.1.50 -nm=255.255.255.0 -gw=192.168.1.1
```

See [docs/CLI.md](docs/CLI.md) for every flag, limit, and validation rule.

## Core Selection (`093plus` vs `093`)

Pass `-core=093plus` (default) or `-core=093`:

| Feature | `093plus` (`3dca735ec`) | `093` (`d3cf63262`) |
| --- | --- | --- |
| Upstream base | May 2020 (pre-newlib, pre-BDM) | Oct 2015 (v0.9.3 release) |
| EE link range | `0x00088000`..`0x00097000` | `0x00088000`..`0x00097000` |
| Low EE RAM wipe | `0x00084000`..`0x00100000` | `0x00082000`..`0x00100000` |
| Mode 7 (`0x01C00000`) | Supported (`-gc=7`) | Supported (`-gc=7`) |
| Mode 8 (`Hide DEV9`) | Logged and ignored | Supported (`-gc=8`) |
| `-logo` (`rom0:PS2LOGO`) | Supported | Logged and ignored |
| `-gsm=` fields | 8 or 11 (unsigned `dx`/`dy` parser) | 8 (signed `dx`/`dy` parser) |
| SPU reset | `resetspu.irx` | Inline in `ee_core` |
| IOP patches | `cleareffects`, `apemodpatch`, `f2techioppatch`, `iremsndpatch` | None |
| EE game patch table | 83 entries + Bink/MPEG skip | 52 entries |

See [docs/CORES.md](docs/CORES.md) for the complete memory map, kernel patches, and wire ABI breakdown.

## Per-File `-coredir=` Overrides

Pass `-coredir=<path>` to override any embedded ELF or IRX binary at runtime without rebuilding `retrOPLore.elf`. Supported devices are `host:`, `mass:` / `mass0:`, `hdd0:<part>:pfs:/...`, `pfs0:/...` (defaults to `hdd0:+OPL`), `smb:`, `mc0:`, and `mc1:`.

Files inside the override directory use flat upstream names (`ee_core.elf`, `usb_cdvdman.irx`, `udnl.irx`, `usb_mcemu.irx`, and so on). Any file not present in `-coredir=` falls back to the embedded copy, so you can drop in a single GCC 3.2.3-compiled binary for A/B hardware testing.

## Build from Source

`retrOPLore` builds with [PS2BUILD](https://git.techwritescode.dev/ps2) (`--toolchain gcc`) via [ps2.yaml](ps2.yaml) and [build.ps1](build.ps1).

### Full PS2 Build (Windows PowerShell)

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

This invokes `ps2build build -c ps2.yaml -o build-gcc --toolchain gcc`, compiles both legacy cores and the bootstrap loader, writes `dist/retrOPLore.elf`, and stages the external MX4SIO driver and its license in `dist/modules/`.

### Host Unit Tests

Host tests require `gcc` or `clang` on `PATH` and run without the PS2 SDK:

```powershell
powershell -ExecutionPolicy Bypass -File tests/run_host_tests.ps1
```

All 4 suites (`test_cli` 11/11, `test_iso_meta` 5/5, `test_patch_and_argv` 8/8, `test_vmc_and_gsm` 8/8) compile under `-Wall -Wextra -Werror -std=c99` and pass cleanly under both `gcc` and `clang -pedantic -std=c99`.

### Offline Documentation Site

Build the static documentation site with Python 3:

```sh
python docs-site/build.py
```

## Known Limitations

- **Pending PS2 hardware validation:** The build, linker assertions, and host unit tests pass. On-console validation is pending.
- **USB 32-bit LBA limit:** Legacy `usb_cdvdman` stores 32-bit sector LBAs (`u32 LBAs[10]`). Fragmented ISOs, files with LBAs above `0xFFFFFFFF` (> 2 TB), and `-ul` images exceeding 10 parts fail fast with a nonzero exit code.
- **No DHCP in v1:** `-bsd=smb` requires explicit static `-ip=`, `-nm=`, and `-gw=`.
- **OPL SMB folder layout:** `device-smb.c` is unmodified and expects `CD/<file>` or `DVD/<file>` (with optional `-smb-prefix=`) or `-ul` root naming.
- **`-dma=` parser vs runtime:** `-dma=` parses `mdma0..2` and `udma0..4` (default `udma4`), but the standalone loader does not bundle `xhdd.irx` ATAD pre-init or issue `HDIOC_SETMODE` during bootstrap.
- **`093plus` GSM signed offset quirk:** Upstream `093plus` `ee_core` parses `dx`/`dy` with `_strtoui`, converting negative offsets to large unsigned integers (`093` uses signed `_strtoi`).
- **Same-device VMC without auto-creation:** `-mc0=` / `-mc1=` images must already exist on the active `-bsd=` device (`-hdpro` skips VMC); missing, fragmented, or cross-device cards log a warning and boot without VMC.

## Credits and License

`retrOPLore` is licensed under the Academic Free License version 3.0 ([LICENSE](LICENSE)), preserving all upstream copyright headers and notices in [CREDITS](CREDITS).

See [docs/THIRD_PARTY_CREDITS.md](docs/THIRD_PARTY_CREDITS.md) for full attribution covering Official Open PS2 Loader (`0.9.3` / `0.9.3+`), Ifcaro, jimmikaelkael, polo35, sp193, misfire, Eugene Plotnikov, Marcus R. Brown, Eric Young, the PS2SDK / ps2dev contributors, Neutrino CLI inspiration, and the PS2BUILD SDK.
