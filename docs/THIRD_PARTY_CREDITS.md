# Third-Party Credits and License Inventory

`retrOPLore` is licensed under the **Academic Free License version 3.0** ([LICENSE](../LICENSE)), matching upstream Open PS2 Loader. All original copyright headers, license texts, and contributor notices in [CREDITS](../CREDITS) remain intact.

## Upstream Core Foundation

| Component | Source & Provenance | License | Role in `retrOPLore` |
| --- | --- | --- | --- |
| Official Open PS2 Loader `0.9.3` | [ps2homebrew/Open-PS2-Loader](https://github.com/ps2homebrew/Open-PS2-Loader) commit `d3cf63262` (Oct 2015) | AFL-3.0 | Embedded `cores/093/` (`ee_core`, `cdvdman`, `cdvdfsv`, `mcemu`, `SMSTCPIP`, `smap-ingame`, `smbinit`, `udnl`, `imgdrv`, `eesync`) |
| Official Open PS2 Loader `0.9.3+` | [ps2homebrew/Open-PS2-Loader](https://github.com/ps2homebrew/Open-PS2-Loader) commit `3dca735ec` (May 2020) | AFL-3.0 | Embedded `cores/093plus/` (`ee_core`, `cdvdman`, `cdvdfsv`, `mcemu`, `SMSTCPIP`, `smap-ingame`, `smbinit`, `resetspu`, 4 IOP patch IRXs, `udnl`, `imgdrv`, `eesync`) |
| Shared `IOPRP.img` | [ps2homebrew/Open-PS2-Loader](https://github.com/ps2homebrew/Open-PS2-Loader) (SHA-1 `ba958d63766435bbbadc5452f75f807d5dc6e287`) | AFL-3.0 | Base IOP replacement image patched in memory by `loader/src/ioprp.c` |

## Open PS2 Loader Contributors (`CREDITS`)

- **HD Project 1.081 foundation:** Polo (`polo35580@hotmail.fr`)
- **USB Advance adaptation & UI:** Ifcaro (`taslokooo@gmail.com`)
- **CDVDMAN, CDVDFSV, CDDEV, DISCID & SMBMAN:** jimmikaelkael (`jimmikaelkael@wanadoo.fr`)
- **NETLOG and core fixes:** misfire (`misfire@xploderfreax.de`)
- **Main OPL developers:** Ifcaro, volca, jimmikaelkael, polo35, izdubar, hominem.te.esse, SP193
- **Other OPL developers:** BatRastard, crazyc, dlanor, doctorxyz (GSM), reprep, belek666, Maximus32, misfire
- **SMSUTILS, SMSMAP & SMSTCPIP:** Eugene Plotnikov
- **DEV9, ATAD & derived `cdvdman` code:** Marcus R. Brown (AFL-2.0)
- **DES encryption in `smbinit`:** Eric Young (`eay@mincom.oz.au`)
- **QA & OPL-CL:** RandQalan, yoshi314, EP, LocalH, lee4, El_Patas, ShaolinAssassin, algol, gledson999, jolek, zero35, icyson55

## Toolchain, SDK, and External Inspiration

| Project | Source | License | Role |
| --- | --- | --- | --- |
| [PS2SDK / ps2dev](https://github.com/ps2dev/ps2sdk) | `ps2build` SDK packages | AFL-2.0 (core) / component licenses | Bootstrap IRXs (`iomanx`, `filexio`, `bdm`, `bdmfs_fatfs`, `usbd`, `usbmass_bd`, `ps2dev9`, `ps2atad`, `ps2hdd`, `ps2fs`, `netman`, `smap`, `ps2ip-nm`, `ps2ips-iop`, `smbman`, `poweroff`), EE libraries, and the external MX4SIO transport `mx4sio_bd_mini.irx`. Its license ships as `modules/PS2SDK-LICENSE.txt`. |
| [PS2BUILD](https://git.techwritescode.dev/ps2/ps2build) | [techwritescode](https://github.com/techwritescode) and contributors | AFL-2.0 / world package licenses | `ps2.yaml` build system, GCC cross-toolchain, and `ps2pack` ELF packer |
| [Neutrino](https://github.com/ps2max32/neutrino) | [Rick Gaiser](https://github.com/rickgaiser) and contributors | AFL-3.0 | Inspiration for the headless CLI flag interface (`-bsd=`, `-dvd=`, `-elf=`, `-gc=`, `-mc0=`, `-mc1=`, `-logo`, `-dbc`, `-exit=`); no Neutrino source code is linked into `retrOPLore` |
| [Launchstation](https://github.com/NathanNeurotic/Launchstation) & [RiptOPL](https://github.com/NathanNeurotic/RiptOPL) | [NathanNeurotic](https://github.com/NathanNeurotic) | Reference only | Documentation theme, static site generator pattern, and badge conventions |
