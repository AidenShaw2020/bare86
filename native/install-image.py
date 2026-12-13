#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build one Bare86 disk image for BIOS and for both UEFI architectures."""

import argparse
import os
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "efi" / "build" / "native-laptop"
FATFS = ROOT / "efi" / "fatfs"
SECTOR = 512
ESP_ALIGNMENT = 2048
BIOS_STAGE2_SECTORS = 16
BIOS_INSTALL_HEADER_LBA = 1 + BIOS_STAGE2_SECTORS


def merge_bootstrap(image, legacy, first, sector_bytes=SECTOR):
    with legacy.open("rb") as bios, image.open("r+b") as target:
        boot_sector = bios.read(sector_bytes)
        mbr = target.read(sector_bytes)
        start, count = struct.unpack_from("<II", mbr, 454)
        if (len(boot_sector) != sector_bytes or boot_sector[510:512] != b"\x55\xaa"
                or any(boot_sector[440:510]) or legacy.stat().st_size > first * sector_bytes):
            raise ValueError("BIOS bootstrap overlaps the partition table or EFI partition")
        if (mbr[510:512] != b"\x55\xaa" or mbr[450] != 0xEF or start != first or not count
                or (start + count) * sector_bytes != image.stat().st_size):
            raise ValueError("invalid EFI partition layout from mkusb")
        target.seek(0)
        target.write(boot_sector[:440])
        target.seek(sector_bytes)
        shutil.copyfileobj(bios, target)


def installer_bundle(image, bundle, sector_bytes):
    size = image.stat().st_size
    if size % sector_bytes or not (2 << 20 <= size <= 512 << 20):
        raise ValueError("installed image size is outside the installer limits")
    with image.open("rb") as source, bundle.open("xb") as destination:
        destination.seek(16)
        crc = 0
        while block := source.read(1 << 20):
            crc = zlib.crc32(block, crc)
            destination.write(block)
        sectors = size // sector_bytes
        destination.seek(0)
        magic = b"BAREINS2" if sector_bytes == 4096 else b"BAREINS1"
        destination.write(struct.pack("<8sII", magic, sectors, crc))


def add_bios_installer(image, bundle, first, mbr_path, stage2_path, bundle4k=None):
    mbr = mbr_path.read_bytes()
    stage2 = stage2_path.read_bytes()
    if (len(mbr) != SECTOR or mbr[510:] != b"\x55\xaa" or any(mbr[440:510]) or
            not 0 < len(stage2) <= BIOS_STAGE2_SECTORS * SECTOR):
        raise ValueError("invalid BIOS installer bootstrap")
    with image.open("r+b") as disk, bundle.open("rb") as source:
        layout = disk.read(SECTOR)
        if (layout[450] != 0xef or struct.unpack_from("<I", layout, 454)[0] != first):
            raise ValueError("invalid firmware installer partition layout")
        header = source.read(16)
        sectors = struct.unpack_from("<I", header, 8)[0]
        total_lbas = sectors
        header_sector = bytearray(SECTOR)
        header_sector[0:16] = header
        lba4k = BIOS_INSTALL_HEADER_LBA + 1 + sectors
        if bundle4k is not None:
            with bundle4k.open("rb") as src4k:
                header4k = src4k.read(16)
                sectors4k = struct.unpack_from("<I", header4k, 8)[0]
                total_lbas += sectors4k * 8
                header_sector[16:32] = header4k
                struct.pack_into("<Q", header_sector, 32, lba4k)
        if BIOS_INSTALL_HEADER_LBA + 1 + total_lbas > first:
            raise ValueError("BIOS installer bundle overlaps the EFI partition")
        disk.seek(0)
        disk.write(mbr[:440])
        disk.seek(SECTOR)
        disk.write(stage2)
        disk.seek(BIOS_INSTALL_HEADER_LBA * SECTOR)
        disk.write(header_sector)
        shutil.copyfileobj(source, disk)
        if bundle4k is not None:
            with bundle4k.open("rb") as src4k:
                src4k.seek(16)
                disk.seek(lba4k * SECTOR)
                shutil.copyfileobj(src4k, disk)


def pack_bios_updater(path):
    pack = runpy.run_path(str(ROOT / "native" / "bios-image.py"))
    stage_count = 32
    mbr = (BUILD / "bios-upgrade-mbr.bin").read_bytes()
    updater = (BUILD / "bios-firmware-upgrade.bin").read_bytes()
    legacy = [(BUILD / f"bios-mbr-{kind}.bin").read_bytes() for kind in ("ia32", "x64")]
    slot = (BUILD / "bios-slot-mbr.bin").read_bytes()
    stage2 = (BUILD / "bios-stage2-ia32.bin").read_bytes()
    if (len(mbr) != SECTOR or mbr[510:] != b"\x55\xaa" or not 0 < len(updater) <= stage_count * SECTOR
            or any(len(x) != SECTOR or x[510:] != b"\x55\xaa" for x in (*legacy, slot))
            or not 0 < len(stage2) <= BIOS_STAGE2_SECTORS * SECTOR):
        raise ValueError("invalid BIOS updater boot files")
    runtimes = [pack["flatten"]((BUILD / f"bios-{kind}.pe").read_bytes(), bits)
                for kind, bits in (("ia32", 32), ("x64", 64))]
    body = b"".join([*legacy, slot, stage2.ljust(BIOS_STAGE2_SECTORS * SECTOR, b"\0"),
                     *(runtime for runtime, _ in runtimes)])
    header = struct.pack("<8s6I", b"B86BIOU1", len(body) // SECTOR, zlib.crc32(body),
                         *(len(runtime) for runtime, _ in runtimes), *(entry for _, entry in runtimes))
    with path.open("xb") as file:
        file.write(mbr)
        file.write(updater.ljust(stage_count * SECTOR, b"\0"))
        file.write(header.ljust(SECTOR, b"\0"))
        file.write(body)
        file.write(b"\0" * (-file.tell() % (16 * 63 * SECTOR)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="New raw image file")
    parser.add_argument("--bios-arch", choices=("auto", "ia32", "x64"))
    parser.add_argument("--sector-size", choices=("auto", "512", "4096"), default=None,
                        help="Installed disk logical sector size. Default with --installer is 'auto' (universal 512B + 4Kn).")
    parser.add_argument("--payload", type=Path)
    parser.add_argument("--gpu-fw", type=Path, help="Optional single GPUFW.PAK bundle packaged into BIOS and UEFI ESP")
    parser.add_argument("--gpu-fw-dir", type=Path,
                        help="Directory with GPUFW-bios-universal.pak, NV_TUR.PAK, NV_LIB3.PAK for all-35-arch media")
    parser.add_argument("--no-gpu-fw", action="store_true",
                        help="Omit default all-35-arch GPU firmware bundles from the disk image")
    parser.add_argument("--build-dir", type=Path, default=BUILD, help="Directory with built BIOS/UEFI firmware images")
    parser.add_argument("--installer", action="store_true", help="Package the interactive BIOS and UEFI installers")
    parser.add_argument("--upgrade", action="store_true", help="Package a UEFI runtime update")
    parser.add_argument("--bios-upgrade", action="store_true", help="Package a bootable BIOS runtime updater")
    parser.add_argument("--llvm", type=Path, default=Path("C:/Program Files/LLVM/bin"))
    args = parser.parse_args()
    output = args.output.absolute()
    if output.exists():
        parser.error("output already exists")
    if args.sector_size is None:
        universal = bool(args.installer)
        sector_size = 512
    elif args.sector_size == "auto":
        if not args.installer:
            parser.error("--sector-size auto requires --installer")
        universal = True
        sector_size = 512
    else:
        universal = False
        sector_size = int(args.sector_size)
    uefi_only = (not universal) and (sector_size == 4096)
    if uefi_only and args.bios_arch:
        parser.error("--bios-arch requires a 512-byte target")
    bios_arch = args.bios_arch or "auto"
    if args.bios_upgrade:
        if args.payload or args.upgrade or args.installer or args.bios_arch or uefi_only or universal:
            parser.error("--bios-upgrade packages both BIOS runtimes without a payload")
        with tempfile.TemporaryDirectory(prefix="bare86-update-", dir=output.parent) as temp:
            image = Path(temp) / "update.img"
            pack_bios_updater(image)
            if os.name == "nt":
                image.rename(output)
            else:
                os.link(image, output)
        print(f"Wrote BIOS upgrade media at {output}")
        return
    if args.upgrade and (args.payload or args.installer or args.bios_arch or uefi_only):
        parser.error("--upgrade packages UEFI runtimes without a payload or install options")
    if not args.upgrade and not args.payload:
        parser.error("--payload is required for a boot image or clean installer")
    payload = args.payload.resolve(strict=True) if args.payload else None
    gpu_fw = args.gpu_fw.resolve(strict=True) if args.gpu_fw else None
    extra_esp_fw = []
    if not gpu_fw and not args.no_gpu_fw and not args.upgrade:
        fw_dir = (args.gpu_fw_dir.resolve(strict=True) if args.gpu_fw_dir
                  else ROOT / "work" / "wysedos-parity" / "firmware-upstream")
        univ = fw_dir / "GPUFW-bios-universal.pak"
        if univ.is_file():
            gpu_fw = univ
        for extra_name in ("NV_TUR.PAK", "NV_LIB3.PAK", "AMD_R12.PAK", "AMD_R34.PAK"):
            extra_path = fw_dir / extra_name
            if extra_path.is_file():
                extra_esp_fw.append((extra_path, f"GPUFW/{extra_name}"))
    build_dir = args.build_dir.resolve()
    with tempfile.TemporaryDirectory(prefix="bare86-image-", dir=output.parent) as temp:
        work = Path(temp)
        legacy = work / "bios.img"
        image = work / "combined.img"
        mkusb = work / "mkusb.exe"
        mkusb4k = work / "mkusb4k.exe"
        fat_options = ["-DFF_MAX_SS=4096"] if uefi_only else []
        subprocess.run([args.llvm / "clang.exe", "-O2", "-DFF_NO_WINDOWS_H",
                        "-D_CRT_SECURE_NO_WARNINGS", *fat_options, "-I", FATFS, "-Wno-everything",
                        ROOT / "tools" / "installer" / "mkusb.c",
                        FATFS / "ff.c", FATFS / "ffunicode.c", "-o", mkusb], check=True)
        if universal:
            subprocess.run([args.llvm / "clang.exe", "-O2", "-DFF_NO_WINDOWS_H",
                            "-D_CRT_SECURE_NO_WARNINGS", "-DFF_MAX_SS=4096", "-I", FATFS, "-Wno-everything",
                            ROOT / "tools" / "installer" / "mkusb.c",
                            FATFS / "ff.c", FATFS / "ffunicode.c", "-o", mkusb4k], check=True)
        if args.upgrade:
            marker = work / "upgrade.tag"
            marker.write_bytes(b"B86UPG01")
            subprocess.run([mkusb, image, "--esp-start", str(ESP_ALIGNMENT),
                            f"{build_dir / 'installx64.efi'}=EFI/BOOT/BOOTX64.EFI",
                            f"{build_dir / 'installia32.efi'}=EFI/BOOT/BOOTIA32.EFI",
                            f"{build_dir / 'bootx64.efi'}=UEFI64.EFI",
                            f"{build_dir / 'bootia32.efi'}=UEFI32.EFI",
                            f"{marker}=UPGRADE.TAG"], check=True)
            if os.name == "nt":
                image.rename(output)
            else:
                os.link(image, output)
            print(f"Wrote dual-architecture UEFI upgrade media at {output}")
            return
        if uefi_only:
            first = ESP_ALIGNMENT * SECTOR // sector_size
        else:
            bios_cmd = [sys.executable, ROOT / "native" / "bios-image.py", bios_arch,
                        legacy, "--payload", payload, "--bios-dir", str(build_dir)]
            if gpu_fw:
                bios_cmd += ["--gpu-fw", gpu_fw]
            subprocess.run(bios_cmd, check=True)
            alignment_bytes = ESP_ALIGNMENT * SECTOR
            first = ((legacy.stat().st_size + alignment_bytes - 1) // alignment_bytes) * ESP_ALIGNMENT
        esp_entries = [
            f"{build_dir / 'bootx64.efi'}=EFI/BOOT/BOOTX64.EFI",
            f"{build_dir / 'bootia32.efi'}=EFI/BOOT/BOOTIA32.EFI",
            f"{payload}=BARE86.PAK",
        ]
        if gpu_fw:
            esp_entries.append(f"{gpu_fw}=GPUFW.PAK")
        for src_fw, dst_fw in extra_esp_fw:
            esp_entries.append(f"{src_fw}={dst_fw}")
        subprocess.run([mkusb, image, "--esp-start", str(first), "--sector-size", str(sector_size),
                        *esp_entries], check=True)
        if not uefi_only:
            merge_bootstrap(image, legacy, first)
        if args.installer:
            bundle = work / "install.pak"
            installer_bundle(image, bundle, sector_size)
            inst_entries = [
                f"{build_dir / 'installx64.efi'}=EFI/BOOT/BOOTX64.EFI",
                f"{build_dir / 'installia32.efi'}=EFI/BOOT/BOOTIA32.EFI",
                f"{bundle}=INSTALL.PAK",
            ]
            bundle4k = None
            if universal:
                legacy4k = work / "bios4k.img"
                bios4k_cmd = [sys.executable, ROOT / "native" / "bios-image.py", bios_arch,
                              legacy4k, "--sector-size", "4096", "--payload", payload,
                              "--bios-dir", str(build_dir)]
                if gpu_fw:
                    bios4k_cmd += ["--gpu-fw", gpu_fw]
                subprocess.run(bios4k_cmd, check=True)
                alignment_bytes = ESP_ALIGNMENT * SECTOR
                first4k = (((legacy4k.stat().st_size + alignment_bytes - 1) // alignment_bytes) *
                           (alignment_bytes // 4096))
                image4k = work / "combined4k.img"
                subprocess.run([mkusb4k, image4k, "--esp-start", str(first4k), "--sector-size", "4096",
                                *esp_entries], check=True)
                merge_bootstrap(image4k, legacy4k, first4k, 4096)
                bundle4k = work / "inst4k.pak"
                installer_bundle(image4k, bundle4k, 4096)
                inst_entries.append(f"{bundle4k}=INST4K.PAK")
            image = work / "installer.img"
            first = ESP_ALIGNMENT
            if not uefi_only:
                payload_lbas = (bundle.stat().st_size - 16) // SECTOR
                if bundle4k is not None:
                    payload_lbas += (bundle4k.stat().st_size - 16) // SECTOR
                first = ((BIOS_INSTALL_HEADER_LBA + 1 + payload_lbas + ESP_ALIGNMENT - 1) //
                         ESP_ALIGNMENT) * ESP_ALIGNMENT
            subprocess.run([mkusb, image, "--esp-start", str(first), *inst_entries], check=True)
            if not uefi_only:
                add_bios_installer(image, bundle, first, build_dir / "bios-mbr-ia32.bin",
                                   build_dir / "bios-install.bin", bundle4k=bundle4k)
        # Publish the finished file without replacing a concurrent output.
        if os.name == "nt":
            image.rename(output)
        else:
            os.link(image, output)
    if universal:
        print(f"Wrote universal BIOS + dual-architecture UEFI (512B + 4Kn) installer {output} with BIOS {bios_arch}")
    elif uefi_only:
        kind = "installer for" if args.installer else "boot image for"
        print(f"Wrote dual-architecture UEFI {kind} a 4096-byte logical-sector disk at {output}")
    elif args.installer:
        print(f"Wrote BIOS and dual-architecture UEFI installer {output} with BIOS {bios_arch} in the installed image")
    else:
        print(f"Wrote boot image {output} for BIOS {bios_arch} and both UEFI runtimes")


if __name__ == "__main__":
    main()
