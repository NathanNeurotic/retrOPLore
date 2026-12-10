# retrOPLore v1 handoff

## Resume from `ea3d278`

`main` and `feat/retroplore-v1` both contain the full implementation through `ea3d27863957094620f44a03db885fdd952df64e`. The feature branch was fast-forwarded into `main` and both branches were pushed. This handoff branch adds this note on top of that source snapshot.

The implementation lives in the regular Windows checkout at `C:\Users\natha\Github\retrOPLore`. Its tracked and untracked source status was clean, and Git listed only that checkout. The ignored `.superpowers/sdd/retroplore/` directory contains local task reports, diffs, and the final verification report. The seven implementation tasks and final fix wave are already captured in Git history. The final re-review confirmed the two core fixes and six other priority findings were addressed.

Start with the [design](docs/superpowers/specs/2026-12-10-retroplore-design.md), [implementation plan](docs/superpowers/plans/2026-12-10-retroplore.md), and [core and wire ABI documentation](docs/CORES.md). The loader packages 35 legacy core targets in one ELF, with `093` and `093plus` profiles. Keep their stock argument formats, the `0x00088000` core link address and minimum stack assertions, and per-file `-coredir=` fallbacks intact. The final fix wave covered the `imgdrv` sentinel scan in both cores, the short startup-name copy in `093`, the exit-path and `ExecPS2` argument bounds, SMB dual-layer probing, HDD idle conversion, `093plus` pre-wipe validation, and resident IOP module checks.

## Verification at the source snapshot

- All 31 host cases across four suites passed again on Windows under GCC and Clang with `-Wall -Wextra -Werror -pedantic -std=c99`, using the same six host sources as CI. The documentation build produced 10 pages and 51 search entries.
- The final local verification recorded a successful Windows `build.ps1` build and linker assertions for the bootstrap and both cores. The existing `dist/retrOPLore.elf` is 390,848 bytes and matches the packed file under `build-gcc/bin/`. SHA-256 `7e08d8ea96efb6f277443cdcab31f1f7454721689065d2e91f9969757cd63e8c`. The ELF is a local build output.

## Remaining work

1. **Restore Linux CI and artifact publication.** Both remote CI runs passed SDK installation and docs lint, then failed during `ps2build build -c ps2.yaml -o build-gcc --toolchain gcc`. The error is `target "retroplore": embed_irx: "ps2hdd" does not resolve to a built .irx/.elf (validate should have caught this)`. The host-test and ELF-upload steps were skipped. Start at `hdd:ps2hdd` in `ps2.yaml`. Compare the clean Linux SDK layout and alias resolution with the working Windows setup. The build logs and local executable report `ps2build v1.0.0`. Verify every embedded module, both compilers' host suites, and the uploaded `retrOPLore-gcc` artifact on the corrected head. [Main run](https://github.com/NathanNeurotic/retrOPLore/actions/runs/48651670815) · [Feature run](https://github.com/NathanNeurotic/retrOPLore/actions/runs/48651674757)
2. **Finish serving the documentation.** The publish workflow successfully wrote `gh-pages` at `389bd5350dd556a87c11c47e6a51d75f9331b145`. The public project root and getting-started URL returned HTTP 404 at handoff. Check the repository's Pages source, configure it to serve `gh-pages` from `/ (root)` if needed, then verify the public site and its download. [Publish run](https://github.com/NathanNeurotic/retrOPLore/actions/runs/48651671159) · [Pages settings](https://github.com/NathanNeurotic/retrOPLore/settings/pages)
3. **Validate on a physical PS2 when authorized.** Boot a test title on both `-core=093` and `-core=093plus`, and verify `-coredir=host:...` against the documented fallback behavior. Record backend and option coverage before treating the source snapshot as hardware-validated.
