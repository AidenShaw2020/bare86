<p align="center">
  <img src="native/assets/fenix86-splash.png" alt="Fenix86" width="300">
</p>

<p align="center">
  <b>Boot DOS, Windows 9x, Windows 2000 or XP on an x86 PC without a host OS.</b><br>
  Fenix86 starts from BIOS or UEFI and gives your guest a virtual PC with VGA, Sound Blaster 16 and more.
</p>

<p align="center">
  <a href="#help-test-fenix86"><img src="docs/assets/badge-project.svg" alt="Experimental project"></a>
  <a href="https://github.com/AidenShaw2020/fenix86/releases/tag/v0.1.0-alpha.4"><img src="docs/assets/badge-status.svg" alt="Active development"></a>
  <a href="LICENSE"><img src="docs/assets/badge-license.svg" alt="GPL-3.0"></a>
  <a href="https://github.com/AidenShaw2020/fenix86/actions/workflows/firmware.yml"><img src="https://github.com/AidenShaw2020/fenix86/actions/workflows/firmware.yml/badge.svg?branch=main" alt="Firmware build and tests"></a>
</p>

<p align="center">
  <a href="https://youtu.be/5JRLIPvooRY"><b>Watch the 90-second demo</b></a> &nbsp; &middot; &nbsp;
  <a href="#quick-start"><b>Try it from USB</b></a> &nbsp; &middot; &nbsp;
  <a href="https://github.com/AidenShaw2020/fenix86/releases/tag/v0.1.0-alpha.4"><b>Download alpha.4</b></a>
</p>

| Prince of Persia | Tomb Raider | Need for Speed III |
|:---:|:---:|:---:|
| https://github.com/user-attachments/assets/667b65e0-c65b-4de5-adea-3bb50033f72e | https://github.com/user-attachments/assets/556fb49c-d6da-4a9c-911f-e130583f6565 | https://github.com/user-attachments/assets/6246caac-19ee-4ee8-842a-495794890017 |
| [ASUS Eee PC · DOS · 12 s](docs/tested-devices/asus-eee-pc-1005ha/video/05-prince-of-persia.mp4) | [Dell Wyse · DOS Glide · 11 s](docs/tested-devices/dell-wyse-3040/video/05-tombraider-dos-glide.mp4) | [Dell Wyse · Windows 2000 · 24 s](docs/tested-devices/dell-wyse-3040/video/07-nfs3-windows2000-dx5.mp4) |

On the [Dell Latitude E5470](docs/tested-devices/dell-latitude-e5470/), the Need for Speed III race clock
changed **59.3 times per second** in Windows 98 and **57.7** in Windows 2000 with Direct3D 5.
On the [HP EliteBook 840 G3](docs/tested-devices/hp-elitebook-840-g3/), Need for Speed III
reached **55.50 visible FPS** in Windows 98 and **54.44** in Windows 2000 with Direct3D 5.
On the [Dell Wyse 3040](docs/tested-devices/dell-wyse-3040/), Need for Speed III
ran at **25.93 visible FPS** in Windows 2000 with Direct3D 5. On the
[ASUS Eee PC 1005HA](docs/tested-devices/asus-eee-pc-1005ha/), Prince of Persia
ran in DOS, but Doom reached only **1.91 FPS** in a sound-off timedemo.
[See all recordings and test conditions](docs/tested-devices/).

## Quick start

**Test your PC without installing Fenix86.** This is an
experimental preview. Back up your data and use a spare USB drive of at least 2 GB.

1. [Download the alpha.4 installer ZIP](https://github.com/AidenShaw2020/fenix86/releases/download/v0.1.0-alpha.4/fenix86-installer-universal.img.zip)
   (355 MB). [Check its SHA-256](https://github.com/AidenShaw2020/fenix86/releases/download/v0.1.0-alpha.4/SHA256SUMS.txt)
   and extract `fenix86-installer-universal.img` (1.32 GB).
2. Write the IMG to the USB drive with a raw image writer such as Rufus.
   **This erases the selected drive.** Check its model and capacity before writing.
3. Select the USB drive in your PC's boot menu. Choose **Hardware test** in
   Fenix86. Stay out of the installation and formatting menus during the test.

To run your own DOS or Windows media, start the [Live USB image](#boot-media)
and press **Win+F12** for Disk Manager. **Win+F11** opens Settings.
No guest OS or games are included. See [installation and updates](native/README.md#installation-from-bios-or-uefi)
when you are ready to use a dedicated disk.

## Help test Fenix86

We welcome successful tests as well as bug reports. In the installer, open
[Debug](native/README.md#debug) and select **Computer Info** or **Run all**.
Choose **Export all** to save results in `LOGS` on the USB drive.
Remove personal identifiers before sharing any excerpts.

[Report hardware compatibility](https://github.com/AidenShaw2020/fenix86/issues/new?template=hardware.yml)
or [open a bug report](https://github.com/AidenShaw2020/fenix86/issues/new).
See the [hardware testing guide](docs/hardware-testing.md) for what to check.

## How it works

Fenix86 grew out of [wyseDOS](https://github.com/AidenShaw2020/wysedos).
The original project targets the Dell Wyse 3040. Fenix86 adds native host
drivers and boot paths for a wider range of IA-32 and x86-64 machines.

| Guest system | Graphics path | Driver notes |
|---|---|---|
| **DOS** | VGA, VESA and emulated Voodoo2 | [Voodoo2](docs/voodoo2.md) |
| **Windows 9x** | Velocity9x and WGPU | [Windows 9x driver](drivers/windows9x/velocity9x/README.md) |
| **Windows 2000 and XP** | NT5 display driver and WGPU | [NT5 graphics](docs/nt5-support.md) |

## Architecture

Fenix86 starts from the PC firmware. Inside the virtual PC, SeaBIOS boots
the guest OS from a virtual disk or removable media.

[![BIOS or UEFI starts Fenix86. SeaBIOS boots the guest. Fenix86 maps virtual devices and CPU execution to the physical PC.](docs/assets/architecture.svg)](docs/assets/architecture.svg)

Fenix86 selects the CPU backend at startup. Graphics acceleration depends
on the guest driver, the operation and the host GPU.

## Documentation

| Guide | Contents |
|---|---|
| [Documentation index](docs/index.md) | Fenix86 guides and original wyseDOS references |
| [Installation](native/README.md#installation-from-bios-or-uefi) | Boot media, installation and firmware updates |
| [Guest drivers](native/README.md#fenix86-driver-cd) | DOS mouse, USB and Windows display drivers |
| [Tested devices](docs/tested-devices/) | Gameplay videos and measurements on physical PCs |
| [Hardware](native/hardware.md) | Native storage, sound, networking and graphics |
| [Testing](docs/testing.md) | QEMU, hosted tests and firmware requirements |

## Building from source

Use Git Bash on Windows with Git, Python 3.11 or later and LLVM. [GitHub Actions](https://github.com/AidenShaw2020/fenix86/actions/workflows/firmware.yml)
builds BIOS and UEFI for IA-32 and x64 and runs two hosted video tests.
It does not package or publish releases. The build checks the pinned revisions
of uACPI, lwIP and NTFS-3G.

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

Extract compressed downloads before writing them. The table names the images inside the archives. See [release packaging](docs/releasing.md) for the upload format.

| Image | Purpose |
|---|---|
| `fenix86-installer-universal.img` | Install from BIOS or UEFI. The installer chooses the layout for 512-byte or native 4Kn target disks. |
| `fenix86-live-usb.img` | Start Fenix86 from USB without installing it. |

The installer uses one target disk. The Live USB image starts with a blank
16 MiB guest disk in RAM. Use Disk Manager to attach your own bootable
media. Changes to the RAM disk disappear on restart.

To build boot media with your own inline guest image, follow the
[build guide](native/README.md#build) to create `dos.pak`, then run

```sh
python native/install-image.py work/fenix86-live-usb.img --payload efi/build/native-laptop/dos.pak
python native/install-image.py work/fenix86-installer-universal.img --payload efi/build/native-laptop/dos.pak --installer
```

Supply your own guest media. Generated disk images and the external GPU
firmware bundles stay outside Git. See [firmware inputs](docs/testing.md#firmware-inputs)
before preparing media for a physical GPU.

## Hardware and testing

The [unified GPU implementation](native/gpu_universal/) covers Intel, AMD and
NVIDIA devices. Host tests exercise command generation and shader behavior
across 35 GPU architectures. QEMU covers boot, installation and guest operation.

Three [physical PCs](docs/tested-devices/) ran PXE test builds. The ASUS
tested BIOS, IA-32 and software CPU emulation. The Dell tested UEFI, x64,
Intel VT-x and Intel Gen8 graphics. The HP tested Intel Gen9 graphics,
docked displays, audio and built-in input. These runs do not validate
every GPU, guest OS or installation from the exact alpha.4 USB image.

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

Fenix86 builds on [wyseDOS](https://github.com/AidenShaw2020/wysedos).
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

## Media

[No Dell Wyse 3040? Meet Fenix86 | DOS & Windows on Bare Metal](https://youtu.be/5JRLIPvooRY)
