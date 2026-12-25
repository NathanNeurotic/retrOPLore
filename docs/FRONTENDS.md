# Launching retrOPLore from a frontend

Install the packed `retrOPLore.elf` where your frontend can read it. Both legacy OPL cores and their default runtime modules are embedded. The frontend selects the title and prepares the arguments. retrOPLore resolves game metadata, configures storage, and starts the selected core.

## Try it before integrating

Extract the [USB test kit](https://github.com/NathanNeurotic/retrOPLore/releases/download/rolling/retrOPLore-usb-test.zip) to a FAT32 drive and start `mass:/RETROPLORE/RETROTEST.elf` from wLaunchELF or Launchstation. The bundled ISO should display `RETROPLORE TEST ISO BOOTED`. Change `-core=093plus` to `-core=093` in `RETROPLORE/ARGS.TXT` for an A/B check. The examples directory also has ready-to-edit USB DVD, APA/HDL, and SMBv1 setups.

## Passing arguments

Pass the loader path as `argv[0]`. Pass each switch in its own string, including any spaces in its value. Keep at most 15 strings and 256 bytes of NUL-terminated string data, including the executable path. A frontend that uses an intermediate ELF loader must also count the child loader's arguments against its own ExecPS2 budget. Report a capacity error instead of truncating or dropping a setting. Validate the selected backend before shutting down frontend services.

```text
argv[0] = mass0:/RETROPLORE/retrOPLore.elf
argv[1] = -bsd=usb
argv[2] = -dvd=mass0:/DVD/My Game.iso
argv[3] = -core=093plus
argv[4] = -gc=17
```

NHDDL locates Neutrino and builds its arguments from the selected game. A frontend can use the same pattern with a retrOPLore-specific argument builder. Neutrino flags such as `-qb` and `-bsdfs=` are outside the retrOPLore CLI.

## Mapping game sources and settings

| Frontend source | Launch arguments | Requirements |
| --- | --- | --- |
| USB ISO | `-bsd=usb -dvd=mass0:/DVD/GAME.ISO` | The USB device must be `mass0:` in the loader. The image must be contiguous and fit the 32-bit sector range. Use `CD/` for CD titles. |
| USBExtreme split | `-bsd=usb -ul -dvd=mass0:/ul.CRC.GAMEID` | Each part must be contiguous. |
| MX4SIO (experimental) | `-bsd=mx4sio -dvd=mx4sio:/DVD/GAME.ISO -moddir=mass:/RETROPLORE/modules` | Use one contiguous ISO and a physical memory card for saves. Keep the IRX on a device the bootstrap can already read. |
| Internal APA HDL | `-bsd=ata -dvd=hdl:PP.HDL.GAME` | Pass the APA partition name. The normal lookup reads startup and media from the HDL header. |
| SMBv1 share | `-bsd=smb -dvd=/DVD/GAME.ISO` with share and static IP switches | The launch session must support SMBv1. A frontend may browse over a different protocol, but the loader still needs working SMBv1 access to that same file. |

Expose two per-game core choices, `093` and `093plus`. Store retrOPLore compatibility modes independently from Neutrino settings. Map active mode numbers to `-gc=` digits and omit the argument when none are active. Mode 8 belongs to 093. `-logo` belongs to 093plus. Pass `-mc0=` and `-mc1=` only for existing VMC paths on the active backend. Pass `-gsm=` using the field layout in the reference, including the profile-specific offset and tail behavior. `-coredir=`, `-exit=`, and `-dbc` can be exposed as explicit overrides.

Let retrOPLore probe startup and media for ordinary launches. Use `-elf=`, `-media=`, `-layer1=`, and `-lba=` when the frontend has the equivalent metadata or the user supplies an override. For ATA/HD Pro fast-path launches, apply the additional checks in the [complete CLI reference](CLI.md).
