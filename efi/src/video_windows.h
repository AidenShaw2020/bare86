/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FENIX86_VIDEO_WINDOWS_H
#define FENIX86_VIDEO_WINDOWS_H

/* A scalar byte cycle on these ports cannot change a video BAR, plane
 * layout or chain-4 mode. Reads still go through the full device model,
 * including the VGA status flip-flop. Keep the general path for strings,
 * wider accesses, PCI configuration and unknown devices. */
static bool vmx_video_unchanged_io(uint64_t qualification)
{
    if (qualification & 0x37u) /* width, string, REP */
        return false;
    const unsigned port = (uint16_t)(qualification >> 16);
    if ((port >= 0x40 && port <= 0x43) || port == 0x20 || port == 0x21 ||
        port == 0xa0 || port == 0xa1)
        return true;
    return (qualification & 8) && (port == 0x3da || port == 0x3ba);
}

/* The two guest PCI RAM windows have independent lifetimes. Resolve
 * conflicts before mapping even one page. All register accesses, DMA
 * backends and incompatible mappings stay on the normal PC bus. */
static bool guest_video_range(const vm_t *vm, const PC *pc, bool aperture, GuestVideoWindow *view)
{
    if (!pc || !vm->a20_enabled)
        return false;
    if (aperture) {
        if (!wgpu_ram_window(pc->wgpu, &view->base, &view->size, &view->memory) ||
            view->size > 128u * 1024 * 1024)
            return false;
    } else {
        /* Like iomem_write32, PCI video memory remains addressable
         * when the guest is displaying a legacy mode. */
        if (!pc->vga || !pc->vga_mem || pc->vga_mem_size <= 0 ||
            pc->vga_mem_size > pc->vga_mem_capacity || pc->vga_mem_size > 16 * 1024 * 1024)
            return false;
        view->base = pc->pci_vga_ram_addr;
        view->size = (uint32_t)pc->vga_mem_size;
        view->memory = (uint8_t *)pc->vga_mem;
    }
    const uint32_t base = view->base;
    const uint64_t end = (uint64_t)base + view->size;
    if (!view->size || !view->memory || ((base | view->size | (uintptr_t)view->memory) & 4095) ||
        base < vm->ram_size || end > UINT64_C(0xfec00000))
        return false;
    if (pc->pci_vga_edid_addr && end > pc->pci_vga_edid_addr &&
        base < (uint64_t)pc->pci_vga_edid_addr + 4096)
        return false;
    if (aperture) {
        if (pc->pci_vga_ram_addr && end > pc->pci_vga_ram_addr &&
            base < (uint64_t)pc->pci_vga_ram_addr + pc->vga_mem_capacity)
            return false;
    } else if (wgpu_overlaps(pc->wgpu, base, end))
        return false;
    if (pc->voodoo2) {
        uint32_t offset;
        /* The Voodoo BAR is aligned to its own power-of-two size. */
        for (uint64_t addr = base; addr < end; addr = (addr | (VOODOO2_BAR_SIZE - 1u)) + 1)
            if (voodoo2_decode(pc->voodoo2, (uint32_t)addr, 1, &offset))
                return false;
    }
    return true;
}

static bool retire_video_window(GuestVideoWindow *view)
{
    for (unsigned off = 0; off < view->size; off += 4096) {
        uint64_t *pte = ept_pte(view->base + off);
        if (!pte || (*pte & EPT_ADDR) != (uintptr_t)view->memory + off)
            return false;
        *pte = 0;
    }
    view->size = 0;
    view->memory = NULL;
    return ept_flush();
}

static bool sync_video_windows(vm_t *vm, const PC *pc)
{
    for (unsigned i = 0; i < 2; i++) {
        GuestVideoWindow *old = &vm->video[i], next;
        if (!old->size)
            continue;
        if (guest_video_range(vm, pc, i != 0, &next) && old->base == next.base &&
            old->size == next.size && old->memory == next.memory)
            continue;
        if (!retire_video_window(old))
            return false;
    }
    return true;
}

/* Return 1 to retry the same instruction, 0 to use bus callbacks, or
 * -1 to stop the slice after a failed translation invalidation. */
static int map_video_fault(vm_t *vm, const PC *pc)
{
    for (unsigned i = 0; i < 2; i++) {
        GuestVideoWindow view;
        if (vm->video[i].size || !guest_video_range(vm, pc, i != 0, &view) ||
            vm->exit_gpa < view.base || vm->exit_gpa - view.base >= view.size)
            continue;
        for (unsigned off = 0; off < view.size; off += 4096) {
            uint64_t *pte = ept_pte(view.base + off);
            if (!pte || *pte)
                return 0;
        }
        if (!i)
            __atomic_store_n(&pc->vga->direct_vram, true, __ATOMIC_RELEASE);
        /* Only the private WGPU command buffer is ordinary CPU RAM with
         * a write-back host alias. Keep both mappings coherent even when
         * the guest treats the emulated PCI BAR as uncached. VGA keeps
         * guest PAT semantics. Device registers and DMA are never here. */
        const uint64_t type = EPT_WB | (i == 1 ? EPT_IGNORE_PAT : 0);
        for (unsigned off = 0; off < view.size; off += 4096)
            *ept_pte(view.base + off) = ((uintptr_t)view.memory + off) | EPT_R | EPT_W | type;
        vm->video[i] = view;
        return ept_flush() ? 1 : -1;
    }
    return 0;
}
#endif
