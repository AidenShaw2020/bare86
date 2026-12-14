<p align="center">
  <img src="native/assets/bare86-splash.png" alt="Bare86" width="520">
</p>

<p align="center">
  <b>DOS, Windows 9x, Windows 2000 and Windows XP on BIOS and UEFI PCs</b>
</p>

---

**Bare86** boots directly on an x86 PC and presents a virtual PC to the guest
operating system. The BIOS and UEFI loaders share the same CPU and device
models. Bare86 takes over the host hardware at startup, so the guest can use
familiar devices such as VGA, ATA and a Sound Blaster 16.

Bare86 grew out of [wyseDOS](https://github.com/AidenShaw2020/wysedos).
The original project targets the Dell Wyse 3040. Bare86 adds native host
drivers and boot paths for a wider range of IA-32 and x86-64 machines.

| Guest system | Graphics path | Driver notes |
|---|---|---|
| **DOS** | VGA, VESA and emulated Voodoo2 | [Voodoo2](docs/voodoo2.md) |
| **Windows 9x** | Velocity9x and WGPU | [Windows 9x driver](drivers/windows9x/velocity9x/README.md) |
| **Windows 2000 and XP** | NT5 display driver and WGPU | [NT5 graphics](docs/nt5-support.md) |

## Documentation

| Guide | Contents |
|---|---|
| [Documentation index](docs/index.md) | Bare86 guides and original wyseDOS references |
| [Installation](native/README.md#installation-from-bios-or-uefi) | Boot media, installation and firmware updates |
| [Guest drivers](native/README.md#bare86-driver-cd) | DOS mouse, USB and Windows display drivers |
| [Tested devices](docs/tested-devices.md) | Gameplay videos and measurements on physical PCs |
| [Hardware](native/hardware.md) | Native storage, sound, networking and graphics |
| [Testing](docs/testing.md) | QEMU, hosted tests and firmware requirements |

## Building from source

Use Git Bash on Windows with Git, Python 3.11 or later and LLVM. The build
checks the pinned uACPI revision before compiling both firmware targets.

```sh
git clone --branch 7.0.0 --depth 1 https://github.com/uACPI/uACPI.git work/uacpi-7.0.0
git clone --branch STABLE-2_2_1_RELEASE --depth 1 https://github.com/lwip-tcpip/lwip.git work/lwip-2.2.1
git clone --branch 2022.10.3 --depth 1 https://github.com/tuxera/ntfs-3g.git work/ntfs-3g
sh native/build.sh all
```

The build writes its files to `efi/build/native-laptop/`. With QEMU installed
you can run a first check without a guest OS image.

```sh
python native/tests/check.py vbe uefi x64 work/test-vbe
```

## Boot media

| Image | Purpose |
|---|---|
| `bare86-installer-universal.img` | Install from BIOS or UEFI. The installer chooses the layout for 512-byte or native 4Kn target disks. |
| `bare86-live-usb.img` | Start Bare86 from USB without installing it. |

To create both images from one guest payload, follow the
[build guide](native/README.md#build) to create `dos.pak`, then run

```sh
python native/install-image.py work/bare86-live-usb.img --payload efi/build/native-laptop/dos.pak
python native/install-image.py work/bare86-installer-universal.img --payload efi/build/native-laptop/dos.pak --installer
```

Supply your own guest media. Generated disk images and the external GPU
firmware bundles stay outside Git. See [firmware inputs](docs/testing.md#firmware-inputs)
before preparing media for a physical GPU.

## Hardware and testing

The [unified GPU implementation](native/gpu_universal/) covers Intel, AMD and
NVIDIA devices. Host tests exercise command generation and shader behavior
across 35 GPU architectures. QEMU covers boot, installation and guest operation.

**Physical hardware validation is pending.** Start with the
[hardware checklist](docs/hardware-testing.md). Results from a Dell Wyse 3040
running wyseDOS apply to that project and machine.

## Repository layout

| Directory | Contents |
|---|---|
| [native](native/) | BIOS and UEFI startup, host drivers, image tools and QEMU fixtures |
| [pc](pc/) | CPU emulation and virtual PC devices |
| [drivers](drivers/) | Guest drivers and build instructions |
| [efi](efi/) | Shared firmware support and the original wyseDOS implementation |
| [tests/parity](tests/parity/) | Hosted verification and firmware media regression tests |
| [tools](tools/) | Build and development utilities |
| [docs](docs/index.md) | Installation, testing and device documentation |

## Acknowledgements and licence

Bare86 builds on [wyseDOS](https://github.com/AidenShaw2020/wysedos).
The original project has its own repository and release history.
The native build uses [uACPI](LICENSES/uacpi.txt),
[lwIP](LICENSES/lwip.txt) and [NTFS-3G](LICENSES/ntfs-3g.txt).
The [PCI ID Repository](https://pci-ids.ucw.cz/) supplies the offline
[device names](native/setup/pci.ids.gz) for diagnostics under the
[BSD 3-Clause licence](LICENSES/pci.ids.txt).
See the [native guide](native/README.md#ftp-before-guest-boot) for the
optional local FTP service, access controls and build prerequisites.
See the [Realtek firmware notice](native/firmware/REALTEK-NOTICE) and
[firmware licence](native/firmware/LICENCE.rtlwifi_firmware.txt).

- **[tiny386](https://github.com/hchunhui/tiny386)** by `./main.c` (`hchunhui`) —
  the 386/486 core and PC peripheral models on which [X86Pi](https://github.com/AidenShaw2020/x86pi) and **wyseDOS** are built.
- **[Nuked OPL3](https://github.com/nukeykt/Nuked-OPL3)** by Alexey Khokholov (`Nuke.YKT`) — cycle-accurate Yamaha YMF262 (OPL3) emulator.
- **[TinySoundFont](https://github.com/schellingb/TinySoundFont)** by Bernhard Schelling — SoundFont2 synthesiser.
- **[FatFs](http://elm-chan.org/fsw/ff/)** by ChaN — FAT/exFAT filesystem module.
- **[SeaBIOS / SeaVGABIOS](https://www.seabios.org/)** by Kevin O'Connor,
  Julian Pidancet, the LGPL VGABios developers Team and other contributors —
  the x86 BIOS and VGA BIOS. Complete **LGPLv3 and GPLv3** licence texts and
  notices accompany the ROMs in the installer. See the [licence texts,
  ROM hashes and corresponding-source status](LICENSES/seabios.md).
- **GeneralUser GS** (`disks/386/gm.sf2`) by S. Christian Collins — see [`disks/386/gm.sf2.LICENSE.txt`](disks/386/gm.sf2.LICENSE.txt).
- **[Velocity9x](https://github.com/michaeldale/velocity9x)** — the modified
  Windows 98 DirectDraw/Direct3D, Glide and OpenGL driver, under **GPLv3**.
  The [fork package](drivers/windows9x/velocity9x/README.md) includes complete
  corresponding modified source and preserves upstream third-party notices.
  See the [license](LICENSES/velocity9x.txt).
- **[WINVBE](https://github.com/ages2001/WINVBE)** — upstream GPLv3 miniport and display-driver code used by the
  Windows 2000/XP preview. The driver bundle includes corresponding
  sources and licence notices. [NT graphics notices](LICENSES/winvbe.md)
- **[86Box](https://github.com/86Box/86Box)** — the pinned Voodoo renderer and
  span recompiler, used under GPLv3 from its GPL-2.0-or-later distribution.
  See [provenance and port changes](pc/voodoo/UPSTREAM.md) and its preserved
  [license](pc/voodoo/86box/COPYING).
- **[CuteMouse](https://cutemouse.sourceforge.net/)** by Nagy Daniel, with
  maintenance and contributions by Eric Auer and other contributors — DOS
  mouse driver under **GPL-2.0-or-later**. The [upstream archive](drivers/dos/ctmouse.zip)
  includes sources and `COPYING`; the installer also unpacks those sources.
  Included ASMLIB sources by Arkady Belousov retain their **LGPL-2.1-or-later** notices.
- **[DOS USB drivers](https://bretjohnson.us/)** by Bret E. Johnson, with
  Richard Bonner credited for contributions — copyrighted **freeware under
  its own terms**, not the project GPL. The complete redistribution conditions
  are in `USBINTRO.DOC` inside the preserved [upstream package](drivers/dos/usbdos/README.md).
- **Excluded packages:** NUSB by Maximus Decim (FE adaptation credited to
  Q@PassingBy), and Nathan Lineback's SanDisk-based Win95 USB package. Their
  names are recorded for historical acknowledgement only. Their proprietary
  files and download links are not distributed with this project.

See the [GNU General Public License](LICENSE) and [third-party notices](LICENSES/).
Bundled components retain their own licences.
