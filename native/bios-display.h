/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_BIOS_DISPLAY_H
#define BARE86_BIOS_DISPLAY_H
#include "install-display.h"
extern void bios_line(unsigned position, const char *s, unsigned count, unsigned color);

static void plane(unsigned mask)
{
    out(0x3c4, 2);
    out(0x3c5, mask);
}

/* Use the 25-row EGA-compatible VGA layout. Keep all four planes
 * below 32 KiB while legacy USB firmware is servicing disk calls. */
static unsigned bios_row(unsigned row)
{
    return row >= 20 ? row - 5 : row >= 10 ? row - 3 : row >= 4 ? row - 1 : row;
}

static void rectangle(unsigned x, unsigned y, unsigned w, unsigned h, unsigned color)
{
    if (y == 0) {
        h = 350;
    } else if (y == 300) {
        y = 198;
    } else if (y == 458) {
        y = 332;
    } else if (y >= 320) {
        y = 210 + (y - 320) * 7 / 8;
        h = h * 7 / 8;
    } else if (y % 16 == 0) {
        y = bios_row(y / 16) * 14;
        h = h / 16 * 14;
    }
    if (!w || y >= 350 || h > 350 - y)
        return;
    for (unsigned bit = 1; bit <= 8; bit <<= 1) {
        plane(bit);
        unsigned dest = y * 80 + x, rows = h;
        while (rows--) {
            unsigned offset = dest, n = w;
            __asm__ volatile("pushw %%es; pushw $0xa000; popw %%es; rep stosb; popw %%es"
                             : "+D"(offset), "+c"(n) : "a"((color & bit) ? 255 : 0) : "memory");
            dest += 80;
        }
    }
    plane(15);
}

static void caption(unsigned row, unsigned center, const char *text, unsigned color)
{
    unsigned len = 0;
    while (text[len] && len < 78)
        ++len;
    bios_line(bios_row(row) * 256 + (center * 2 - len) / 2, text, len, color);
}

#endif
