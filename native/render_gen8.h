/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BARE86_RENDER_GEN8_H
#define BARE86_RENDER_GEN8_H

#include <stdbool.h>
#include "wgpu_triangle.h"

bool bare_gen8_configure(void);
bool bare_gen8_fill(uint8_t *dst, uint32_t pitch, unsigned width, unsigned height,
                    unsigned pixel_bytes, uint32_t color);
bool bare_gen8_triangle(uint8_t *lfb, const WgpuTriangleCommand *command,
                        const WgpuTriangleTexture *texture);

int bare_gen8_texture_prefix(uint8_t *lfb, const WgpuTextureTriangleCommand *commands, unsigned count);

#endif
