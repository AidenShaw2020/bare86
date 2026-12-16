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
static int clears;
static bool available;
bool bare_framebuffer_valid(const BareFramebuffer *fb) { return fb && fb->span.base && fb->width; }
bool chv_mirror_enable(void) { return available; }
void chv_mirror_disable(void) {}
static void clear_framebuffer(const BareFramebuffer *fb) {
    CHECK(fb != menu_framebuffer); ++clears;
}
static bool restored_valid, dirty;
static int phones_level;
static struct { unsigned ui_version, headphones; } restored;
static bool config_has_changes(void) { return dirty; }
static void config_clear_changes(void) { dirty = false; }
static void config_set_mix_headphones(int n) { phones_level = n; dirty = true; }
static bool pins_available, live_audio;
static unsigned audio_allowed = BARE_AUDIO_FLAGS;
static int audio_pending, audio_saved, audio_count, audio_options[5];
bool bare_settings_machine(void) { return true; }
void *memset(void *d, int c, size_t n) {
    volatile unsigned char *p=d;
    while(n--) *p++=c;
    return d;
}
#include "framebuffer.h"
enum { SURFACE_WIDTH=1024, SURFACE_HEIGHT=768, PICTURE_4_3=0 };
typedef struct {
    int graphic_mode, last_draw_w, last_draw_h, last_draw_x, last_draw_y;
} VGAState;
static int surface_width = SURFACE_WIDTH, surface_height = SURFACE_HEIGHT;
static int g_picture, testing_pc;
static uint32_t surface[SURFACE_WIDTH*SURFACE_HEIGHT], image[2048*1080];
''' + section('guest.c','/* A BSP copy avoids','static void present_one(') + r'''
static void test_scale(unsigned w, unsigned h, unsigned sw, unsigned sh, unsigned mode)
{
    const unsigned stride=w+8, sx=(surface_width-sw)/2, sy=(surface_height-sh)/2;
    const unsigned dw=!mode && w*3>h*4 ? h*4/3 : w;
    const unsigned dh=!mode && w*3<h*4 ? w*3/4 : h;
    const unsigned ox=(w-dw)/2, oy=(h-dh)/2;
    BareFramebuffer fb={0};
    fb.width=w; fb.height=h; fb.format=BARE_PIXELS_BGRX;
    fb.span.base=(uintptr_t)image; fb.stride_bytes=stride*4;
    CHECK(stride*h<=sizeof(image)/sizeof(*image));
    g_picture=mode;
    voodoo_w=sw; voodoo_h=sh;
    cached_w=0;
    for (unsigned j=0;j<SURFACE_WIDTH*SURFACE_HEIGHT;j++) surface[j]=j+1;
    for (unsigned j=0;j<stride*h;j++) image[j]=0x12345678;
    present_scaled(&fb,surface,0,0,surface_width,surface_height);
    for (unsigned pass=0;pass<2;pass++) {
        if (pass) {
            for (unsigned j=0;j<SURFACE_WIDTH*SURFACE_HEIGHT;j++) surface[j]=0;
            present_scaled(&fb,surface,sx+3,sy+7,53,41);
        }
        for (unsigned y=0;y<h;y++) for (unsigned x=0;x<stride;x++) {
            unsigned expected=0x12345678;
            if (x-ox<dw && y-oy<dh) {
                unsigned i=(x-ox)*sw/dw, j=(y-oy)*sh/dh;
                expected=(sy+j)*surface_width+sx+i+1;
                if (pass && i-3<53 && j-7<41) expected=0;
            }
            CHECK(image[y*stride+x]==expected);
        }
    }
}
''' + section('guest.c','static BareFramebuffer other_output','static void present_surface(') + section(
    'settings.c', 'void bare_settings_ssp_start(', 'const int *bare_settings_hda_analog_options(') + r'''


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
static bool use_ssp, copy_usb, use_lpe, simulating;
static int level, max_push;
static unsigned analog_level(void) { return simulating ? level : 3 * FRAMES; }
static void clock_sink(const int16_t *samples, int frames) {
    CHECK(frames >= 0 && frames <= 518);
    if (frames > max_push) max_push = frames;
    for (int j = 0; j < frames; j++) {
        int l = samples[2*j], r = samples[2*j+1];
        CHECK(l+r >= -1 && l+r <= 1);
    }
    level += frames;
    CHECK(level < 4096);
}

static BarePcmCopy usb_copy;
static unsigned mix_calls;
static int16_t digital[FRAMES * 2], phones[FRAMES * 2];
static void bare_audio_render(int16_t *dst, int frames) {
    ++mix_calls;
    for (int i = 0; i < frames * 2; ++i) dst[i] = (int16_t)(i - 490);
}
static void analog_put(const int16_t *src, int frames) {
    if (simulating) { clock_sink(src, frames); return; }
    CHECK(frames <= FRAMES);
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
            /* The clocked path carries the previous stereo sample across
             * periods. Returning from mute must start with silence. */
            int expected = use_lpe ? (i < 2 ? 0 : i - 492) : i - 490;
            CHECK(phones[i] == (analog ? expected : 0));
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
    static _Alignas(4096) uint64_t mirror[512];
    CHECK(finalize_page_root(NULL) == (uintptr_t)tables[0]);
    /* Preserve addresses above 4 GiB, empty slots, and permission bits. */
    tables[0][511] = UINT64_C(0x8000000141cc5003);
    CHECK(finalize_page_root(mirror) == (uintptr_t)mirror);
    CHECK(bare_scanout_root == (uintptr_t)mirror);
    for (unsigned i=0; i<512; ++i) CHECK(mirror[i] == tables[0][i]);
    bare_scanout_root = 0;
    CHECK(finalize_page_root(mirror) == (uintptr_t)mirror && !bare_scanout_root);
}
#endif
static void check_clocks(void) {
    static int16_t pcm[2 * FRAMES];
    for (unsigned i = 0; i < FRAMES; ++i) {
        pcm[2*i] = i & 1 ? 32767 : -32767;
        pcm[2*i+1] = -pcm[2*i];
    }
    for (int drift = -3; drift <= 3; drift++) {
        SspClock clock = {0};
        level = max_push = 0;
        put_display_copy(&clock, pcm, FRAMES+1);
        CHECK(!level && !clock.started);
        for (int period = 0; period < 3200; period++) {
            put_display_copy(&clock, pcm, FRAMES);
            level -= FRAMES + drift;
            CHECK(level > 512 && level < 2560);
            if (!drift) CHECK(level == 1536 && clock.phase == 0);
        }
        CHECK(drift <= 0 || max_push > FRAMES);
        CHECK(drift >= 0 || level > 1536);
    }
}
static BarePcmCopy q;
static int16_t input[2 * (COPY_FRAMES + 3)], out[2 * COPY_FRAMES];
void start(void) {
    test_scale(1280,720,640,480,0);
    test_scale(1280,720,640,480,1);
    test_scale(1024,600,320,200,0);
    test_scale(800,600,1024,768,0);
    test_scale(1366,768,641,481,0);
    test_scale(1024,768,640,400,1);
    cached_w=0;
    phones_level = 16;
    bare_settings_ssp_start();
    CHECK(phones_level == 12 && !dirty);
    restored_valid = true;
    restored.ui_version = 1;
    for (unsigned i = 0; i <= 16; ++i) {
        phones_level = restored.headphones = i;
        bare_settings_ssp_start();
        CHECK(phones_level == (int)i && !dirty);
    }
    restored.headphones = 255;
    dirty = true;
    bare_settings_ssp_start();
    CHECK(phones_level == 12 && dirty);
    simulating = true;
    check_clocks();
    simulating = false;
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
    use_lpe = true;
    check_audio_pair(true);
    use_lpe = false;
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
        print(arch, 'PASS: scaled rows, clipping, pitch, EDID, output availability, mirror failure, independent framebuffer, audio routing, SSP clock drift, PCM FIFO')
