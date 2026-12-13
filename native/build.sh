#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")/.."
LLVM="${LLVM:-/c/Program Files/LLVM/bin}"
if [ "${1:-x64}" = all ]; then
    sh native/build.sh ia32
    exec sh native/build.sh x64
fi
out=efi/build/native-laptop
uacpi_dir=${BARE86_UACPI_DIR:-work/uacpi-7.0.0}
if [ "$(git -C "$uacpi_dir" rev-parse HEAD 2>/dev/null)" != 686a9a52d9ad72690406d7cada82801377d5e2fa ] ||
    [ -n "$(git -C "$uacpi_dir" status --porcelain -- include source)" ]; then
    echo "Use a clean checkout of uACPI 7.0.0 in work/uacpi-7.0.0 or set BARE86_UACPI_DIR" >&2
    exit 2
fi
case "${1:-x64}" in
    x64)
        arch=x64
        arch_flags="--target=x86_64-unknown-windows -mno-red-zone"
        link_flags="-machine:x64"
        ;;
    ia32)
        arch=ia32
        arch_flags="--target=i686-w64-windows-gnu -march=i586 -mno-sse -mno-sse2"
        link_flags="-machine:x86 -safeseh:no"
        ;;
    *)
        echo "Usage: $0 [x64|ia32|all]" >&2
        exit 2
        ;;
esac
objdir="$out/obj-$arch"
mkdir -p "$objdir"

flags="$arch_flags -std=gnu11 -O2 -ffreestanding -nostdlibinc
       -fno-stack-protector -mno-stack-arg-probe -fshort-wchar
       -fno-builtin-printf -fno-math-errno -ffunction-sections -fdata-sections
       -Iefi/libc/include -Iefi/include -Iefi/platform -Ipc -Ipc/voodoo/86box -Inative/gpu_universal
       -DBARE86_BUILD=1 -DCIRCLE_BUILD=1 -DCIRCLE_DISK_WRITE=1 -DTINY386_PC=1
       -DBPP=32 -DNATIVE_JIT=0 -DBLOCK_JIT=0 -DTRACE_PORTS=0
       -DSOUND_FREQUENCY=48000 -DCIRCLE_PC_NO_UART=1 -DVOODOO_PORT_NO_JIT=1"

flags="$flags -DBARE86_LAPTOP_ACPI=1"

stamp="$objdir/headers"
if [ ! -f "$stamp" ] || [ -n "$(find native pc efi/include efi/libc efi/platform \
    \( -name '*.h' -o -name '*.inl' -o -name '*.rgb' -o -name '*.fw' \) -newer "$stamp" -print -quit)" ]; then
    touch "$stamp"
fi

objects=
compile() {
    source=$1
    options=$2
    name=$(printf '%s' "$source" | sed 's|/|_|g; s|\.[cS]$|.obj|')
    obj="$objdir/$name"
    if [ ! -f "$obj" ] || [ "$source" -nt "$obj" ] || [ "$stamp" -nt "$obj" ] ||
        [ native/build.sh -nt "$obj" ]; then
        "$LLVM/clang" $flags $options -c "$source" -o "$obj"
    fi
    objects="$objects $obj"
}

for source in native/arith.c native/runtime.c native/host_clock.c native/upgrade-hash.c native/heap.c native/ata.c native/floppy_host.c \
              native/ahci.c native/nvme.c native/xhci.c native/ehci.c native/uhci.c native/ohci.c native/usb_storage.c native/usb_ncm.c native/usb_rndis.c native/usb_asix.c native/usb_ax88179.c native/usb_rtl8152.c native/rtl8153b_firmware.S native/usb_hid.c native/usb_audio.c \
              native/media.c native/settings.c native/guest.c native/x86_translate.c native/smp.c native/pci_host.c native/hda.c native/hda_display.c native/ethernet.c \
              native/ac97.c native/rtl8139.c native/rtl8168.c native/rtl8168d_firmware.S native/igc.c native/rtl8125.c native/tg3.c native/pcnet.c native/pro100.c native/atl1e.c native/render.c native/render_gen8.c native/render_universal.c native/iommu_vtd.c native/iommu_amdvi.c native/render_virgl.c native/gpu_universal/gpu_classify.c native/gpu_universal/gpu_intel_blt.c native/gpu_universal/gpu_amd_pm4.c native/gpu_universal/gpu_nvidia_fifo.c native/gpu_universal/gpu_dispatch.c native/gpu_universal/gpu_3d_pipeline.c native/gpu_universal/gpu_shaders.c native/gpu_universal/gpu_modeset.c native/gpu_universal/gpu_velocity_bridge.c native/gpu_universal/gpu_fw_loader.c native/gpu_universal/gpu_esp_loader.c native/display.c native/display_skl.c native/display_dce.c native/display_dce_ddc.c native/display_dce_aux.c native/display_ddc.c native/display_dp_aux.c native/display_atom.c native/dp_train.c native/display_i945.c native/display_i945_ddc.c native/display_i945_vbt.c native/display_i945_vga.c native/display_i945_lvds.c native/splash.c native/splash_asset.S \
              native/ap.S native/enter.S native/suspend_entry.S efi/platform/audio.c; do
    compile "$source" "-Wall -Wextra -Werror"
done
compile efi/platform/gpu3d.c "-Wall -Wextra -Werror"
compile efi/platform/gpu3d_v2.c "-Wall -Wextra -Werror"
for source in efi/libc/*.c efi/platform/gen8_asm.c pc/*.c pc/nuked/*.c pc/voodoo/86box/*.c; do
    [ "$source" != pc/diskui.c ] || continue
    compile "$source" "-Wno-everything"
done
if [ "$arch" = x64 ]; then
    compile native/vmx.c "-Wall -Wextra -Werror"
    compile native/svm.c "-Wall -Wextra -Werror"
    compile native/svm_entry.S "-Wall -Wextra -Werror"
    compile efi/src/vmx_asm.S "-Wall -Wextra -Werror"
    compile efi/src/vm.c "-Wall -Wextra -Werror"
fi
# Apply the Bare86 host-lock integration to a build-local copy only.
local_uacpi="$objdir/uacpi-local"
mkdir -p "$local_uacpi"
cp "$uacpi_dir/source/mutex.c" "$local_uacpi/mutex.c"
git apply --unidiff-zero --directory "$local_uacpi" native/laptop/uacpi-bare86-lock.patch
for source in "$uacpi_dir"/source/*.c; do
    obj="$objdir/uacpi-$(basename "$source" .c).obj"
    if [ "$(basename "$source")" = mutex.c ]; then
        source="$local_uacpi/mutex.c"
    fi
    "$LLVM/clang" $flags -DUACPI_REDUCED_HARDWARE -I "$uacpi_dir/include" -c "$source" -o "$obj"
    objects="$objects $obj"
done
for source in native/laptop/*.c; do
    obj="$objdir/laptop-$(basename "$source" .c).obj"
    "$LLVM/clang" $flags -Wall -Wextra -Werror -DUACPI_REDUCED_HARDWARE \
        -Inative -I "$uacpi_dir/include" -c "$source" -o "$obj"
    objects="$objects $obj"
done
compile native/efi_final_map.c "-Wall -Wextra -Werror"
common_objects=$objects
compile native/uefi.c "-Wall -Wextra -Werror"
"$LLVM/lld-link" $link_flags -subsystem:efi_application -entry:efi_main -nodefaultlib -opt:ref \
    -out:"$out/boot$arch.efi" $objects

objects=$common_objects
compile native/installer.c "-Wall -Wextra -Werror"
compile native/install-copy.c "-Wall -Wextra -Werror"
compile native/install-upgrade.c "-Wall -Wextra -Werror"
"$LLVM/lld-link" $link_flags -subsystem:efi_application -entry:bare_install_main -nodefaultlib -opt:ref \
    -out:"$out/install$arch.efi" $objects

objects=$common_objects
compile native/bios.c "-Wall -Wextra -Werror"
"$LLVM/lld-link" $link_flags -subsystem:native -entry:bios_main -nodefaultlib -opt:ref \
    -base:0x200000 -fixed -out:"$out/bios-$arch.pe" $objects

for part in mbr stage2; do
    case "$part" in
        mbr) address=0x7c00 ;;
        stage2) address=0x8000 ;;
    esac
    "$LLVM/clang" --target=i386-unknown-none-elf -c "native/bios-$part.S" -o "$objdir/bios-$part.obj"
    "$LLVM/ld.lld" -m elf_i386 --image-base=0 -Ttext="$address" --oformat=binary \
        "$objdir/bios-$part.obj" -o "$out/bios-$part-$arch.bin"
done

if [ "$arch" = ia32 ]; then
    "$LLVM/clang" --target=i386-unknown-none-elf -DBIOS_SLOT_BOOT -c native/bios-mbr.S -o "$objdir/bios-slot-mbr.obj"
    "$LLVM/ld.lld" -m elf_i386 --image-base=0 -Ttext=0x7c00 --oformat=binary \
        "$objdir/bios-slot-mbr.obj" -o "$out/bios-slot-mbr.bin"
    bios_install_flags="--target=i386-unknown-none-elf -m16 -march=i386 -Oz
        -Wall -Wextra -Werror -ffreestanding -fno-builtin -fno-pic -fno-pie
        -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables"
    for source in bios-install install-copy; do
        "$LLVM/clang" $bios_install_flags -c "native/$source.c" -o "$objdir/legacy-$source.obj"
    done
    "$LLVM/clang" --target=i386-unknown-none-elf -c native/bios-install-entry.S \
        -o "$objdir/legacy-install-entry.obj"
    "$LLVM/ld.lld" -m elf_i386 -T native/bios-install.ld --oformat=binary \
        "$objdir/legacy-install-entry.obj" "$objdir/legacy-bios-install.obj" \
        "$objdir/legacy-install-copy.obj" -o "$out/bios-install.bin"
    for source in bios-firmware-upgrade upgrade-hash; do
        "$LLVM/clang" $bios_install_flags -c "native/$source.c" -o "$objdir/legacy-$source.obj"
    done
    "$LLVM/ld.lld" -m elf_i386 -T native/bios-install.ld --defsym=bios_stage_limit=0xc000 --oformat=binary \
        "$objdir/legacy-install-entry.obj" "$objdir/legacy-bios-firmware-upgrade.obj" \
        "$objdir/legacy-install-copy.obj" "$objdir/legacy-upgrade-hash.obj" -o "$out/bios-firmware-upgrade.bin"
    "$LLVM/clang" --target=i386-unknown-none-elf -DBIOS_LOAD_SECTORS=BIOS_UPDATER_SECTORS \
        -c native/bios-mbr.S -o "$objdir/bios-upgrade-mbr.obj"
    "$LLVM/ld.lld" -m elf_i386 --image-base=0 -Ttext=0x7c00 --oformat=binary \
        "$objdir/bios-upgrade-mbr.obj" -o "$out/bios-upgrade-mbr.bin"
fi
