/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "framebuffer.h"
#include "x86.h"

enum { LOGO_WIDTH = 640, LOGO_HEIGHT = 424 };

extern const uint8_t bare_logo_pixels[];

static uint32_t splash_pixel(const uint8_t *rgb, uint32_t format)
{
    return bare_pack_color(format, (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2]);
}

void bare_splash(const BareFramebuffer *fb)
{
    uint32_t width = fb->width - fb->width / 12;
    uint32_t height = fb->height - fb->height / 12;
    if (width > LOGO_WIDTH * 2)
        width = LOGO_WIDTH * 2;
    if (height > LOGO_HEIGHT * 2)
        height = LOGO_HEIGHT * 2;

    if (width * LOGO_HEIGHT > height * LOGO_WIDTH)
        width = height * LOGO_WIDTH / LOGO_HEIGHT;
    else
        height = width * LOGO_HEIGHT / LOGO_WIDTH;
    if (!width || !height)
        return;

    uint32_t left = (fb->width - width) / 2, top = (fb->height - height) / 2;
    uint32_t background = splash_pixel(bare_logo_pixels, fb->format);
    const unsigned bytes = bare_pixel_bytes(fb->format);
    volatile uint8_t *line = (void *)(uintptr_t)fb->span.base;
    for (uint32_t y = 0; y < fb->height; ++y) {
        for (uint32_t x = 0; x < fb->width; ++x)
            bare_store_pixel(line, x, bytes, background);
        if (y >= top && y - top < height) {
            unsigned row = (y - top) * LOGO_HEIGHT / height;
            const uint8_t *source = bare_logo_pixels + row * LOGO_WIDTH * 3;
            for (uint32_t x = 0; x < width; ++x) {
                unsigned column = x * LOGO_WIDTH / width;
                bare_store_pixel(line, left + x, bytes, splash_pixel(source + column * 3, fb->format));
            }
        }
        line += fb->stride_bytes;
        bare_time_us();
    }
    bare_serial("Bare86: splash displayed\n");
    uint64_t deadline = bare_time_us() + 900000;
    while (bare_time_us() < deadline)
        cpu_pause();
}
