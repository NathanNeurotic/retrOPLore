#!/usr/bin/env python3
"""Package the launcher, packed loader, and original homebrew test disc."""

import argparse
from io import BytesIO
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

import pycdlib


def main():
    source = Path(__file__).resolve().parent
    root = source.parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", type=Path, default=root / "build-gcc/usb-test-launcher/bin")
    parser.add_argument("--loader", type=Path, default=root / "dist/retrOPLore.elf")
    parser.add_argument("--modules", type=Path, default=root / "dist/modules")
    parser.add_argument("--out", type=Path, default=root / "dist/retrOPLore-usb-test.zip")
    args = parser.parse_args()

    files = {
        "RETROTEST.elf": (args.bin / "RETROTEST.elf").read_bytes(),
        "retrOPLore.elf": args.loader.read_bytes(),
    }
    for name in ("ARGS.TXT", "README.md"):
        files[name] = (source / name).read_bytes()
    for name in ("LICENSE", "CREDITS"):
        files[name] = (root / name).read_bytes()
    for name in ("CLI.md", "FRONTENDS.md"):
        files["docs/" + name] = (root / "docs" / name).read_bytes()
    for name in ("mx4sio_bd_mini.irx", "PS2SDK-LICENSE.txt"):
        files["modules/" + name] = (args.modules / name).read_bytes()
    for example in sorted((source / "examples").glob("*.TXT")):
        files["examples/" + example.name] = example.read_bytes()

    system_cnf = b"BOOT2 = cdrom0:\\SLUS_999.99;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n"
    probe = (args.bin / "iso_probe.elf").read_bytes()
    disc = BytesIO()
    iso = pycdlib.PyCdlib()
    iso.new(interchange_level=1, vol_ident="RETROPROBE")
    try:
        iso.add_fp(BytesIO(system_cnf), len(system_cnf), iso_path="/SYSTEM.CNF;1")
        iso.add_fp(BytesIO(probe), len(probe), iso_path="/SLUS_999.99;1")
        iso.write_fp(disc)
    finally:
        iso.close()

    args.out.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.out, "w", ZIP_DEFLATED) as archive:
        for name, data in files.items():
            archive.writestr("RETROPLORE/" + name, data)
        archive.writestr("CD/RETROTEST.ISO", disc.getvalue())
    print(args.out.resolve())


if __name__ == "__main__":
    main()
