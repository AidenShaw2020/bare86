/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Bare86 diagnostic floppy. All I/O below runs in the virtual PC. */
#include <stdint.h>
#include <stdbool.h>
#include "font8x16.h"

enum { BASE, DIM, GRID, PHOSPHOR, LIGHT, AMBER, RED, BLUE, WHITE, GREEN };
enum { WAITING, PASS, FAIL, SKIP, UNAVAILABLE };
enum { ESC = 1, SPACE = 57, ENTER = 28 };
volatile unsigned ticks;
static volatile uint8_t *vga;
static unsigned pci(unsigned a);

static void vbe(uint16_t index, uint16_t value)
{
    __asm__ volatile("outw %0,%1" :: "a"(index), "d"((uint16_t)0x1ce));
    __asm__ volatile("outw %0,%1" :: "a"(value), "d"((uint16_t)0x1cf));
}

/* The diagnostic guest has Bare86's PCI VGA with the Bochs VBE registers. */
static bool screen(void)
{
    unsigned addr = 0x80000000;
    while (addr < 0x80010000 && pci(addr) != 0x11111234)
        addr += 0x800;
    if (addr == 0x80010000) return false;
    unsigned base = pci(addr+16) & ~15u;
    if (base < 0x2000000 || base > 0xfff00000) return false;
    unsigned cmd = pci(addr+4);
    __asm__ volatile("outw %w0,%1" :: "a"(cmd | 2), "d"((uint16_t)0xcfc));
    vga = (void *)base;
    vbe(4, 0);
    vbe(1, 640);
    vbe(2, 480);
    vbe(3, 8);
    vbe(4, 0x41);
    return true;
}
static unsigned results[10];

static inline void out(unsigned short port, uint8_t v)
{
    __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(port));
}
static inline uint8_t in(unsigned short port)
{
    uint8_t v;
    __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(port));
    return v;
}
static void log_line(const char *s)
{
    while (*s)
        out(0x3f8, *s++);
    out(0x3f8, '\n');
}
static int poll(void)
{
    unsigned status = in(0x64);
    if (!(status & 1))
        return 0;
    unsigned c = in(0x60);
    return (status & 32) || (c & 128) ? 0 : (int)c;
}
static bool skip(int c) { return c == ESC || c == SPACE; }
static bool pause_ticks(unsigned n)
{
    unsigned start = ticks;
    while (ticks - start < n) {
        if (skip(poll()))
            return false;
        __asm__ volatile("hlt");
    }
    return true;
}
static void fill(int x, int y, int w, int h, unsigned color)
{
    for (int j = 0; j < h; ++j) {
        volatile uint8_t *p = vga + (y + j) * 640 + x;
        int n = w;
        __asm__ volatile("rep stosb" : "+D"(p), "+c"(n) : "a"(color) : "memory");
    }
}
static void label(int x, int y, const char *s, unsigned color)
{
    for (; *s && x <= 632; x += 8, ++s)
        for (int j = 0; j < 16; ++j) {
            uint8_t b = font_8x16[16 * (unsigned char)*s + j];
            for (int i = 0; i < 8; ++i)
                if (b & (1 << i))
                    vga[(y + j) * 640 + x + i] = color;
        }
}
static void center(int y, const char *s, unsigned color)
{
    int len = 0;
    while (s[len]) ++len;
    label(320 - 4*len, y, s, color);
}

/* Draw the test patterns in a double-size viewport with native text. */
static void box(int x, int y, int w, int h, unsigned color)
{
    fill(x*2, 40+y*2, w*2, h*2, color);
}
static void text(int x, int y, const char *s, unsigned color)
{
    label(2*x, 40+2*y, s, color);
}
static void hud(const char *title)
{
    fill(0, 0, 640, 480, BASE);
    fill(10, 48, 620, 386, GRID);
    fill(11, 49, 618, 384, DIM);
    fill(12, 50, 616, 36, RED);
    center(60, title + 7, WHITE);
    log_line(title);
}
static unsigned confirm(const char *s)
{
    box(6, 144, 308, 28, BASE);
    center(344, s, AMBER);
    int choice = 0;
    log_line("B86 confirm");
    for (;;) {
        static const char *const labels[] = {"Yes", "No", "Skip"};
        for (int i = 0; i < 3; ++i)
            label(225 + i*82, 390, labels[i], choice == i ? AMBER : LIGHT);
        int c = poll();
        if (c == 0x4b || c == 0x48) choice = (choice+2)%3;
        if (c == 0x4d || c == 0x50) choice = (choice+1)%3;
        if (c == ENTER) return choice+1;
        if (skip(c)) return SKIP;
        __asm__ volatile("hlt");
    }
}
static unsigned video(void)
{
    hud("01  /  VGA 2D");
    for (int i = 0; i < 7; ++i)
        box(13 + i * 42, 34, 42, 48, ((int[]){WHITE, AMBER, PHOSPHOR, GREEN, BLUE, RED, BASE})[i]);
    for (int i = 0; i < 32; ++i)
        box(16 + i * 9, 86, 9, 18, 32 + i);
    for (int x = 0; x < 36; ++x)
        for (int y = 0; y < 4; ++y)
            box(16 + 8*x, 108 + 8*y, 8, 8, (x+y)&1 ? WHITE : BASE);
    if (vga[120*640+46] != WHITE || vga[120*640+480] != RED)
        return FAIL;
    return confirm("Color bars, gray ramp and checker?");
}

static void segment(int x, int y, int a, int b, int color)
{
    int dx = a-x, dy = b-y, n = dx < 0 ? -dx : dx, h = dy < 0 ? -dy : dy;
    if (h > n) n = h;
    if (!n) return;
    n *= 2;
    for (int i = 0; i <= n; ++i)
        vga[(40 + 2*y + 2*dy*i/n)*640 + 2*x + 2*dx*i/n] = color;
}

static unsigned pci(unsigned a)
{
    __asm__ volatile("outl %0,%1" :: "a"(a), "d"((uint16_t)0xcf8));
    __asm__ volatile("inl %1,%0" : "=a"(a) : "d"((uint16_t)0xcfc));
    return a;
}

/* Same emulated Voodoo2 path as native/tests/voodoo2.S. Leave VGA
 * selected and inspect the back buffer without swapping it on screen. */
static unsigned triangle(void)
{
    unsigned addr = 0x80000000;
    while (addr < 0x80010000 && pci(addr) != 0x0002121a)
        addr += 0x800;
    if (addr == 0x80010000)
        return UNAVAILABLE;
    unsigned base = pci(addr + 16) & 0xff000000;
    if (!base)
        return UNAVAILABLE;
    unsigned command = pci(addr + 4);
    __asm__ volatile("outw %w0,%1" :: "a"(command | 2), "d"((uint16_t)0xcfc));
    pci(addr + 0x40);
    out(0xcfc, 1);
    volatile uint32_t *r = (void *)base;
    r[0x214/4] = 160;
    r[0x218/4] = 150 << 11;
    r[0x20c/4] = 639 | (480 << 16);
    r[0x210/4] = 0x1c12;
    r[0x210/4] = 0x1c10;
    r[0x118/4] = 640;
    r[0x11c/4] = 480;
    r[0x114/4] = 0x40;
    r[0x148/4] = 0xff0000;
    r[0x130/4] = 0xffff;
    r[0x110/4] = 0x4600;
    r[0x124/4] = 0;
    r[0x104/4] = 0x4100;
    r[0x110/4] = 0x4630;
    r[2] = 128; r[3] = 128; r[4] = 896;
    r[5] = 128; r[6] = 128; r[7] = 896;
    r[9] = 255 << 12;
    r[11] = 0x1234 << 12;
    r[0x080/4] = 0;
    volatile uint16_t *p = (void *)(base + 0x400000);
    return p[16*1024+16] == 0x07e0 && p[60*1024+60] == 0xf800 ? PASS : FAIL;
}

static unsigned graphics(void)
{
    hud("02  /  3D PIPELINE");
    unsigned check = triangle();
    log_line(check == PASS ? "Voodoo2 RGB565 OK" : "Voodoo2 RGB565 unavailable or failed");
    text(18, 38, "VOODOO2", AMBER);
    text(18, 51, check == PASS ? "RGB565 OK" : check == FAIL ? "ERROR" : "N/A", LIGHT);
    text(18, 99, "CPU", PHOSPHOR);
    text(18, 111, "PROJECTION", PHOSPHOR);
    int s = 0, c = 1024;
    for (int frame = 0; frame < 42; ++frame) {
        int x[8], y[8];
        box(115, 30, 188, 112, BASE);
        for (int i = 0; i < 8; ++i) {
            int u = i&1 ? 1 : -1, v = i&2 ? 1 : -1, w = i&4 ? 1 : -1;
            int z = (u*s+w*c)/32, d = 180+z-9*v;
            x[i] = 208+(u*c-w*s)*136/32/d;
            y[i] = 85+(v*30+z/3)*136/d;
            for (int j = 1; j <= 4; j *= 2)
                if (i & j)
                    segment(x[i], y[i], x[i-j], y[i-j], j == 4 ? AMBER : PHOSPHOR);
        }
        s += c/7;
        c -= s/7;
        if (!pause_ticks(1))
            return SKIP;
    }
    unsigned answer = confirm("Did the wireframe cube rotate?");
    return answer == PASS ? check : answer;
}

static bool dsp(unsigned b)
{
    for (unsigned i = 0; i < 4096; ++i)
        if (!(in(0x22c) & 128)) {
            out(0x22c, b);
            return true;
        }
    return false;
}
static unsigned sound(void)
{
    hud("03  /  SOUND BLASTER");
    text(16, 62, "PCM  /  8 kHz  /  MONO", PHOSPHOR);
    text(16, 91, "Arcade launch  /  PCM effect", LIGHT);
    volatile uint8_t *wave = (void *)0x10000;
    unsigned phase = 0, noise = 231;
    for (int i = 0; i < 12288; ++i) {
        /* Rising motor, burst of air and a decaying twin echo. */
        phase += i < 4400 ? 800 + i : 1300 - (i - 4400) / 8;
        noise = noise * 1664525u + 1013904223u;
        int saw = ((phase >> 8) & 255) - 128;
        int hiss = (int)(noise >> 24) - 128;
        int body = (saw * (i < 4400 ? 3 : 1) + hiss * (i < 4400 ? 1 : 4)) / 9;
        int level = i < 4400 ? i + 1200 : 12288 - i;
        int echo = i > 1400 ? ((int)wave[i-1400] - 128) / 3 : 0;
        wave[i] = 128 + body * level / 7900 + echo;
    }
    out(0x226, 1);
    if (!pause_ticks(1)) { out(0x226, 0); return SKIP; }
    out(0x226, 0);
    if (!pause_ticks(1)) return SKIP;
    if (!(in(0x22e) & 128) || in(0x22a) != 0xaa)
        return UNAVAILABLE;
    out(10, 5); out(12, 0); out(2, 0); out(2, 0); out(3, 255);
    out(3, 47); out(0x83, 1); out(11, 0x49); out(10, 1);
    bool ok = dsp(0xd1) && dsp(0x41) && dsp(31) && dsp(64) && dsp(0xc0) &&
              dsp(0) && dsp(255) && dsp(47);
    bool done = ok && pause_ticks(31);
    dsp(0xd0); dsp(0xd3); out(10, 5); in(0x22e);
    return !ok ? FAIL : !done ? SKIP : confirm("Did you hear the launch effect?");
}

static void fm(unsigned reg, unsigned value)
{
    out(0x388, reg);
    for (int i = 0; i < 6; ++i) in(0x388);
    out(0x389, value);
    for (int i = 0; i < 35; ++i) in(0x388);
}
static unsigned music(void)
{
    hud("04  /  ADLIB   OPL2");
    text(16, 43, "Night drive   /   FM duet", PHOSPHOR);
    static const unsigned tune[] = {435,517,581,0,690,651,581,517, 387,435,517,0,581,0,517,387,
                                    345,435,517,581,651,0,581,517, 435,387,345,0,345,0,0,0};
    static const unsigned bass[] = {435,651,387,581,345,517,387,345};
    for (int ch = 0; ch < 2; ++ch) {
        fm(0x20+ch, 0x21+ch); fm(0x23+ch, 0x21);
        fm(0x40+ch, ch ? 0x1e : 0x26); fm(0x43+ch, ch ? 0x10 : 9);
        fm(0x60+ch, 0xf4); fm(0x63+ch, 0xf4);
        fm(0x80+ch, 0x48); fm(0x83+ch, 0x48);
        fm(0xc0+ch, 2);
    }
    for (int i = 0; i < 32; ++i) {
        unsigned n = tune[i], b = bass[i/4];
        if (n) {
            box(17+i*9, 130-n/12, 6, n/12, i%4 ? PHOSPHOR : AMBER);
            fm(0xa0, n);
            fm(0xb0, 0x30 | (n >> 8));
        }
        if (!(i & 1)) {
            fm(0xa1, b);
            fm(0xb1, 0x28 | (b >> 8));
        }
        bool done = pause_ticks(3);
        fm(0xb0, 0x10 | (n >> 8));
        if (!done || (i & 1)) fm(0xb1, 0x08 | (b >> 8));
        if (!done) return SKIP;
    }
    return confirm("Did you hear melody and bass?");
}
static unsigned keyboard(void)
{
    hud("05  /  KEYBOARD");
    text(18, 52, "PRESS THESE KEYS IN ORDER", LIGHT);
    const unsigned keys[] = {30,48,46,ENTER};
    for (unsigned i = 0; i < 4; ++i) {
        text(27+66*i, 90, ((const char *[]){"A","B","C","ENTER"})[i], AMBER);
        unsigned start = ticks;
        for (;;) {
            int c = poll();
            if (skip(c)) return SKIP;
            if (c == (int)keys[i]) break;
            if (ticks - start > 182) return FAIL;
            __asm__ volatile("hlt");
        }
        box(27+i*66, 104, 35, 3, PHOSPHOR);
    }
    return PASS;
}
static unsigned mouse(void)
{
    hud("06  /  MOUSE");
    text(16, 38, "Move, then click the left button", LIGHT);
    out(0x64, 0xa8); out(0x64, 0xd4); out(0x60, 0xf4);
    int x = 160, y = 100, p = 0;
    bool moved = false;
    uint8_t packet[3];
    unsigned start = ticks, result = UNAVAILABLE;
    box(x, y, 5, 5, AMBER);
    log_line("Mouse ready");
    while (ticks-start < 218) {
        int status = in(0x64);
        if (!(status & 1)) { __asm__ volatile("hlt"); continue; }
        uint8_t c = in(0x60);
        if (!(status & 32)) {
            if (skip(c)) { result = SKIP; break; }
            continue;
        }
        if (!p && (c == 0xfa || !(c & 8))) continue;
        packet[p++] = c;
        if (p != 3) continue;
        p = 0;
        result = FAIL;
        box(x, y, 5, 5, DIM);
        x += (int8_t)packet[1];
        y -= (int8_t)packet[2];
        if (x < 12) x = 12;
        if (x > 303) x = 303;
        if (y < 56) y = 56;
        if (y > 163) y = 163;
        box(x, y, 5, 5, AMBER);
        moved |= packet[1] || packet[2];
        if (moved && (packet[0]&1)) { result = PASS; break; }
    }
    out(0x64, 0xd4); out(0x60, 0xf5);
    return result;
}


static unsigned rate, tested;
static void metric(int x, int y, unsigned n, const char *unit)
{
    char buf[12];
    char *end = buf + 11;
    *end = 0;
    do { *--end = '0' + n % 10; n /= 10; } while (n);
    text(x, y, end, WHITE);
    text(x + (buf + 12 - end)*4, y, unit, PHOSPHOR);
    log_line(end);
    log_line(unit);
}

static unsigned processor(void)
{
    hud("07  /  CPU SPEED");
    text(18, 48, "Integer mix   /   Guest clock", PHOSPHOR);
    text(18, 67, "Shift, XOR and multiply", LIGHT);
    rate = 0;
    if (!pause_ticks(1)) return SKIP;
    unsigned start = ticks, total = 0, x = 1;
    do {
        for (int j = 0; j < 256; ++j)
            x = (x ^ (x >> 7)) * 1664525u + 1013904223u;
        __asm__ volatile("" : "+r"(x));
        total += 256;
        if (skip(poll())) return SKIP;
    } while (ticks - start < 18 && total < 0x0fffffff);
    unsigned elapsed = ticks - start;
    if (!elapsed) return FAIL;
    rate = (total / elapsed * 182u) / 10u;
    metric(18, 101, rate, "iterations/s");
    return pause_ticks(24) ? PASS : SKIP;
}

static unsigned memory(void)
{
    hud("08  /  GUEST RAM");
    text(18, 42, "32 MiB guest   /   30 MiB test", PHOSPHOR);
    text(18, 59, "Low and top MiB reserved", LIGHT);
    text(18, 75, "Address pattern and inverse", LIGHT);
    tested = 0;
    /* Write all pages before the read pass to catch mirrored blocks. */
    for (unsigned pass = 0; pass < 4; ++pass) {
        for (unsigned i = 0; i < 480; ++i) {
            unsigned *p = (void *)(0x100000 + (i << 16));
            unsigned n = 16384, pattern = (pass & 2 ? 0x55555555 : 0xaaaaaaaa) ^ i;
            if (skip(poll())) return SKIP;
            if (pass & 1) {
                unsigned char ok;
                __asm__ volatile("cld; repe scasl; sete %0" : "=q"(ok), "+D"(p), "+c"(n)
                                 : "a"(pattern) : "memory", "cc");
                if (!ok) return FAIL;
            } else {
                __asm__ volatile("cld; rep stosl" : "+D"(p), "+c"(n) : "a"(pattern) : "memory");
            }
            if ((i & 15) == 15) {
                box(18 + (pass*30 + i/16)*2, 101, 2, 6, PHOSPHOR);
                if (pass == 3) ++tested;
            }
        }
    }
    metric(18, 126, tested, "MiB verified");
    return pause_ticks(18) ? PASS : SKIP;
}

static bool ready(unsigned mask)
{
    unsigned start = ticks;
    do {
        unsigned s = in(0x1f7);
        if (!(s & 0x80))
            return !(s & 1) && (s & mask) == mask;
    } while (ticks - start < 18);
    return false;
}

static unsigned disk(void)
{
    hud("09  /  IDE DISK");
    text(18, 48, "Temporary 2 MiB RAM disk", PHOSPHOR);
    text(18, 65, "IDE write and read back  /  16 KiB", LIGHT);
    if (!pause_ticks(9)) return SKIP;
    out(0x1f6, 0xe0);
    if (in(0x1f7) == 255 || !ready(0x40)) return UNAVAILABLE;
    uint16_t sector[256];
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned lba = 1; lba <= 32; ++lba) {
            if (skip(poll())) return SKIP;
            out(0x1f2, 1); out(0x1f3, lba); out(0x1f4, 0); out(0x1f5, 0);
            out(0x1f7, pass ? 0x20 : 0x30);
            if (!ready(8)) return FAIL;
            uint16_t *p = sector;
            unsigned n = 256;
            if (!pass) {
                for (unsigned j = 0; j < 256; ++j) sector[j] = (lba << 8) | j;
                __asm__ volatile("rep outsw" : "+S"(p), "+c"(n) : "d"((uint16_t)0x1f0) : "memory");
            } else {
                __asm__ volatile("rep insw" : "+D"(p), "+c"(n) : "d"((uint16_t)0x1f0) : "memory");
                for (unsigned j = 0; j < 256; ++j)
                    if (sector[j] != ((lba << 8) | j)) return FAIL;
            }
            if (!ready(0x40)) return FAIL;
            box(18+(pass*32+lba-1)*4, 100, 4, 7, PHOSPHOR);
        }
    }
    log_line("IDE readback OK");
    return pause_ticks(15) ? PASS : SKIP;
}

static unsigned ethernet(void)
{
    hud("10  /  ETHERNET");
    text(18, 45, "NE2000   /   Packet RAM", PHOSPHOR);
    text(18, 63, "Offline test. No frames sent.", LIGHT);
    bool bound = *(volatile uint8_t *)0x7df4 == 1;
    text(18, 83, bound ? "Host driver attached" : "Host driver unavailable", AMBER);
    log_line(bound ? "Host NIC attached" : "Host NIC unavailable");
    if (!pause_ticks(10)) return SKIP;
    out(0x300, 0x21);
    out(0x30e, 0x48);
    out(0x30c, 0x20);
    out(0x300, 0x22);
    bool ok = true;
    for (int pass = 0; pass < 2; ++pass) {
        out(0x307, 0x40);
        out(0x308, 0); out(0x309, 0x40);
        out(0x30a, 0); out(0x30b, 1);
        out(0x300, pass ? 0x0a : 0x12);
        for (unsigned j = 0; j < 256; ++j) {
            if (!pass) out(0x310, j ^ 0x5a);
            else ok &= in(0x310) == (j ^ 0x5a);
        }
        ok &= !!(in(0x307) & 0x40);
    }
    out(0x300, 0x21);
    log_line(ok ? "NE2000 RAM OK" : "NE2000 RAM mismatch");
    text(18, 109, ok ? "256 bytes verified" : "Readback error", ok ? GREEN : RED);
    text(18, 127, "Cable and network untested", LIGHT);
    if (!pause_ticks(30)) return SKIP;
    return ok ? (bound ? PASS : UNAVAILABLE) : FAIL;
}

void diagnostic_main(void)
{
    out(0x3fb, 3);
    if (!screen()) {
        log_line("VBE framebuffer unavailable");
        for (;;) __asm__ volatile("hlt");
    }
    const uint8_t colors[][3] = {{4,6,9},{7,9,13},{14,17,22},{36,53,58},{50,53,57},
                                 {60,49,27},{56,23,23},{15,27,41},{63,63,63},{33,53,41}};
    out(0x3c8, 0);
    for (unsigned i = 0; i < sizeof(colors); ++i)
        out(0x3c9, ((const uint8_t *)colors)[i]);
    out(0x3c8, 32);
    for (int i = 0; i < 96; ++i)
        out(0x3c9, i/3*2);
    static const char *const names[] = {"VGA graphics  /  2D", "Voodoo2  /  3D", "Sound Blaster",
        "AdLib music", "Keyboard", "Mouse", "CPU speed", "Guest RAM", "IDE disk", "Ethernet"};
    static const char *const states[] = {"READY", "PASS", "FAIL", "SKIP", "N/A"};
    static unsigned (*const tests[])(void) = {video, graphics, sound, music, keyboard, mouse,
                                              processor, memory, disk, ethernet};
    int sel = 0, old = -1;
    for (;;) {
        /* Navigation touches only the former and current highlights. */
        if (old < 0) {
            fill(0, 0, 640, 480, BASE);
            fill(86, 32, 468, 416, GRID);
            fill(87, 33, 466, 414, DIM);
            fill(88, 34, 464, 38, RED);
            center(45, "HARDWARE TEST", WHITE);
            fill(100, 383, 440, 1, GRID);
        }
        for (int i = 0; i < 12; ++i) {
            if (old >= 0 && i != old && i != sel) continue;
            if (i >= 10) {
                int x = i == 10 ? 100 : 326;
                fill(x, 396, 214, 36, sel == i ? BLUE : GRID);
                label(x + (i == 10 ? 55 : 43), 406, i == 10 ? "Run all tests" :
                      "Restart computer", sel == i ? WHITE : LIGHT);
                continue;
            }
            int y = 92 + 28*i;
            fill(99, y-5, 442, 25, i == sel ? BLUE : DIM);
            label(120, y, names[i], i == sel ? WHITE : LIGHT);
            unsigned r = results[i];
            unsigned ink = r == PASS ? GREEN : r == FAIL ? RED : r ? AMBER : PHOSPHOR;
            fill(460, y+5, 6, 6, ink);
            label(479, y, states[r], ink);
            if (i == 6 && rate) metric(146, (y-40)/2, rate, "iter/s");
            if (i == 7 && tested) metric(146, (y-40)/2, tested, "MiB");
        }
        if (old < 0) log_line("HARDWARE TEST");
        old = sel;
        int k;
        do { __asm__ volatile("hlt"); k = poll(); } while (!k);
        if (k == 0x48 || k == 0x50 || k == 0x4b || k == 0x4d) {
            sel = (sel + (k == 0x48 || k == 0x4b ? 11 : 1)) % 12;
            continue;
        }
        if (k == ESC) { sel = 11; continue; }
        if (k != ENTER) continue;
        old = -1;
        if (sel == 11) {
            fill(116, 161, 408, 158, GRID);
            fill(118, 163, 404, 154, BASE);
            fill(118, 163, 404, 36, RED);
            center(173, "Restart computer?", WHITE);
            center(216, "Remove USB to boot the normal disk.", LIGHT);
            int focus = 0, painted = -1;
            log_line("Restart computer");
            for (unsigned start = ticks; ticks - start < 455;) {
                if (painted != focus) {
                    fill(150, 260, 160, 34, focus ? GRID : BLUE);
                    fill(330, 260, 160, 34, focus ? BLUE : GRID);
                    label(206, 269, "Cancel", WHITE);
                    label(382, 269, "Restart", WHITE);
                    painted = focus;
                }
                int answer = poll();
                if (answer == ESC) break;
                if (answer == 0x4b || answer == 0x48) focus = 0;
                if (answer == 0x4d || answer == 0x50) focus = 1;
                if (answer == ENTER) {
                    if (focus) out(0x64, 0xfe);
                    break;
                }
                __asm__ volatile("hlt");
            }
            continue;
        }
        for (int i = 0; i < 10; ++i) {
            if (sel != 10 && i != sel) continue;
            results[i] = tests[i]();
            log_line(states[results[i]]);
        }
    }
}
