# retrOPLore USB test launcher

1. Extract the test ZIP at the root of a FAT32 USB drive. Keep `RETROTEST.elf`, the packed `retrOPLore.elf`, and `ARGS.TXT` together in `RETROPLORE/`. Use one USB drive so it mounts as `mass0:`.
2. In wLaunchELF or Launchstation's file browser, run `mass:/RETROPLORE/RETROTEST.elf`. It boots the bundled homebrew image `CD/RETROTEST.ISO`. The screen should read `RETROPLORE TEST ISO BOOTED`.
3. In `RETROPLORE/ARGS.TXT`, set `-core=093` and repeat. The default `-core=093plus` gives you the baseline against the same disc image.
4. To test your own title, put its ISO under `DVD/` or `CD/` at the root of the drive and set the exact filename on the `-dvd=` line. The image must occupy one contiguous extent. Spaces in a filename stay on the same line without quotes.

```text
-bsd=usb
-dvd=mass0:/CD/RETROTEST.ISO
-core=093plus
-dbc
```

`-dbc` enables debug colors. The launcher displays an error before handoff if it cannot read the files. After `Starting retrOPLore`, the loader handles ISO setup and launches the selected core. A failure at that stage is best investigated with an EE console log.

Copy an example from `RETROPLORE/examples/` over `ARGS.TXT` to try an original 0.9.3 boot, a USB DVD image, an internal APA/HDL installation, or an SMBv1 share. Keep the launcher and `ARGS.TXT` on USB. Edit the image, partition, or network values for your setup. The kit includes the [full argument reference](docs/CLI.md) and the [frontend handoff contract](docs/FRONTENDS.md).

For the experimental MX4SIO test, copy `CD/RETROTEST.ISO` to the same path on the MX4SIO card as one contiguous file. Copy `RETROPLORE/examples/MX4SIO.TXT` over `RETROPLORE/ARGS.TXT` on USB. Keep `RETROPLORE/modules/` on USB so the loader can read the MX4SIO driver before it mounts the card. Run `RETROTEST.elf` from USB and look for the same boot marker. Repeat with `-core=093`. Use a physical memory card for game saves.

## How the handoff works

NHDDL scans for games and launches Neutrino with the selected storage and game arguments. Here `RETROTEST.elf` reads those arguments from `ARGS.TXT`; `retrOPLore.elf` resolves the game and boots the selected legacy OPL core. A frontend integrating retrOPLore can likewise pass the ELF path as `argv[0]`, followed by switches such as `-bsd=usb`, `-dvd=mass0:/DVD/GAME.ISO`, and `-core=093plus`. Stock NHDDL finds `neutrino.elf` by name and passes Neutrino-specific options such as `-qb`. To integrate retrOPLore with NHDDL, add a retrOPLore target and emit its supported arguments for the selected backend.

The launcher and probe are a separate ps2build project. From the retrOPLore checkout run `ps2build build -c tools/usb-test-launcher/ps2.yaml -o build-gcc/usb-test-launcher --toolchain gcc`. With the packed ELF and staged modules from `build.ps1` in `dist/` and the Python `pycdlib` package installed, run `python tools/usb-test-launcher/package.py` to create `dist/retrOPLore-usb-test.zip`.
