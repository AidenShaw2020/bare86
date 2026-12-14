# SPDX-License-Identifier: GPL-3.0-or-later
"""Hosted checks for native display and audio output selection."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/parity'))
import host_build as b


def section(path, start, end):
    source = (ROOT / 'native' / path).read_text()
    i = source.index(start)
    return source[i:source.index(end, i)]


src = r'''
#include "mirror.h"
#include "pcm_copy.h"
#include "payload.h"
void __stdcall ExitProcess(unsigned);
#define CHECK(x) do { if (!(x)) ExitProcess(__LINE__); } while (0)
static const BareFramebuffer *menu_framebuffer;
static int cached_w, clears;
static bool available;
bool bare_framebuffer_valid(const BareFramebuffer *fb) { return fb && fb->span.base && fb->width; }
bool chv_mirror_enable(void) { return available; }
void chv_mirror_disable(void) {}
static void clear_framebuffer(const BareFramebuffer *fb) {
    CHECK(fb != menu_framebuffer); ++clears;
}
static bool pins_available, live_audio;
static unsigned audio_allowed = BARE_AUDIO_FLAGS;
static int audio_pending, audio_saved, audio_count, audio_options[5];
bool bare_settings_machine(void) { return true; }
void *memset(void *d, int c, size_t n) {
    volatile unsigned char *p=d;
    while(n--) *p++=c;
    return d;
}
''' + section('guest.c','static BareFramebuffer other_output','static void present_surface(') + section(
    'settings.c', 'void bare_audio_capabilities(', 'const int *bare_settings_hda_analog_options(') + r'''


typedef struct { uint32_t size; const uint8_t *bytes; } EdidProtocol;
int memcmp(const void *p, const void *q, size_t n) {
    const unsigned char *a=p, *b=q;
    for (size_t i=0; i<n; ++i) if (a[i]!=b[i]) return a[i]-b[i];
    return 0;
}
''' + section('uefi_mirror.h', 'static bool valid_sink(', 'static EFI_GRAPHICS_OUTPUT_PROTOCOL') + section(
    'uefi_mirror.h', 'static bool edid_has_1080p60(', '/* The Cherryview firmware') + r'''
static void checksum(uint8_t *p) {
    p[127] = 0;
    for (int i=0; i<127; ++i) p[127] -= p[i];
}
static void check_sink(void) {
    static uint8_t bytes[256] = {0, 255, 255, 255, 255, 255, 255, 0};
    EdidProtocol sink = {127, bytes};
    CHECK(!valid_sink(&sink));
    bytes[126] = 1;
    checksum(bytes);
    sink.size = 128;
    CHECK(valid_sink(&sink) && !edid_has_1080p60(&sink));
    ++bytes[8];
    CHECK(!valid_sink(&sink));
    --bytes[8];
    uint8_t *cta = bytes + 128;
    cta[0] = 2; cta[2] = 6; cta[4] = 0x41; cta[5] = 0x90;
    checksum(cta);
    CHECK(!edid_has_1080p60(&sink));
    sink.size = 256;
    CHECK(edid_has_1080p60(&sink));
    ++cta[127];
    CHECK(!edid_has_1080p60(&sink));
    cta[4] = 0x42;
    checksum(cta);
    CHECK(!edid_has_1080p60(&sink));
    bytes[38] = 0xd1; bytes[39] = 0xc0;
    checksum(bytes);
    CHECK(valid_sink(&sink) && edid_has_1080p60(&sink));
}
enum { FRAMES = 512 };
static bool use_ssp, copy_usb;
static BarePcmCopy usb_copy;
static unsigned mix_calls;
static int16_t digital[FRAMES * 2], phones[FRAMES * 2];
static void bare_audio_render(int16_t *dst, int frames) {
    ++mix_calls;
    for (int i = 0; i < frames * 2; ++i) dst[i] = (int16_t)(i - 490);
}
static void analog_put(const int16_t *src, int frames) {
    for (int i = 0; i < frames * 2; ++i) phones[i] = src[i];
}
''' + section('hda.c', 'static void read_usb_copy(', 'static void service_secondary(') + r'''
static void check_audio_pair(bool board) {
    use_ssp = board;
    copy_usb = !board;
    const int routes[] = {BARE_AUDIO_BOTH, BARE_AUDIO_DIGITAL, BARE_AUDIO_ANALOG,
                          BARE_AUDIO_OFF, BARE_AUDIO_AUTO};
    for (unsigned j = 0; j < sizeof(routes) / sizeof(*routes); ++j) {
        bare_settings_audio_set(routes[j]);
        const unsigned before = mix_calls;
        render_primary(digital, FRAMES);
        CHECK(mix_calls == before + 1);
        if (!board) {
            read_usb_copy(phones, 48);
            read_usb_copy(phones + 96, FRAMES - 48);
        }
        const bool analog = j == 0 || j == 2 || (j == 4 && board);
        const bool screen = j == 0 || j == 1 || j == 4;
        for (int i = 0; i < FRAMES * 2; ++i) {
            CHECK(phones[i] == (analog ? i - 490 : 0));
            CHECK(digital[i] == (screen ? i - 490 : 0));
        }
    }
}
#if UINTPTR_MAX > UINT32_MAX
#include "pci_host.h"
static unsigned graphics_id = 0x22b08086u;
uint32_t bare_pci_read(BarePci dev, unsigned offset) {
    (void)dev;
    return !offset ? graphics_id : offset == 4 ? 2 : 8;
}
uintptr_t bare_pci_mmio32(BarePci dev, unsigned offset, unsigned size) {
    (void)dev; (void)offset; (void)size;
    return 0xc0000000;
}
static void cpuid(unsigned leaf, unsigned sub, uint32_t cpu[4]) {
    (void)leaf; (void)sub; cpu[3] = 1u << 16;
}
uintptr_t bare_scanout_root;
''' + section('uefi.c', '#define PAGE_SIZE', 'static const EFI_GUID loaded_image_guid') + section(
    'uefi.c', 'static BareBoot boot;', 'static _Alignas(16) uint8_t stack') + section(
    'uefi.c', 'static uint64_t *child_table(', '#else') + r'''
static void check_scanout(void) {
    const uint64_t base = 0xc0000000;
    boot.framebuffer = (BareFramebuffer){{base + 4096, 2 * LARGE_PAGE}, 1920, 512, 7680, BARE_PIXELS_BGRX};
    CHECK(map_span(boot.framebuffer.span, CACHE_DISABLE));
    uint64_t *pd = child_table(child_table(tables[0], 0), 3);
    const uint64_t large = base | LARGE_FLAGS | CACHE_DISABLE;
    graphics_id = 0xffffffff;
    prepare_scanout_cache();
    CHECK(!bare_scanout_root && pd[0] == large);
    graphics_id = 0x22b08086u;
    pd[1] &= ~CACHE_DISABLE;
    prepare_scanout_cache();
    CHECK(!bare_scanout_root && pd[0] == large);
    pd[1] |= CACHE_DISABLE;
    boot.framebuffer.height = 511;
    prepare_scanout_cache();
    CHECK(bare_scanout_root == (uintptr_t)tables[0]);
    const uint64_t end = base + PAGE_SIZE + 511u * 7680u;
    for (unsigned i = 0; i < 1024; ++i) {
        uint64_t a = base + i * PAGE_SIZE;
        uint64_t *pt = child_table(pd, i / 512);
        CHECK(pt[i % 512] == (a | TABLE_FLAGS | ((i && a + PAGE_SIZE <= end) ? 128u : CACHE_DISABLE)));
    }
    CHECK(pd[2] == large + 2 * LARGE_PAGE);
}
#endif
static BarePcmCopy q;
static int16_t input[2 * (COPY_FRAMES + 3)], out[2 * COPY_FRAMES];
void start(void) {
    check_sink();
#if UINTPTR_MAX > UINT32_MAX
    check_scanout();
#endif
    BareFramebuffer fb = {{0x100000, 32}, 4, 2, 16, BARE_PIXELS_BGRX};
    BareFramebuffer second = fb;
    menu_framebuffer = &fb;
    CHECK(!bare_mirror_available());
    second.span.base += 8;
    bare_mirror_register(&fb,&second,false);
    CHECK(!bare_mirror_available());
    second.span.base += 128;
    second.width = 3;
    bare_mirror_register(&fb,&second,false);
    CHECK(!bare_mirror_available());
    bare_mirror_register(&fb,NULL,true);
    bare_mirror_set(1);
    CHECK(bare_mirror_failed() && !bare_mirror_get());
    available = true;
    bare_mirror_set(1);
    CHECK(bare_mirror_get() && !bare_mirror_failed() && !bare_mirror_target(&fb));
    bare_mirror_set(0);
    second.width = fb.width;
    bare_mirror_register(&fb,&second,false);
    bare_mirror_set(1);
    CHECK(bare_mirror_target(&fb) && !bare_mirror_target(&second) && clears == 1);
    bare_mirror_set(0);
    CHECK(!bare_mirror_target(&fb) && clears == 2 && !cached_w);
    bare_audio_capabilities(true,true,false,true);
    CHECK(!live_audio && audio_count == 4 && pins_available);
    bare_settings_audio_set(BARE_AUDIO_BOTH);
    CHECK(bare_settings_audio_get() == BARE_AUDIO_AUTO);
    bare_audio_capabilities(true,true,true,false);
    check_audio_pair(true);
    check_audio_pair(false);
    bare_settings_audio_set(BARE_AUDIO_BOTH);
    CHECK(live_audio && audio_count == 5 && audio_pending == BARE_AUDIO_BOTH);
    CHECK(bare_settings_audio_flags() == BARE_AUDIO_FLAGS);
    bare_audio_capabilities(false,true,true,false);
    CHECK(!live_audio && audio_saved == BARE_AUDIO_AUTO && audio_pending == BARE_AUDIO_AUTO && audio_count == 3);
    audio_allowed = BARE_HDA_AUDIO;
    bare_audio_capabilities(true,true,true,true);
    CHECK(!live_audio && audio_count == 3 && audio_options[1] == BARE_AUDIO_ANALOG);
    for (unsigned i=0;i<2*(COPY_FRAMES+3);i++) input[i]=(int16_t)(i+1);
    pcm_copy_push(&q,input,COPY_FRAMES+3);
    pcm_copy_read(&q,out,47);
    CHECK(out[0] == 7 && out[93] == 100);
    pcm_copy_read(&q,out,COPY_FRAMES);
    CHECK(out[0] == 101 && out[2*(COPY_FRAMES-47)-1] == 2*(COPY_FRAMES+3));
    CHECK(!out[2*(COPY_FRAMES-47)] && !q.count);
    ExitProcess(0);
}
'''
with tempfile.TemporaryDirectory() as temp:
    directory = Path(temp)
    source = directory / 'outputs.c'
    source.write_text(src)
    for arch, (machine, *flags) in b.ARCHES.items():
        obj = b.compile(source, directory / 'outputs.obj', *flags, '-O2', '-ffreestanding',
                        '-nostdlibinc', '-Iefi/libc/include', '-Inative')
        exe = directory / 'outputs.exe'
        b.run('lld-link.exe', '-machine:' + machine, '-entry:start', '-nodefaultlib',
              '-subsystem:console', '-opt:ref', '-out:' + str(exe), obj, b.SDK / machine / 'kernel32.lib')
        subprocess.run([exe], check=True, timeout=5)
        print(arch, 'PASS: EDID, output availability, mirror failure, independent framebuffer, audio routing, PCM FIFO')
