/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * Tests for r3_draw_image: every pixel against the texel it should read, worked out on its own here (stretching,
 * wrapping, clipping far off screen, alpha, tint, bands). The UI's pictures and skins are tested in UI3DSR.
 *
 *   test_images
 */
#include "r3dsr.h"
#include "test_util.h"

#define W 160
#define H 120

static uint16_t color[W * H], depth[W * H];
static r3_context ctx;
static uint16_t texels[64];
static uint8_t coverage[64];
static r3_texture tex; /* 8 x 8, every texel different */

static void reset(uint16_t background)
{
    r3_init(&ctx, W, H, color, depth, NULL, NULL, 0);
    r3_clear(&ctx, background);
}

static uint16_t texel_at(int64_t u, int64_t v) { return texels[(v & 7) * 8 + (u & 7)]; }

/* the texel pixel i of n reads, out of s: the one under its middle */
static int64_t source_of(int64_t i, int s, int64_t n) { return (2 * i + 1) * (int64_t)s / (2 * n); }

/* pixels that are not what they should be: in the rectangle (clipped to the buffer) the texel under each one's
   middle, outside it the background */
static int wrong_pixels(int sx, int sy, int sw, int sh, int64_t x, int64_t y, int64_t w, int64_t h, uint16_t background)
{
    int wrong = 0;
    for (int py = 0; py < H; py++)
        for (int px = 0; px < W; px++) {
            int inside = px >= x && px < x + w && py >= y && py < y + h;
            uint16_t want = inside ? texel_at(sx + source_of(px - x, sw, w), sy + source_of(py - y, sh, h)) : background;
            wrong += color[py * W + px] != want;
        }
    return wrong;
}

/* ---- r3_draw_image ---- */

static void test_draw_image(void)
{
    for (int v = 0; v < 8; v++)
        for (int u = 0; u < 8; u++) texels[v * 8 + u] = r3_rgb565(u * 32 + 8, v * 32 + 8, 200);
    memset(&tex, 0, sizeof tex);
    tex.texels = texels;
    tex.width_bits = tex.height_bits = 3;
    const uint16_t background = r3_rgb565(10, 250, 10);
    static const struct { int sx, sy, sw, sh; int64_t x, y, w, h; const char *why; } cases[] = {
        { 0, 0, 8, 8, 3, 4, 8, 8, "texel for pixel" },
        { 0, 0, 8, 8, 10, 5, 24, 24, "three times: every texel a 3 x 3 square" },
        { 6, 0, 4, 8, 0, 0, 40, 40, "from texel 6 on, round to 0 and 1" },
        { 0, 0, 8, 8, 20, 20, 4, 4, "halved: every other texel, the one under the middle" },
        { 0, 0, 3, 3, 50, 50, 7, 7, "three texels over seven pixels" },
        { 1, 2, 5, 3, 30, 60, 13, 29, "a part, stretched unevenly" },
        { -3, -11, 8, 8, -5, -7, 40, 30, "off the top left, from negative texels" },
        { 0, 0, 8, 8, 140, 100, 64, 64, "off the bottom right" },
        { 1000003, -77, 8, 8, 60, 10, 16, 16, "far round the texture" },
        { 2, 1, 5, 3, INT32_MIN + 100, -1000, INT32_MAX, 2000, "two billion pixels wide, its right end on screen" },
        { 0, 0, 16777216, 8, 0, 70, 160, 8, "2^24 texels squeezed into 160 pixels" },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        reset(background);
        r3_draw_image(&ctx, &tex, cases[i].sx, cases[i].sy, cases[i].sw, cases[i].sh, (int)cases[i].x, (int)cases[i].y,
                      (int)cases[i].w, (int)cases[i].h, 0xFFFF, 255);
        int wrong = wrong_pixels(cases[i].sx, cases[i].sy, cases[i].sw, cases[i].sh, cases[i].x, cases[i].y, cases[i].w,
                                 cases[i].h, background);
        CHECK(wrong == 0, "%s: %d pixels wrong", cases[i].why, wrong);
    }

    /* the 3x case once more, by hand: a square of nine pixels for every texel */
    reset(background);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 10, 5, 24, 24, 0xFFFF, 255);
    int squares = 1;
    for (int v = 0; v < 8; v++)
        for (int u = 0; u < 8; u++)
            for (int b = 0; b < 3; b++)
                for (int a = 0; a < 3; a++) squares &= color[(5 + 3 * v + b) * W + 10 + 3 * u + a] == texel_at(u, v);
    CHECK(squares, "at 3x texel (u, v) fills pixels 3u..3u+2, 3v..3v+2");

    /* what draws nothing, and does not move blend_phase */
    const r3_texture none = { NULL, 3, 3, NULL, 0, 0 }, huge = { texels, 16, 3, NULL, 0, 0 };
    reset(background);
    uint32_t phase = ctx.blend_phase;
    r3_draw_image(&ctx, NULL, 0, 0, 8, 8, 0, 0, 10, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &none, 0, 0, 8, 8, 0, 0, 10, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &huge, 0, 0, 8, 8, 0, 0, 10, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &tex, 0, 0, 0, 8, 0, 0, 10, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &tex, 0, 0, 8, -1, 0, 0, 10, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &tex, 0, 0, 16777217, 8, 0, 0, 10, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 0, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 10, 10, 0xFFFF, 0);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, W, 0, 10, 10, 0xFFFF, 255);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, INT32_MIN, INT32_MIN, INT32_MAX, INT32_MAX, 0xFFFF, 255);
    CHECK(wrong_pixels(0, 0, 8, 8, 0, 0, 0, 0, background) == 0 && ctx.blend_phase == phase,
          "no texture, no texels, a texture past 2^15, an empty or too large source, no size, alpha 0, off screen: nothing");
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 10, 10, 0xFFFF, 255);
    CHECK(ctx.blend_phase == phase + 1, "drawn: blend_phase moves on once, as r3_fill_rect");

    /* tint */
    reset(background);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 8, 8, 0xF800, 255);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 10, 0, 8, 8, 0x0000, 255);
    uint16_t half_tint = r3_rgb565(128, 128, 128);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 20, 0, 8, 8, half_tint, 255);
    int red = 1, black = 1, halved = 1;
    for (int v = 0; v < 8; v++)
        for (int u = 0; u < 8; u++) {
            uint16_t t = texel_at(u, v);
            red &= color[v * W + u] == (t & 0xF800);
            black &= color[v * W + 10 + u] == 0;
            int r = ((t >> 11) * (half_tint >> 11) + 15) / 31, g = (((t >> 5) & 63) * ((half_tint >> 5) & 63) + 31) / 63;
            int b = ((t & 31) * (half_tint & 31) + 15) / 31;
            halved &= color[v * W + 20 + u] == (uint16_t)(r << 11 | g << 5 | b);
        }
    CHECK(red && black && halved, "a red tint keeps red alone, black makes black, grey scales every channel");

    /* the texture's alpha, and the call's */
    for (int i = 0; i < 64; i++) coverage[i] = i % 3 == 0 ? 0 : i % 3 == 1 ? 255 : 128;
    tex.alpha = coverage;
    reset(background);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 8, 8, 0xFFFF, 255);
    int see_through = 1;
    for (int i = 0; i < 64; i++) {
        uint16_t got = color[(i / 8) * W + i % 8], t = texels[i];
        if (coverage[i] == 0) see_through &= got == background;
        else if (coverage[i] == 255) see_through &= got == t;
        else see_through &= got != background && got != t && (got >> 5 & 63) < (background >> 5 & 63);
    }
    CHECK(see_through, "alpha 0 leaves the pixel, 255 replaces it, 128 blends");
    static uint16_t half_seen[W * H];
    static uint8_t all[64];
    memset(all, 128, sizeof all);
    tex.alpha = all;
    reset(background);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 8, 8, 0xFFFF, 255);
    memcpy(half_seen, color, sizeof half_seen);
    memset(all, 255, sizeof all);
    reset(background);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 8, 8, 0xFFFF, 128);
    int both = !memcmp(half_seen, color, sizeof half_seen);
    tex.alpha = coverage;
    reset(background);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 8, 8, 0xFFFF, 100);
    for (int i = 0; i < 64; i++) if (coverage[i] == 0) both &= color[(i / 8) * W + i % 8] == background;
    CHECK(both, "the call's alpha times the texel's: 255 x 128 as 128 x 255, 0 x 100 nothing");
    tex.alpha = NULL;
    reset(background);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 0, 0, 8, 8, 0xFFFF, 100);
    int blended = 1;
    for (int i = 0; i < 64; i++) blended &= color[(i / 8) * W + i % 8] != texels[i] && color[(i / 8) * W + i % 8] != background;
    CHECK(blended, "alpha 100 over solid texels blends every one");

    /* two bands draw what one context draws */
    static uint16_t whole[W * H];
    tex.alpha = coverage;
    reset(background);
    r3_draw_image(&ctx, &tex, 1, 2, 6, 5, -7, 3, 151, 111, r3_rgb565(250, 200, 150), 200);
    r3_draw_image(&ctx, &tex, 0, 0, 8, 8, 30, 30, 50, 50, 0xFFFF, 77);
    memcpy(whole, color, sizeof whole);
    r3_context top, bottom;
    reset(background);
    r3_init(&top, W, H, color, depth, NULL, NULL, 0);
    r3_init(&bottom, W, H, color, depth, NULL, NULL, 0);
    r3_set_band(&top, 0, 37);
    r3_set_band(&bottom, 37, H);
    r3_draw_image(&bottom, &tex, 1, 2, 6, 5, -7, 3, 151, 111, r3_rgb565(250, 200, 150), 200);
    r3_draw_image(&bottom, &tex, 0, 0, 8, 8, 30, 30, 50, 50, 0xFFFF, 77);
    r3_draw_image(&top, &tex, 1, 2, 6, 5, -7, 3, 151, 111, r3_rgb565(250, 200, 150), 200);
    r3_draw_image(&top, &tex, 0, 0, 8, 8, 30, 30, 50, 50, 0xFFFF, 77);
    CHECK(!memcmp(whole, color, sizeof whole), "two bands give the pixels of one context, blending included");
    tex.alpha = NULL;
}

int main(void)
{
    test_draw_image();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
