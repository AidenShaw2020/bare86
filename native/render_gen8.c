/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "boot.h"
#include "render_gen8.h"

#include "gpu3d.h"
#include "render.h"
#include "x86.h"
#include <string.h>

enum {
    STAGE_LIMIT = 1024, STAGE_SMALL = 256 * 1024, STAGE_LARGE = STAGE_LIMIT * STAGE_LIMIT * 4,
    TILE_WIDTH_BYTES = 128, TILE_ROWS = 32, TILE_COLUMN_BYTES = 16,
    BLEND_FLAGS = WGPU_TRIANGLE_BLEND_DIFFUSE_ALPHA | WGPU_TRIANGLE_BLEND_ADDITIVE |
                  WGPU_TRIANGLE_BLEND_MULTIPLY,
    DEPTH_FLAGS = WGPU_TRIANGLE_DEPTH_TEST | WGPU_TRIANGLE_DEPTH_READ_ONLY | WGPU_TRIANGLE_COMPARE_MASK,
};

typedef struct {
    uint8_t *cpu;
    uint32_t gpu;
    bool failed;
} Gen8Scratch;

static bool enabled, initialized;
static Gen8Scratch color_stage[2], texture_stage[2], depth_stage[2];

typedef enum { GEN8_UNTESTED, GEN8_PASSED, GEN8_REJECTED } Gen8Qualification;
/* RGB565 and XRGB8888 use different color surface state. */
static Gen8Qualification color_qualification[2], fill_qualification[2];
static Gen8Qualification depth_qualification[2];
static Gen8Qualification projective_qualification;
typedef enum { GEN8_REPEAT, GEN8_CLAMP, GEN8_MIRROR } Gen8Address;
/* Index by U mode, V mode and filter. */
static Gen8Qualification address_qualification[3][3][2];

static unsigned stage_pitch(unsigned row_bytes)
{
    return (row_bytes + 63) & ~63u;
}

static Gen8Scratch *scratch(Gen8Scratch stages[2], unsigned bytes)
{
    const bool large = bytes > STAGE_SMALL;
    Gen8Scratch *stage = &stages[large];
    if (!stage->cpu && !stage->failed) {
        const unsigned pages = (large ? STAGE_LARGE : STAGE_SMALL) / 4096;
        stage->cpu = gpu3d_alloc(pages, &stage->gpu);
        stage->failed = !stage->cpu || !stage->gpu;
    }
    return stage->failed ? NULL : stage;
}

void bare_gen8_configure(void)
{
    uint32_t cpu[4];
    cpuid(1, 0, cpu);
    const uint32_t required = (1u << 19) | (1u << 26); /* CLFLUSH and SSE2/MFENCE */
    enabled = (cpu[3] & required) == required && ((cpu[1] >> 8) & 255u) == 8u &&
              gpu3d_probe();
    bare_serial(enabled ? "Bare86: experimental Cherryview WGPU candidate\n" :
                          "Bare86: Gen8 unavailable, using WGPU CPU renderer\n");
}

static bool open_gen8(void)
{
    if (initialized)
        return true;
    initialized = gpu3d_open();
    if (!initialized) {
        enabled = false;
        bare_serial("Bare86: Gen8 initialization failed, using WGPU CPU renderer\n");
    }
    return initialized;
}

static Gen8Scratch *draw_fill(unsigned width, unsigned height, unsigned pixel_bytes, uint32_t color)
{
    const unsigned row_bytes = width * pixel_bytes;
    const unsigned pitch = stage_pitch(row_bytes), bytes = pitch * height;
    const unsigned capacity = bytes > STAGE_SMALL ? STAGE_LARGE : STAGE_SMALL;
    const unsigned guarded_bytes = capacity - bytes >= 64 ? bytes + 64 : bytes;
    Gen8Scratch *stage = scratch(color_stage, bytes);
    if (!stage)
        return NULL;

    const bool color32 = pixel_bytes == 4;
    G3dVertex solid = {.a = 1.f};
    if (color32) {
        solid.r = (float)((color >> 16) & 255u) / 255.f;
        solid.g = (float)((color >> 8) & 255u) / 255.f;
        solid.b = (float)(color & 255u) / 255.f;
        solid.a = (float)(color >> 24) / 255.f;
    } else {
        solid.r = (float)(color >> 11) / 31.f;
        solid.g = (float)((color >> 5) & 63u) / 63.f;
        solid.b = (float)(color & 31u) / 31.f;
    }
    G3dVertex vertices[] = {solid, solid, solid, solid, solid, solid};
    vertices[1].x = vertices[3].x = vertices[5].x = (float)width;
    vertices[2].y = vertices[3].y = vertices[4].y = (float)height;
    const G3dTarget target = {.color = stage->gpu, .pitch = pitch, .width = width,
                              .height = height, .color_bgra8888 = color32};

    /* A differing low byte detects untouched pixels, even for zero fills. */
    const uint8_t guard = (uint8_t)~color;
    memset(stage->cpu, guard, guarded_bytes);
    gpu3d_flush_cpu(stage->cpu, guarded_bytes);
    if (!gpu3d_draw(&target, vertices, sizeof(vertices) / sizeof(vertices[0]))) {
        enabled = false;
        bare_serial("Bare86: Gen8 fill submission failed, using WGPU fallback\n");
        return NULL;
    }
    gpu3d_flush_cpu(stage->cpu, guarded_bytes);

    for (unsigned y = 0; y < height; ++y) {
        const uint8_t *row = stage->cpu + y * pitch;
        for (unsigned x = 0; x < row_bytes; x += pixel_bytes) {
            uint32_t actual = 0;
            memcpy(&actual, row + x, pixel_bytes);
            if (actual != color)
                return NULL;
        }
        for (unsigned x = row_bytes; x < pitch; ++x)
            if (row[x] != guard)
                return NULL;
    }
    for (unsigned x = bytes; x < guarded_bytes; ++x)
        if (stage->cpu[x] != guard)
            return NULL;
    return stage;
}

bool bare_gen8_fill(uint8_t *dst, uint32_t pitch, unsigned width, unsigned height,
                    unsigned pixel_bytes, uint32_t color)
{
    const bool color32 = pixel_bytes == 4;
    Gen8Qualification *qualified = &fill_qualification[color32];
    if (!enabled || *qualified == GEN8_REJECTED || (pixel_bytes != 2 && !color32) ||
        !width || !height || width > STAGE_LIMIT || height > STAGE_LIMIT ||
        pitch < width * pixel_bytes || !dst || !open_gen8())
        return false;

    if (*qualified == GEN8_UNTESTED) {
        if (!draw_fill(7, 3, pixel_bytes, color32 ? 0xc52ba6f1u : 0x4ab3u) ||
            !draw_fill(9, 5, pixel_bytes, color32 ? 0x00ff0380u : 0xfb01u))
            goto rejected;
        *qualified = GEN8_PASSED;
        bare_serial(color32 ? "Bare86: Gen8 XRGB8888 fill self-test passed\n" :
                              "Bare86: Gen8 RGB565 fill self-test passed\n");
    }

    if (!color32)
        color &= 0xffffu;
    Gen8Scratch *stage = draw_fill(width, height, pixel_bytes, color);
    if (!stage)
        goto rejected;

    const unsigned row_bytes = width * pixel_bytes, source_pitch = stage_pitch(row_bytes);
    for (unsigned y = 0; y < height; ++y)
        memcpy(dst + y * (size_t)pitch, stage->cpu + y * source_pitch, row_bytes);
    return true;

rejected:
    *qualified = GEN8_REJECTED;
    if (enabled)
        bare_serial(color32 ? "Bare86: Gen8 XRGB8888 fill readback rejected\n" :
                              "Bare86: Gen8 RGB565 fill readback rejected\n");
    return false;
}

static void texture_sampler_state(G3dTarget *state, uint32_t flags)
{
    state->bilinear = (flags & WGPU_TEXTURE_FILTER_LINEAR) != 0;
    const uint32_t mixed = flags & WGPU_TEXTURE_MIXED_AXES;
    const uint32_t mirror = flags & WGPU_TEXTURE_MIRROR_AXES;
    const bool independent = (mixed | mirror) != 0;
    state->clamp_to_edge = !(flags & WGPU_TEXTURE_REPEAT) && !independent;
    state->mirror_u = (mirror & WGPU_TEXTURE_MIRROR_U) != 0;
    state->mirror_v = (mirror & WGPU_TEXTURE_MIRROR_V) != 0;
    state->clamp_u = independent && !(mixed & WGPU_TEXTURE_REPEAT_U) && !state->mirror_u;
    state->clamp_v = independent && !(mixed & WGPU_TEXTURE_REPEAT_V) && !state->mirror_v;
}

static bool stage_texture(const uint8_t *lfb, const WgpuTriangleTexture *texture, G3dTarget *state)
{
    const unsigned pitch = stage_pitch(texture->width * sizeof(uint32_t));
    const unsigned bytes = pitch * texture->height;
    Gen8Scratch *stage = scratch(texture_stage, bytes);
    if (!stage)
        return false;

    for (unsigned y = 0; y < texture->height; ++y) {
        const uint8_t *src = lfb + texture->offset + y * texture->pitch;
        uint32_t *dst = (void *)(stage->cpu + y * pitch);
        for (unsigned x = 0; x < texture->width; ++x)
            dst[x] = 0xff000000u | bare_render_texel(src, texture, x);
    }
    gpu3d_flush_cpu(stage->cpu, bytes);
    state->texture = stage->gpu;
    state->tex_width = texture->width;
    state->tex_height = texture->height;
    state->tex_pitch = pitch;
    texture_sampler_state(state, texture->flags);
    return true;
}

static void copy_depth(uint8_t *tiled, unsigned tiled_pitch, uint8_t *linear, unsigned linear_pitch,
                       unsigned width_bytes, unsigned height, bool to_gpu)
{
    /* Tile Y stores each 16-byte column across 32 rows before the next column. */
    for (unsigned y = 0; y < height; ++y) {
        const unsigned row = y / TILE_ROWS * tiled_pitch * TILE_ROWS +
                             y % TILE_ROWS * TILE_COLUMN_BYTES;
        for (unsigned x = 0; x < width_bytes; x += TILE_COLUMN_BYTES) {
            const unsigned tile = x / TILE_WIDTH_BYTES * TILE_WIDTH_BYTES * TILE_ROWS;
            const unsigned column = x % TILE_WIDTH_BYTES * TILE_ROWS;
            uint8_t *gpu = tiled + row + tile + column;
            uint8_t *cpu = linear + y * linear_pitch + x;
            const unsigned remaining = width_bytes - x;
            const unsigned bytes = remaining < TILE_COLUMN_BYTES ? remaining : TILE_COLUMN_BYTES;
            if (to_gpu)
                memcpy(gpu, cpu, bytes);
            else
                memcpy(cpu, gpu, bytes);
        }
    }
}

static bool qualify_color(bool color32)
{
    Gen8Qualification *result = &color_qualification[color32];
    if (*result != GEN8_UNTESTED)
        return *result == GEN8_PASSED;
    *result = GEN8_REJECTED;

    enum { SIZE = 4, PITCH = 64 };
    Gen8Scratch *color = scratch(color_stage, SIZE * PITCH);
    if (!color)
        return false;
    const unsigned pixel_bytes = color32 ? 4 : 2;
    const uint32_t background = color32 ? 0x5c214b79u : 0x2179u;
    const uint32_t foreground = color32 ? 0x7fff0000u : 0xf800u;
    const float alpha = color32 ? 127.0f / 255.0f : 1.0f;
    const G3dVertex vertices[] = {
        {.x = 0, .y = 0, .r = 1, .a = alpha},
        {.x = SIZE, .y = 0, .r = 1, .a = alpha},
        {.x = 0, .y = 3, .r = 1, .a = alpha},
    };
    const G3dTarget target = {
        .color = color->gpu, .pitch = PITCH, .width = SIZE, .height = SIZE,
        .color_bgra8888 = color32,
    };
    memset(color->cpu, 0x39, SIZE * PITCH);
    for (unsigned y = 0; y < SIZE; ++y)
        for (unsigned x = 0; x < SIZE; ++x)
            memcpy(color->cpu + y * PITCH + x * pixel_bytes, &background, pixel_bytes);
    gpu3d_flush_cpu(color->cpu, SIZE * PITCH);
    if (!gpu3d_draw(&target, vertices, 3)) {
        enabled = false;
        bare_serial("Bare86: Gen8 color self-test submission failed, using WGPU CPU renderer\n");
        return false;
    }
    gpu3d_flush_cpu(color->cpu, SIZE * PITCH);
    for (unsigned y = 0; y < SIZE; ++y) {
        const uint8_t *row = color->cpu + y * PITCH;
        for (unsigned x = 0; x < SIZE; ++x) {
            uint32_t actual = 0;
            memcpy(&actual, row + x * pixel_bytes, pixel_bytes);
            const uint32_t expected = 3 * (2 * x + 1) + 4 * (2 * y + 1) < 24 ?
                                      foreground : background;
            if (actual != expected)
                goto mismatch;
        }
        for (unsigned x = SIZE * pixel_bytes; x < PITCH; ++x)
            if (row[x] != 0x39)
                goto mismatch;
    }
    *result = GEN8_PASSED;
    bare_serial(color32 ? "Bare86: Gen8 XRGB8888 color self-test passed\n" :
                          "Bare86: Gen8 RGB565 color self-test passed\n");
    return true;

mismatch:
    bare_serial(color32 ? "Bare86: Gen8 XRGB8888 color self-test mismatch\n" :
                          "Bare86: Gen8 RGB565 color self-test mismatch\n");
    return false;
}

static bool qualify_depth(unsigned pixel_bytes)
{
    const bool color32 = pixel_bytes == 4;
    Gen8Qualification *result = &depth_qualification[color32];
    if (*result != GEN8_UNTESTED)
        return *result == GEN8_PASSED;
    *result = GEN8_REJECTED;

    enum { WIDTH = 4, HEIGHT = 4, COLOR_PITCH = 64, Z = 0x4567 };
    Gen8Scratch *color = scratch(color_stage, COLOR_PITCH * HEIGHT);
    Gen8Scratch *depth = scratch(depth_stage, TILE_WIDTH_BYTES * TILE_ROWS);
    if (!color || !depth)
        return false;

    const uint32_t background = color32 ? 0x35212b71u : 0x2b71u;
    const uint32_t foreground = color32 ? 0x7fff0000u : 0xf800u;
    const float alpha = color32 ? 127.0f / 255.0f : 1.0f;
    const float z = (float)Z / 65535.0f;
    const G3dVertex vertices[] = {
        {.x = 0, .y = 0, .r = 1, .a = alpha, .z = z},
        {.x = WIDTH, .y = 0, .r = 1, .a = alpha, .z = z},
        {.x = 0, .y = 3, .r = 1, .a = alpha, .z = z},
    };
    G3dTarget target = {
        .color = color->gpu, .pitch = COLOR_PITCH, .width = WIDTH, .height = HEIGHT,
        .color_bgra8888 = color32, .depth = depth->gpu, .depth_pitch = TILE_WIDTH_BYTES,
        .depth_rows = TILE_ROWS, .depth_write = true,
    };
    /* Each mask selects stored depths below, equal to or above the incoming Z. */
    static const uint8_t pass_masks[] = {7, 0, 4, 2, 6, 1, 5, 3};
    for (unsigned trial = 0; trial <= G3D_DEPTH_GEQUAL + 1; ++trial) {
        const bool read_only = trial > G3D_DEPTH_GEQUAL;
        target.depth_compare = read_only ? G3D_DEPTH_LESS : (G3dDepthCompare)trial;
        target.depth_write = !read_only;

        uint16_t linear[HEIGHT][WIDTH];
        for (unsigned y = 0; y < HEIGHT; ++y) {
            uint8_t *row = color->cpu + y * COLOR_PITCH;
            for (unsigned x = 0; x < WIDTH; ++x) {
                if (color32) ((uint32_t *)row)[x] = background;
                else ((uint16_t *)row)[x] = (uint16_t)background;
                linear[y][x] = Z - 1 + (x + y) % 3;
            }
        }
        copy_depth(depth->cpu, TILE_WIDTH_BYTES, (void *)linear, sizeof(linear[0]),
                   sizeof(linear[0]), HEIGHT, true);
        gpu3d_flush_cpu(color->cpu, COLOR_PITCH * HEIGHT);
        gpu3d_flush_cpu(depth->cpu, TILE_WIDTH_BYTES * TILE_ROWS);
        if (!gpu3d_draw(&target, vertices, 3)) {
            enabled = false;
            bare_serial("Bare86: Gen8 Z16 self-test submission failed, using WGPU CPU renderer\n");
            return false;
        }
        gpu3d_flush_cpu(color->cpu, COLOR_PITCH * HEIGHT);
        gpu3d_flush_cpu(depth->cpu, TILE_WIDTH_BYTES * TILE_ROWS);
        copy_depth(depth->cpu, TILE_WIDTH_BYTES, (void *)linear, sizeof(linear[0]),
                   sizeof(linear[0]), HEIGHT, false);
        for (unsigned y = 0; y < HEIGHT; ++y) {
            const uint8_t *row = color->cpu + y * COLOR_PITCH;
            for (unsigned x = 0; x < WIDTH; ++x) {
                /* No pixel center lies exactly on this triangle's diagonal. */
                const bool covered = 3 * (2 * x + 1) + 4 * (2 * y + 1) < 24;
                const unsigned column_depth = (x + y) % 3;
                const bool passes = covered && (pass_masks[target.depth_compare] & (1u << column_depth));
                const uint32_t expected_color = passes ? foreground : background;
                const uint16_t expected_depth = passes && !read_only ? Z : Z - 1 + column_depth;
                const uint32_t actual = color32 ? ((const uint32_t *)row)[x] : ((const uint16_t *)row)[x];
                if (actual != expected_color || linear[y][x] != expected_depth) {
                    bare_serial(color32 ? "Bare86: Gen8 XRGB8888 Z16 self-test mismatch\n" :
                                          "Bare86: Gen8 RGB565 Z16 self-test mismatch\n");
                    return false;
                }
            }
        }
    }

    *result = GEN8_PASSED;
    bare_serial(color32 ? "Bare86: Gen8 XRGB8888 Z16 self-test passed\n" :
                          "Bare86: Gen8 RGB565 Z16 self-test passed\n");
    return true;
}

static bool qualify_projective_texture(void)
{
    if (projective_qualification != GEN8_UNTESTED)
        return projective_qualification == GEN8_PASSED;
    projective_qualification = GEN8_REJECTED;

    enum { SIZE = 4, PITCH = 64 };
    Gen8Scratch *color = scratch(color_stage, SIZE * PITCH);
    Gen8Scratch *texture = scratch(texture_stage, SIZE * PITCH);
    if (!color || !texture)
        return false;
    memset(color->cpu, 0, SIZE * PITCH);
    memset(texture->cpu, 0, SIZE * PITCH);
    for (unsigned y = 0; y < SIZE; ++y) {
        uint32_t *row = (void *)(texture->cpu + y * PITCH);
        for (unsigned x = 0; x < SIZE; ++x)
            row[x] = 0xff000000u | ((x + 1) * 32u << 16) | ((y + 1) * 32u << 8);
    }
    const G3dVertex vertices[] = {
        {.x = 0, .y = 0, .r = 1, .g = 1, .b = 1, .a = 1, .q = .25f},
        {.x = SIZE, .y = 0, .r = 1, .g = 1, .b = 1, .a = 1, .s = 1, .q = 1},
        {.x = 0, .y = 3, .r = 1, .g = 1, .b = 1, .a = 1, .t = .25f, .q = .25f},
    };
    const G3dTarget target = {
        .color = color->gpu, .pitch = PITCH, .width = SIZE, .height = SIZE,
        .color_bgra8888 = true, .texture = texture->gpu, .tex_pitch = PITCH,
        .tex_width = SIZE, .tex_height = SIZE, .projective_texture = true, .clamp_to_edge = true,
    };
    gpu3d_flush_cpu(color->cpu, SIZE * PITCH);
    gpu3d_flush_cpu(texture->cpu, SIZE * PITCH);
    if (!gpu3d_draw(&target, vertices, 3)) {
        enabled = false;
        bare_serial("Bare86: Gen8 projective self-test submission failed, using WGPU CPU renderer\n");
        return false;
    }
    gpu3d_flush_cpu(color->cpu, SIZE * PITCH);
    for (unsigned y = 0; y < SIZE; ++y) {
        const uint32_t *row = (const void *)(color->cpu + y * PITCH);
        for (unsigned x = 0; x < SIZE; ++x) {
            uint32_t expected = 0;
            const unsigned center_x = 2 * x + 1, center_y = 2 * y + 1;
            if (3 * center_x + 4 * center_y < 24) {
                /* Point sampling of the rational U,V at the pixel center. */
                const unsigned denominator = 8 + 3 * center_x;
                const unsigned u = 16 * center_x / denominator;
                const unsigned v = 32 * center_y / (6 * denominator);
                expected = 0xff000000u | ((u + 1) * 32u << 16) | ((v + 1) * 32u << 8);
            }
            if (row[x] != expected) {
                bare_serial("Bare86: Gen8 projective texture self-test mismatch\n");
                return false;
            }
        }
    }
    projective_qualification = GEN8_PASSED;
    bare_serial("Bare86: Gen8 projective texture self-test passed\n");
    return true;
}

static bool qualify_texture_address(uint32_t flags)
{
    const Gen8Address u = flags & WGPU_TEXTURE_MIRROR_U ? GEN8_MIRROR :
                          flags & WGPU_TEXTURE_REPEAT_U ? GEN8_REPEAT : GEN8_CLAMP;
    const Gen8Address v = flags & WGPU_TEXTURE_MIRROR_V ? GEN8_MIRROR :
                          flags & WGPU_TEXTURE_REPEAT_V ? GEN8_REPEAT : GEN8_CLAMP;
    const bool bilinear = (flags & WGPU_TEXTURE_FILTER_LINEAR) != 0;
    Gen8Qualification *result = &address_qualification[u][v][bilinear];
    if (*result != GEN8_UNTESTED)
        return *result == GEN8_PASSED;
    *result = GEN8_REJECTED;

    enum { SIZE = 4, PITCH = 64 };
    Gen8Scratch *color = scratch(color_stage, SIZE * PITCH);
    Gen8Scratch *texture = scratch(texture_stage, SIZE * PITCH);
    if (!color || !texture)
        return false;

    memset(color->cpu, 0, SIZE * PITCH);
    memset(texture->cpu, 0, SIZE * PITCH);
    for (unsigned y = 0; y < SIZE; ++y) {
        uint32_t *row = (void *)(texture->cpu + y * PITCH);
        for (unsigned x = 0; x < SIZE; ++x)
            row[x] = 0xff000000u | ((x + 1) * 32u << 16) | ((y + 1) * 32u << 8);
    }

    /* A repeated coordinate crosses the bilinear seam. The reflected
     * coordinate samples the high texels, distinct from clamp and wrap. */
    const float repeated = bilinear ? 1.0f : 1.3125f;
    const float mirrored = bilinear ? 1.25f : 1.4375f;
    const float s = u == GEN8_REPEAT ? repeated : u == GEN8_MIRROR ? mirrored : 1.25f;
    const float t = v == GEN8_REPEAT ? repeated : v == GEN8_MIRROR ? mirrored : -.25f;
    const G3dVertex vertices[] = {
        {.x = 0, .y = 0, .r = 1, .g = 1, .b = 1, .a = 1, .s = s, .t = t},
        {.x = SIZE, .y = 0, .r = 1, .g = 1, .b = 1, .a = 1, .s = s, .t = t},
        {.x = 0, .y = 3, .r = 1, .g = 1, .b = 1, .a = 1, .s = s, .t = t},
    };
    G3dTarget target = {
        .color = color->gpu, .pitch = PITCH, .width = SIZE, .height = SIZE,
        .color_bgra8888 = true, .texture = texture->gpu, .tex_pitch = PITCH,
        .tex_width = SIZE, .tex_height = SIZE,
    };
    texture_sampler_state(&target, flags);
    gpu3d_flush_cpu(color->cpu, SIZE * PITCH);
    gpu3d_flush_cpu(texture->cpu, SIZE * PITCH);
    if (!gpu3d_draw(&target, vertices, 3)) {
        enabled = false;
        bare_serial("Bare86: Gen8 mixed address self-test submission failed, using WGPU CPU renderer\n");
        return false;
    }
    gpu3d_flush_cpu(color->cpu, SIZE * PITCH);
    const unsigned wrapped = bilinear ? 80u : 64u;
    const unsigned reflected = bilinear ? 112u : 96u;
    const unsigned red = u == GEN8_REPEAT ? wrapped : u == GEN8_MIRROR ? reflected : 128u;
    const unsigned green = v == GEN8_REPEAT ? wrapped : v == GEN8_MIRROR ? reflected : 32u;
    const uint32_t sample = 0xff000000u | (red << 16) | (green << 8);
    for (unsigned y = 0; y < SIZE; ++y) {
        const uint32_t *row = (const void *)(color->cpu + y * PITCH);
        for (unsigned x = 0; x < SIZE; ++x) {
            const uint32_t expected = 3 * (2 * x + 1) + 4 * (2 * y + 1) < 24 ? sample : 0;
            if (row[x] != expected) {
                bare_serial("Bare86: Gen8 mixed address self-test mismatch\n");
                return false;
            }
        }
    }
    *result = GEN8_PASSED;
    bare_serial("Bare86: Gen8 mixed address self-test passed\n");
    return true;
}

static bool texture_overlaps_destination(const WgpuTriangleCommand *cmd,
                                         const WgpuTriangleTexture *texture)
{
    const uint32_t row = texture->width * texture->pixel_bytes;
    return !wgpu_triangle_surfaces_disjoint(texture->offset, texture->pitch, row, texture->height,
                cmd->color_offset, cmd->color_pitch, cmd->width * cmd->pixel_bytes, cmd->height) ||
           ((cmd->flags & WGPU_TRIANGLE_DEPTH_TEST) && !(cmd->flags & WGPU_TRIANGLE_DEPTH_READ_ONLY) &&
            !wgpu_triangle_surfaces_disjoint(texture->offset, texture->pitch, row, texture->height,
                cmd->depth_offset, cmd->depth_pitch, cmd->width * 2u, cmd->height));
}

bool bare_gen8_triangle(uint8_t *lfb, const WgpuTriangleCommand *command,
                        const WgpuTriangleTexture *texture)
{
    const unsigned pixel_bytes = command->pixel_bytes;
    const bool depth = (command->flags & WGPU_TRIANGLE_DEPTH_TEST) != 0;
    const unsigned compare = (command->flags & WGPU_TRIANGLE_COMPARE_MASK) >> WGPU_TRIANGLE_COMPARE_SHIFT;
    if (!enabled || (command->flags & ~(WGPU_TRIANGLE_GOURAUD | DEPTH_FLAGS | BLEND_FLAGS |
                                        WGPU_TRIANGLE_ALPHA_TEST_FLAGS)) ||
        (pixel_bytes != 2 && pixel_bytes != 4) || compare > WGPU_DEPTH_ALWAYS)
        return false;
    const bool gouraud = (command->flags & WGPU_TRIANGLE_GOURAUD) != 0;
    const uint32_t z = command->vertices[0].z;
    /* Use GPU shading and the exact portable depth test for varying Z.
     * Flat untextured color has no shading work worth offloading. */
    const bool varying_depth = depth && (z != command->vertices[1].z || z != command->vertices[2].z);
    const bool blend = (command->flags & BLEND_FLAGS) ||
                       (texture && (texture->flags & WGPU_TEXTURE_BLEND_ALPHA));
    /* CPU coverage, depth and blend rules apply before publishing staged RGB. */
    const bool composite = varying_depth || blend || (command->flags & WGPU_TRIANGLE_ALPHA_TEST);
    if (composite && ((!texture && !gouraud) || compare == WGPU_DEPTH_NEVER))
        return false;
    const bool gpu_depth = depth && !composite;
    const bool projective = texture && (texture->vertices[0].q != texture->vertices[1].q ||
                                       texture->vertices[0].q != texture->vertices[2].q);
    if (texture && (!texture->width || !texture->height || texture->width > STAGE_LIMIT ||
        texture->height > STAGE_LIMIT ||
        ((projective || composite) && texture_overlaps_destination(command, texture))))
        return false;

    uint32_t left = command->vertices[0].x, top = command->vertices[0].y;
    uint32_t right = left, bottom = top;
    for (unsigned i = 1; i < 3; ++i) {
        const WgpuTriangleVertex *v = &command->vertices[i];
        if (v->x < left) left = v->x;
        if (v->y < top) top = v->y;
        if (v->x > right) right = v->x;
        if (v->y > bottom) bottom = v->y;
    }
    const uint32_t step = WGPU_TRIANGLE_SUBPIXEL;
    left /= step;
    top /= step;
    right = (right + step - 1) / step;
    bottom = (bottom + step - 1) / step;
    const uint32_t width = right - left, height = bottom - top;
    if (!width || !height || width > STAGE_LIMIT || height > STAGE_LIMIT)
        return false;

    if (!open_gen8())
        return false;

    if (!qualify_color(composite || pixel_bytes == 4))
        return false;
    if (texture && (texture->flags & (WGPU_TEXTURE_MIXED_AXES | WGPU_TEXTURE_MIRROR_AXES)) &&
        !qualify_texture_address(texture->flags))
        return false;
    if (projective && !qualify_projective_texture())
        return false;
    if (gpu_depth && !qualify_depth(pixel_bytes))
        return false;

    const uint32_t row_bytes = width * (composite ? 4u : pixel_bytes), pitch = stage_pitch(row_bytes);
    const uint32_t stage_bytes = height * pitch;
    Gen8Scratch *stage = scratch(color_stage, stage_bytes);
    if (!stage)
        return false;

    G3dTarget state = {.color = stage->gpu, .pitch = pitch, .width = width, .height = height,
                       .color_bgra8888 = composite || pixel_bytes == 4,
                       .projective_texture = projective};
    if (texture && !stage_texture(lfb, texture, &state))
        return false;

    Gen8Scratch *depth_buffer = NULL;
    uint8_t *depth_pixels = NULL;
    unsigned depth_bytes = 0;
    if (gpu_depth) {
        static const G3dDepthCompare modes[] = {
            G3D_DEPTH_LESS, G3D_DEPTH_NEVER, G3D_DEPTH_LESS, G3D_DEPTH_EQUAL,
            G3D_DEPTH_LEQUAL, G3D_DEPTH_GREATER, G3D_DEPTH_NOT_EQUAL, G3D_DEPTH_GEQUAL, G3D_DEPTH_ALWAYS,
        };
        state.depth_pitch = (width * 2 + TILE_WIDTH_BYTES - 1) & ~(TILE_WIDTH_BYTES - 1u);
        state.depth_rows = (height + TILE_ROWS - 1) & ~(TILE_ROWS - 1u);
        state.depth_write = !(command->flags & WGPU_TRIANGLE_DEPTH_READ_ONLY);
        state.depth_compare = modes[compare];
        depth_bytes = state.depth_pitch * state.depth_rows;
        depth_buffer = scratch(depth_stage, depth_bytes);
        if (!depth_buffer)
            return false;
        state.depth = depth_buffer->gpu;
        depth_pixels = lfb + command->depth_offset + top * command->depth_pitch + left * 2;
        copy_depth(depth_buffer->cpu, state.depth_pitch, depth_pixels, command->depth_pitch,
                   width * 2, height, true);
        gpu3d_flush_cpu(depth_buffer->cpu, depth_bytes);
    }

    uint8_t *target = lfb + command->color_offset + top * command->color_pitch + left * pixel_bytes;
    if (composite)
        memset(stage->cpu, 0, stage_bytes);
    else
        for (uint32_t y = 0; y < height; ++y)
            memcpy(stage->cpu + y * pitch, target + y * command->color_pitch, row_bytes);
    gpu3d_flush_cpu(stage->cpu, stage_bytes);

    const uint32_t colors[3] = {command->color, command->color1, command->color2};
    G3dVertex vertices[3];
    for (unsigned i = 0; i < 3; ++i) {
        const WgpuTriangleVertex *v = &command->vertices[i];
        G3dVertex out = {
            .x = (float)(v->x - left * step) / step,
            .y = (float)(v->y - top * step) / step, .a = 1.0f,
            .z = gpu_depth ? (float)z / 65535.0f : 0.0f,
        };
        if (pixel_bytes == 4 && !composite)
            out.a = !texture && !gouraud ? (float)(colors[0] >> 24) / 255.0f : 0.0f;
        if (!texture && !gouraud && pixel_bytes == 2) {
            out.r = (float)(colors[0] >> 11) / 31.0f;
            out.g = (float)((colors[0] >> 5) & 63u) / 63.0f;
            out.b = (float)(colors[0] & 31u) / 31.0f;
        } else {
            uint32_t rgb = colors[gouraud ? i : 0];
            if (!gouraud && pixel_bytes == 2)
                rgb = bare_render_rgb565((uint16_t)rgb);
            if (texture && !(texture->flags & WGPU_TEXTURE_MODULATE))
                rgb = 0xffffffu;
            out.r = (float)((rgb >> 16) & 255u) / 255.0f;
            out.g = (float)((rgb >> 8) & 255u) / 255.0f;
            out.b = (float)(rgb & 255u) / 255.0f;
        }
        if (texture) {
            out.s = (float)(int32_t)texture->vertices[i].u / WGPU_TEXTURE_ONE;
            out.t = (float)(int32_t)texture->vertices[i].v / WGPU_TEXTURE_ONE;
            if (projective) {
                out.q = (float)texture->vertices[i].q / 65536.0f;
                out.s *= out.q;
                out.t *= out.q;
            }
        }
        vertices[i] = out;
    }
    if (!gpu3d_draw(&state, vertices, 3)) {
        /* A failed submission may have touched private scratch only. Never
         * reuse those pages or publish them to the guest after a failure. */
        enabled = false;
        bare_serial("Bare86: Gen8 draw failed, using WGPU CPU renderer\n");
        return false;
    }
    gpu3d_flush_cpu(stage->cpu, stage_bytes);
    if (composite) {
        bare_render_commit_shaded(lfb, command, texture, stage->cpu, pitch, false);
        static bool reported_blend, reported_varying;
        if (blend && !reported_blend) {
            bare_serial("Bare86: Gen8 shaded WGPU triangle with portable blending\n");
            reported_blend = true;
        }
        if (varying_depth && !reported_varying) {
            bare_serial("Bare86: Gen8 shaded WGPU triangle with portable varying depth\n");
            reported_varying = true;
        }
        return true;
    }
    for (uint32_t y = 0; y < height; ++y)
        memcpy(target + y * command->color_pitch, stage->cpu + y * pitch, row_bytes);
    if (gpu_depth && state.depth_write) {
        gpu3d_flush_cpu(depth_buffer->cpu, depth_bytes);
        copy_depth(depth_buffer->cpu, state.depth_pitch, depth_pixels, command->depth_pitch,
                   width * 2, height, false);
    }
    static bool reported;
    if (!reported) {
        bare_serial("Bare86: Gen8 completed WGPU opaque triangle\n");
        reported = true;
    }
    return true;
}

