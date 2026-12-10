# retrOPLore Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build `retrOPLore.elf`, a single drop-in PlayStation 2 external loader core embedding Official OPL `0.9.3` (`d3cf63262`) and final pre-newlib `0.9.3+` (`3dca735ec`) cores at `0x00088000`, with self-resolving USB (FAT32/exFAT -> raw LBAs), APA/HDL HDD, and SMBv1 bootstrap, per-file `-coredir=` overrides, host unit tests, and `RiptOPL`/`Launchstation`-style README/docs/GitHub Pages.

**Architecture:** One `ps2build` GCC project (`ps2.yaml`) builds two isolated legacy core trees (`cores/093/` and `cores/093plus/`) plus a bootstrap EE launcher (`loader/`) linked at `0x01000000`. Pure C host-testable modules (`cli.c`, `iso_meta.c`, `ioprp.c`, `patch_settings.c`, `argv_fmt.c`) handle parsing and binary patching, while PS2-side resolvers load temporary bootstrap drivers, pack the chosen legacy core into `0x00088000` / `0x00097000` (or `0x01C00000` for Mode 7), and jump via `ExecPS2`.

**Tech Stack:** C (EE/IOP + host unit tests), MIPS R5900/R3000A assembly, `ps2build` (`C:\Users\natha\AppData\Local\ps2build\ps2build.exe`, GCC default, `ps2pack`), Python 3 (`docs-site/build.py` + host test runner).

**Spec:** `docs/superpowers/specs/2026-12-10-retroplore-design.md`

## Global Constraints
- Both `eecore_093` and `eecore_093plus` MUST link at `ORIGIN = 0x00088000` with `ASSERT(_stack_size >= 0xC00)` up to `0x00097000`, compiled with `VMC + GSM + CHEAT` (`DISABLE_PATCHED_FUNCTIONS();` + `DISABLE_EXTRA_TIMERS_FUNCTIONS();` in `main.c`) and without `IGS`/`PADEMU`.
- Bootstrap `retrOPLore.elf` MUST link at `0x01000000` with linker `ASSERT(_ftext >= 0x01000000)` and `ASSERT(_end < 0x01C00000)` so it never overlaps low EE RAM (`0x00080000`-`0x00100000`) or Mode 7 high module storage (`0x01C00000`).
- Edits to `cores/093/` and `cores/093plus/` are restricted strictly to minimal modern-GCC/PS2SDK portability fixes; gameplay and driver logic (`cdvdman`, `cdvdfsv`, `mass_driver`, `atad`, `device-smb`, `SMSTCPIP`, `smap-ingame`, `udnl`) remain untouched.
- Fatal bootstrap errors print diagnostics plus `[ps2rig] exit=<code>`, hold error `GS_BGCOLOUR` ~1.5s only when `-dbc` is set, and return nonzero cleanly (no infinite halt).
- Preserve AFL v3.0 / upstream copyright headers, `LICENSE`, `CREDITS`, `docs/THIRD_PARTY_CREDITS.md`, and upstream provenance (`d3cf63262` and `3dca735ec`).
- Documentation (`README.md`, `docs/`, `docs-site/`) matches the `RiptOPL` / `Launchstation` / `POPSLoader` layout and badge style.

## Review Focus
1. **Fragmented or > 2 TB USB LBAs:** An LBA exceeding `0xFFFFFFFF`, > 10 UL parts, or a multi-extent USB file must fail fast with nonzero exit instead of truncating to 32 bits (pinned in Tasks 2 and 4).
2. **Missing/truncated `cdvdman_settings` marker or SMB string overflow:** `smb_prefix >= 32` bytes, `filename >= 80` bytes, non-`CD/`/`DVD/` SMB paths, or an unpatched IRX missing its marker must fail cleanly without out-of-bounds writes (pinned in Tasks 2 and 3).
3. **Invalid/conflicting CLI combinations:** `-hdpro` missing `-lba`/`-elf`/`-lba48`, SMB missing `-ip`/`-nm`/`-gw`, or invalid `-gc=` digits (`0`, `9`, letters) must fail fast with a clear error message (pinned in Task 2).
4. **Cross-profile `argv` wire ABI parity:** 8-field `-gsm=` on `093plus` must emit 11 fields (`0:0:0` tail); `gCheatList` must serialize as `0` on both profiles; `-logo` on `093` and `-gc=8` on `093plus` must warn-and-ignore without corrupting `argv` or `g_compat_mask` (pinned in Tasks 2 and 3).
5. **Bootstrap EE memory safety:** `retrOPLore.elf` linkfile must assert `_ftext >= 0x01000000` and `_end < 0x01C00000` so Mode 7 module storage at `0x01C00000` cannot overwrite the running bootstrap binary (pinned in Task 5).

---

### Task 1: Dual-Core Extraction (`cores/093` + `cores/093plus`) and `ps2.yaml` Core Build

**Files:**
- Create: `ps2.yaml`
- Create: `cores/093/{ee_core,modules}/...` (extracted via `git archive 0.9.3` from `c:\Users\natha\Github\Open-PS2-Loader`)
- Create: `cores/093plus/{ee_core,modules}/...` (extracted via `git archive 3dca735ec` from `c:\Users\natha\Github\Open-PS2-Loader`)
- Create: `cores/shared/IOPRP.img` (verified SHA-1 `ba958d63766435bbbadc5452f75f807d5dc6e287`)

**Interfaces:**
- Produces: Buildable `ps2.yaml` targets for all 15 `093` core binaries (`eecore_093`, `usb_cdvdman_093`, `hdd_cdvdman_093`, `hdd_hdpro_cdvdman_093`, `smb_cdvdman_093`, `cdvdfsv_093`, `usb_mcemu_093`, `hdd_mcemu_093`, `smb_mcemu_093`, `smstcpip_093`, `smap_ingame_093`, `smbinit_093`, `udnl_093`, `imgdrv_093`, `eesync_093`) and all 20 `093plus` core binaries (same set plus `resetspu_093plus`, `apemodpatch_093plus`, `cleareffects_093plus`, `f2techioppatch_093plus`, `iremsndpatch_093plus`).

- [ ] **Step 1: Extract `cores/093/` and `cores/093plus/` from `Open-PS2-Loader`**
  - Use `git archive --format=zip` + `Expand-Archive` for `0.9.3` (`d3cf63262`) and `3dca735ec` covering `ee_core`, `modules/iopcore`, `modules/mcemu`, `modules/network/{SMSTCPIP,smap-ingame,smbinit,common}`.
  - Copy `IOPRP.img` to `cores/shared/IOPRP.img` and verify SHA-1 equals `ba958d63766435bbbadc5452f75f807d5dc6e287`.
- [ ] **Step 2: Add `ASSERT(_stack_size >= 0xC00)` at `0x00088000` in both `ee_core/linkfile`s and apply minimal GCC/PS2SDK portability fixes**
  - Apply the verified `ee_core` fixes (`DISABLE_PATCHED_FUNCTIONS()`, `DISABLE_EXTRA_TIMERS_FUNCTIONS()`, `as_reg_compat.h`, `__NR_KExit`/`__NR__LoadExecPS2`/`__NR__ExecPS2`, `t_SifCmdHeader.psize`, `-std=gnu89`, `-fcommon`, remove duplicate `struct _iop_reset_pkt` in `093/ee_core/include/iopmgr.h`).
  - Apply minimal IOP compiler portability fixes across `cores/093/modules/` and `cores/093plus/modules/` matching upstream `Open-PS2-Loader` commits `bbf96903a`, `366109599`, and `4d8784119`.
- [ ] **Step 3: Write `ps2.yaml` for all 35 core targets and verify clean build**
  - Run: `C:\Users\natha\AppData\Local\ps2build\ps2build.exe build -c ps2.yaml -o build-gcc --toolchain gcc`
  - Expected: Exit code 0; every `093` and `093plus` ELF/IRX produced in `build-gcc/bin/`; both `eecore_093.map` and `eecore_093plus.map` show `_ftext = 0x00088000` and `_stack_size >= 0xC00`.
- [ ] **Step 4: Commit**
  - `git commit -m "feat: extract and build OPL 0.9.3 and 0.9.3+ cores via ps2build"`

---

### Task 2: CLI Parser (`loader/src/cli.c`) + Host Unit Tests

**Files:**
- Create: `loader/include/cli.h`, `loader/src/cli.c`
- Test: `tests/test_cli.c`, `tests/run_host_tests.ps1`

**Interfaces:**
- Produces:
  - `typedef enum { CORE_093 = 0, CORE_093PLUS = 1 } retroplore_core_t;`
  - `typedef enum { BSD_NONE = 0, BSD_USB, BSD_ATA, BSD_SMB } retroplore_bsd_t;`
  - `typedef struct { ... } retroplore_opts_t;`
  - `int retroplore_parse_cli(int argc, char **argv, retroplore_opts_t *out, char *errbuf, size_t errlen);`
  - `int retroplore_parse_smb_dvd_path(const char *dvd, int is_ul, const char *cli_prefix, char *out_prefix, size_t prefix_cap, uint8_t *out_media, char *out_filename, size_t fn_cap, char *errbuf, size_t errlen);`
  - `int retroplore_parse_pfs_path(const char *path, char *out_part, size_t part_cap, char *out_rel, size_t rel_cap);`

- [ ] **Step 1: Write failing host test suite `tests/test_cli.c` and `tests/run_host_tests.ps1`**
  - Verify defaults (`core = CORE_093PLUS`, `dma_mode = 0x44` UDMA4, `exit_path = "Browser"`, `smb_port = 445`).
  - Verify `-gc=1367` -> `0x65`; invalid `-gc=0`/`-gc=9`/`-gc=abc` fail.
  - Verify `-lba=` accepts 1..10 32-bit values and rejects 11 or `4294967296`.
  - Verify `-bsd=smb` without `-ip`/`-nm`/`-gw` fails; `/PS2/DVD/GAME.ISO` splits into `smb_prefix="PS2"`, `media=0x14`, `filename="GAME.ISO"`; non-`CD/`/`DVD/` or oversized strings fail.
  - Verify `-ul` strips `.00` from `ul.12345678.SLUS_200.62.00`.
  - Verify `-hdpro` requires `-lba=`, `-elf=`, and `-lba48=`.
  - Verify `hdd0:+OPL:pfs:/VMC/card.bin` and `pfs0:/VMC/card.bin` -> `part="+OPL"`, `rel="/VMC/card.bin"`.
  - Verify 8-field and 11-field `-gsm=`.
- [ ] **Step 2: Run host test runner to confirm failure**
  - Run: `powershell -File tests/run_host_tests.ps1`
  - Expected: FAIL.
- [ ] **Step 3: Implement `loader/include/cli.h` and `loader/src/cli.c`**
- [ ] **Step 4: Run host tests and confirm pass**
  - Run: `powershell -File tests/run_host_tests.ps1`
  - Expected: PASS.
- [ ] **Step 5: Commit**
  - `git commit -m "feat(loader): add CLI, SMB/UL, and APA path parser with host tests"`

---

### Task 3: Binary Patchers (`ioprp.c`, `patch_settings.c`) & Core Argv Formatters (`argv_fmt.c`) + Host Unit Tests

**Files:**
- Create: `loader/include/ioprp.h`, `loader/src/ioprp.c`
- Create: `loader/include/patch_settings.h`, `loader/src/patch_settings.c`
- Create: `loader/include/argv_fmt.h`, `loader/src/argv_fmt.c`
- Test: `tests/test_patch_and_argv.c`

**Interfaces:**
- Consumes: `retroplore_opts_t` from `loader/include/cli.h`; `struct cdvdman_settings_{common,usb,hdd,smb}` definitions.
- Produces:
  - `unsigned int retroplore_patch_ioprp(const void *base_ioprp, void *out_buf, size_t out_cap, const void *cdvdman, unsigned int cdvdman_size, const void *cdvdfsv, unsigned int cdvdfsv_size, const void *eesync, unsigned int eesync_size);`
  - `int retroplore_patch_cdvdman_settings(void *irx_buf, size_t irx_size, const void *settings, size_t settings_size);`
  - `int retroplore_format_093_argv(const retroplore_opts_t *opts, unsigned int mod_start, unsigned int mod_end, char *argv_out[6], char *pool, size_t pool_cap);`
  - `int retroplore_format_093plus_argv(const retroplore_opts_t *opts, unsigned int eeload_copy, unsigned int init_user_mem, unsigned int mod_start, unsigned int mod_end, char *argv_out[8], char *pool, size_t pool_cap);`

- [ ] **Step 1: Write failing tests `tests/test_patch_and_argv.c`**
- [ ] **Step 2: Run host tests to confirm failure**
- [ ] **Step 3: Implement `ioprp.c`, `patch_settings.c`, and `argv_fmt.c`**
- [ ] **Step 4: Run host tests and confirm pass**
- [ ] **Step 5: Commit**
  - `git commit -m "feat(loader): add IOPRP patcher, cdvdman_settings patcher, and 093/093plus argv formatters"`

---

### Task 4: ISO9660 Metadata Parser (`iso_meta.c`) and Storage Resolvers (`resolve_usb.c`, `resolve_hdd.c`, `resolve_smb.c`)

**Files:**
- Create: `loader/include/iso_meta.h`, `loader/src/iso_meta.c`
- Create: `loader/include/resolvers.h`, `loader/src/resolve_usb.c`, `loader/src/resolve_hdd.c`, `loader/src/resolve_smb.c`
- Test: `tests/test_iso_meta.c`

**Interfaces:**
- Consumes: `retroplore_opts_t`, `retroplore_parse_smb_dvd_path`.
- Produces:
  - `typedef int (*iso_read_sectors_fn)(void *ctx, uint32_t lsn, uint32_t count, void *buf);`
  - `int retroplore_probe_iso_meta(iso_read_sectors_fn reader, void *ctx, uint32_t total_sectors, char *out_startup, size_t startup_cap, uint8_t *out_media, uint32_t *out_layer1, uint8_t out_discid[5]);`
  - `int retroplore_resolve_usb(retroplore_opts_t *opts, void *settings_out, size_t settings_cap, char *errbuf, size_t errlen);`
  - `int retroplore_resolve_hdd(retroplore_opts_t *opts, void *settings_out, size_t settings_cap, char *errbuf, size_t errlen);`
  - `int retroplore_resolve_smb(retroplore_opts_t *opts, void *settings_out, size_t settings_cap, char *errbuf, size_t errlen);`

- [ ] **Step 1: Write failing host tests `tests/test_iso_meta.c`**
- [ ] **Step 2: Run host tests to confirm failure**
- [ ] **Step 3: Implement `iso_meta.c` and verify host tests pass**
- [ ] **Step 4: Implement PS2-side `resolve_usb.c`, `resolve_hdd.c`, and `resolve_smb.c`**
- [ ] **Step 5: Commit**
  - `git commit -m "feat(loader): add ISO9660 metadata parser and USB/HDD/SMB resolvers"`

---

### Task 5: Per-File Core Overrides (`coredir.c`), Dual Launchers (`launch_093.c`, `launch_093plus.c`), and `retrOPLore.elf` Build

**Files:**
- Create: `loader/linkfile` (`ORIGIN = 0x01000000`, `ASSERT(_ftext >= 0x01000000)`, `ASSERT(_end < 0x01C00000)`)
- Create: `loader/include/coredir.h`, `loader/src/coredir.c`
- Create: `loader/include/launch.h`, `loader/src/launch_093.c`, `loader/src/launch_093plus.c`, `loader/src/main.c`
- Modify: `ps2.yaml` (add `retroplore` EE target with `embed_irx` and `pack: true` -> `retrOPLore.elf`)

**Interfaces:**
- Consumes: `cli.h`, `ioprp.h`, `patch_settings.h`, `argv_fmt.h`, `resolvers.h`.
- Produces: Packed `retrOPLore.elf` in `build-gcc/bin/`, plus `coredir_resolve_blob(...)`.

- [ ] **Step 1: Implement `loader/linkfile` and `coredir.c`**
- [ ] **Step 2: Implement `launch_093.c`, `launch_093plus.c`, and `main.c`**
- [ ] **Step 3: Wire `retroplore` target in `ps2.yaml` and run full GCC build + host tests**
  - Run: `C:\Users\natha\AppData\Local\ps2build\ps2build.exe build -c ps2.yaml -o build-gcc --toolchain gcc`
  - Run: `powershell -File tests/run_host_tests.ps1`
- [ ] **Step 4: Commit**
  - `git commit -m "feat(loader): implement coredir overrides, 093/093plus launchers, and packed retrOPLore.elf"`

---

### Task 6: Phase 2 — VMC (`resolve_vmc.c`) and GSM Pass-Through Wiring

**Files:**
- Create: `loader/include/resolve_vmc.h`, `loader/src/resolve_vmc.c`
- Modify: `loader/src/main.c`, `loader/src/launch_093.c`, `loader/src/launch_093plus.c`, `ps2.yaml`
- Test: `tests/test_vmc_and_gsm.c`

**Interfaces:**
- Consumes: `retroplore_opts_t`, `retroplore_parse_pfs_path`, `mcemu` settings structures.
- Produces: `int retroplore_resolve_vmc(const retroplore_opts_t *opts, void *mcemu_irx, size_t mcemu_size, int *out_active_slots);`

- [ ] **Step 1: Write failing host tests `tests/test_vmc_and_gsm.c`**
- [ ] **Step 2: Run host tests to confirm failure**
- [ ] **Step 3: Implement `resolve_vmc.c` and wire VMC + GSM into `main.c`, `launch_093.c`, and `launch_093plus.c`**
- [ ] **Step 4: Run full `ps2build` GCC build and host test suite**
- [ ] **Step 5: Commit**
  - `git commit -m "feat(loader): wire legacy mcemu VMC resolution and GSM pass-through"`

---

### Task 7: Consistent README, Wiki/Docs, GitHub Pages Site, and CI Workflows

**Files:**
- Create: `README.md`, `CHANGELOG.md`, `docs/THIRD_PARTY_CREDITS.md`, `docs/CLI.md`, `docs/CORES.md`
- Create: `docs-site/build.py`, `docs-site/manifest.json`, `docs-site/static/assets/{style.css,app.js,orbs.js,favicon.svg}`, `docs-site/content/{index,getting-started,cli,cores,usb,hdd,smb,coredir,troubleshooting,credits}.html`
- Create: `.github/workflows/ps2build.yml`, `.github/workflows/pages.yml`

**Interfaces:**
- Produces: `python docs-site/build.py` outputs static GitHub Pages bundle with `search-index.json` matching `Launchstation/docs-site/` and `RiptOPL` visual/structural conventions.

- [ ] **Step 1: Author `README.md`, `CHANGELOG.md`, and `docs/`**
- [ ] **Step 2: Author `docs-site/` static site matching `Launchstation/docs-site/` structure and theme**
- [ ] **Step 3: Add `.github/workflows/ps2build.yml` and `.github/workflows/pages.yml`, then verify `python docs-site/build.py`**
- [ ] **Step 4: Commit**
  - `git commit -m "docs: add retrOPLore README, docs, GitHub Pages site, and CI workflows"`
