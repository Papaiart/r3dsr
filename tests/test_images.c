/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * Tests for pictures and skins: r3_draw_image against the texel each pixel should read, worked out on its own here
 * (stretching, wrapping, clipping far off screen, alpha, tint, bands); nine-slice frames, the image widget and the
 * icon button; a skin with no pictures drawing exactly the colours; a skinned menu recorded and drawn in two bands
 * against the same menu drawn at once, its list cut to its box; random input; and a screenshot (ui_skin.bmp).
 *
 *   test_images <output folder>
 */
#include "r3dsr.h"
#include "r3dsr_ui.h"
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

/* ---- a recorded picture cut to a list's rows ---- */

static void test_clipped_render(void)
{
    /* a picture whose clip takes none of its rows away, then a see-through rectangle: the same pixels as with no
       clip at all, so the clipped path moves blend_phase on as the plain one does */
    static uint16_t plain[W * H];
    static r3_ui_command list[2];
    r3_ui u;
    for (int clipped = 0; clipped < 2; clipped++) {
        reset(r3_rgb565(90, 90, 90));
        r3_ui_init(&u, &ctx, 1);
        memset(list, 0, sizeof list);
        list[0].type = R3_UI_IMAGE;
        list[0].alpha = 255;
        list[0].color = 0xFFFF;
        list[0].x = 10; list[0].y = 10; list[0].w = 16; list[0].h = 16;
        list[0].texture = &tex;
        list[0].sw = list[0].sh = 8;
        list[0].clip_top = clipped ? 0 : INT32_MIN;
        list[0].clip_bottom = clipped ? H : INT32_MAX;
        list[1].type = R3_UI_RECT;
        list[1].alpha = 128;
        list[1].color = r3_rgb565(250, 30, 30);
        list[1].x = 0; list[1].y = 0; list[1].w = W; list[1].h = H;
        u.commands = list;
        u.command_count = 2;
        ctx.blend_phase = 5;
        r3_ui_render(&ctx, &u);
        if (!clipped) memcpy(plain, color, sizeof plain);
    }
    CHECK(!memcmp(plain, color, sizeof plain) && ctx.blend_phase == 7, "clipped or not, the same pixels and blend_phase");
}

/* ---- frames, the image widget, the icon button ---- */

/* the skin's texture, 16 x 16: a 6 x 6 frame with margins of 2 at 0, 0 (each of its nine parts one colour), a
   second frame at 8, 0 for the lit state, a 4 x 4 tick at 8, 8, an 8 x 8 icon at 0, 8, and a 3 x 3 focus frame at
   12, 8: white round a red middle */
#define FOCUS_EDGE 0xFFFF
#define FOCUS_MIDDLE 0xF800
static uint16_t atlas_texels[256];
static uint8_t atlas_alpha[256];
static r3_texture atlas;
static uint16_t part_color[2][9];

static void make_atlas(void)
{
    for (int f = 0; f < 2; f++)
        for (int p = 0; p < 9; p++) part_color[f][p] = r3_rgb565(40 + 20 * p, f ? 200 : 60, 100 + 15 * p);
    for (int i = 0; i < 256; i++) { atlas_texels[i] = r3_rgb565(255, 0, 255); atlas_alpha[i] = 255; }
    for (int f = 0; f < 2; f++)
        for (int v = 0; v < 6; v++)
            for (int u = 0; u < 6; u++) {
                int zu = u < 2 ? 0 : u < 4 ? 1 : 2, zv = v < 2 ? 0 : v < 4 ? 1 : 2;
                atlas_texels[v * 16 + 8 * f + u] = part_color[f][zv * 3 + zu];
            }
    for (int v = 0; v < 4; v++)
        for (int u = 0; u < 4; u++) atlas_texels[(8 + v) * 16 + 8 + u] = r3_rgb565(255, 255, 0);
    for (int v = 0; v < 3; v++)
        for (int u = 0; u < 3; u++) atlas_texels[(8 + v) * 16 + 12 + u] = u == 1 && v == 1 ? FOCUS_MIDDLE : FOCUS_EDGE;
    for (int v = 0; v < 8; v++)
        for (int u = 0; u < 8; u++) {
            atlas_texels[(8 + v) * 16 + u] = texel_at(u, v);
            atlas_alpha[(8 + v) * 16 + u] = (u + v) % 4 ? 255 : 0; /* a few holes */
        }
    memset(&atlas, 0, sizeof atlas);
    atlas.texels = atlas_texels;
    atlas.alpha = atlas_alpha;
    atlas.width_bits = atlas.height_bits = 4;
}

static const r3_ui_frame frame_idle = { { &atlas, 0, 0, 6, 6 }, 2, 2, 2, 2 };
static const r3_ui_frame frame_lit = { { &atlas, 8, 0, 6, 6 }, 2, 2, 2, 2 };
static const r3_ui_frame frame_focus = { { &atlas, 12, 8, 3, 3 }, 1, 1, 1, 1 };
static const r3_ui_picture icon = { &atlas, 0, 8, 8, 8 }, tick = { &atlas, 8, 8, 4, 4 };

/* pixels of x, y, w x h (buffer pixels) not in the frame part they should be: the corners `corner` pixels square,
   or as many as fit */
static int wrong_frame(int x, int y, int w, int h, int left, int right, int top, int bottom, int which)
{
    int wrong = 0;
    for (int py = y; py < y + h; py++)
        for (int px = x; px < x + w; px++) {
            int zu = px < x + left ? 0 : px >= x + w - right ? 2 : 1, zv = py < y + top ? 0 : py >= y + h - bottom ? 2 : 1;
            wrong += color[py * W + px] != part_color[which][zv * 3 + zu];
        }
    return wrong;
}

static void test_frames(void)
{
    make_atlas();
    r3_ui ui;
    r3_ui_input none;
    memset(&none, 0, sizeof none);
    none.pointer_x = none.pointer_y = -1;
    const uint16_t background = 0;

    for (int scale = 1; scale <= 2; scale++) {
        reset(background);
        r3_ui_init(&ui, &ctx, scale);
        r3_ui_begin(&ui, &none);
        r3_ui_draw_frame(&ui, &frame_idle, 10, 10, 30, 20);
        r3_ui_end(&ui);
        int k = 2 * scale;
        CHECK(wrong_frame(10, 10, 30, 20, k, k, k, k, 0) == 0, "scale %d: corners %d pixels square, edges and middle stretched",
              scale, k);
    }
    reset(background);
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_virtual(&ui, 80, 60); /* 2x */
    r3_ui_begin(&ui, &none);
    r3_ui_draw_frame(&ui, &frame_lit, 5, 5, 20, 10);
    r3_ui_end(&ui);
    CHECK(wrong_frame(10, 10, 40, 20, 4, 4, 4, 4, 1) == 0, "a design at 2x: the frame twice as large, corners too");

    /* smaller than its corners: they share what there is */
    reset(background);
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_begin(&ui, &none);
    r3_ui_draw_frame(&ui, &frame_idle, 50, 50, 3, 3);
    r3_ui_end(&ui);
    CHECK(wrong_frame(50, 50, 3, 3, 1, 2, 1, 2, 0) == 0, "3 x 3 pixels for corners of 2 + 2: 1 and 2, no middle");
    static const r3_ui_frame uneven = { { &tex, 0, 0, 8, 8 }, 1, 1, 3, 1 };
    reset(background);
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_begin(&ui, &none);
    r3_ui_draw_frame(&ui, &uneven, 70, 20, 2, 8);
    r3_ui_end(&ui);
    int shared = 1;
    for (int r = 0; r < 8; r++) shared &= color[(20 + r) * W + 70] == texel_at(5, r) && color[(20 + r) * W + 71] == texel_at(7, r);
    CHECK(shared, "2 pixels for corners of 1 + 3: shared 0 and 2, the right corner's 3 texels over 2 pixels");

    /* a picture anywhere: its size times the scale; or as asked, in proportion */
    static r3_ui_command commands[64];
    static char text[1024];
    reset(background);
    r3_ui_init(&ui, &ctx, 2);
    r3_ui_record(&ui, commands, 64, text, sizeof text);
    r3_ui_begin(&ui, &none);
    r3_ui_draw_picture(&ui, &icon, 4, 6, 0, 0, 0xFFFF);
    r3_ui_draw_picture(&ui, &icon, 40, 6, 0, 10, 0x07E0);
    r3_ui_draw_picture(&ui, &icon, 60, 6, 24, 0, 0xFFFF);
    static const r3_ui_picture narrow = { &atlas, 0, 0, 8, 16 };
    r3_ui_draw_picture(&ui, &narrow, 90, 6, 0, 32, 0xFFFF);
    r3_ui_draw_picture(&ui, &narrow, 110, 6, 4, 0, 0xFFFF);
    r3_ui_end(&ui);
    CHECK(commands[3].w == 16 && commands[3].h == 32 && commands[4].w == 4 && commands[4].h == 8,
          "8 x 16 texels 32 high: 16 wide; 4 wide: 8 high (%d, %d)", commands[3].w, commands[4].h);
    ui.command_count = 3; /* the first three drawn below */
    CHECK(ui.command_count == 3 && commands[0].type == R3_UI_IMAGE && commands[0].x == 4 && commands[0].y == 6 &&
              commands[0].w == 16 && commands[0].h == 16 && commands[0].sx == 0 && commands[0].sy == 8 &&
              commands[0].sw == 8 && commands[0].sh == 8 && commands[0].color == 0xFFFF,
          "a picture at scale 2: 16 x 16, the texels it names");
    CHECK(commands[1].w == 10 && commands[1].h == 10 && commands[1].color == 0x07E0 && commands[2].w == 24 &&
              commands[2].h == 24, "10 high: 10 wide; 24 wide: 24 high; the tint kept");
    r3_ui_render(&ctx, &ui);
    int same = 1;
    for (int v = 0; v < 16; v++)
        for (int u = 0; u < 16; u++) {
            int t = (8 + v / 2) * 16 + u / 2;
            same &= color[(6 + v) * W + 4 + u] == (atlas_alpha[t] ? atlas_texels[t] : background);
        }
    CHECK(same, "drawn: every texel 2 x 2, the holes left as they were");

    /* the image widget: in its line as label_align says, narrowed to fit */
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 64, text, sizeof text);
    for (int align = 0; align < 3; align++) {
        ui.style.label_align = (r3_ui_align)align;
        r3_ui_begin(&ui, &none);
        r3_ui_panel_begin(&ui, "P", 10, 10, 60, 0);
        r3_ui_image(&ui, &icon, 0, 0);
        r3_ui_image(&ui, &icon, 200, 0);
        r3_ui_panel_end(&ui);
        r3_ui_end(&ui);
        const r3_ui_command *a = NULL, *b = NULL;
        for (int i = 0; i < ui.command_count; i++)
            if (commands[i].type == R3_UI_IMAGE) { if (!a) a = &commands[i]; else b = &commands[i]; }
        int inner = ui.inner_x, room = ui.inner_width - 8;
        int want = align == 0 ? inner : align == 1 ? inner + room / 2 : inner + room;
        CHECK(a && b && a->x == want && a->w == 8 && a->h == 8, "align %d: the picture at %d (%d)", align, want, a ? a->x : 0);
        CHECK(b && b->x == inner && b->w == ui.inner_width && b->h == 200, "too wide: as wide as the line, as high as asked");
    }

    /* the icon button: the icon before the label, both in the middle; a tall icon makes the button taller */
    static const r3_ui_picture tall = { &atlas, 0, 0, 8, 16 };
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 64, text, sizeof text);
    int pressed = 0;
    for (int frame = 0; frame < 3; frame++) {
        r3_ui_input in = none;
        in.pointer_x = 60;
        in.pointer_y = 30;
        in.pointer_down = frame == 1;
        r3_ui_begin(&ui, &in);
        r3_ui_panel_begin(&ui, "P", 10, 10, 100, 0);
        pressed += r3_ui_button_icon(&ui, &icon, "Save");
        r3_ui_button_icon(&ui, &tall, "Tall");
        r3_ui_button_icon(&ui, NULL, "Text");
        r3_ui_button_icon(&ui, &icon, NULL);
        r3_ui_panel_end(&ui);
        r3_ui_end(&ui);
    }
    const r3_ui_focusable *f = ui.focusables[ui.this_frame];
    CHECK(pressed == 1, "a click presses it");
    CHECK(ui.focusable_count[ui.this_frame] == 4 && f[0].h == 15 && f[1].h == 16 + 4 && f[2].h == 15 && f[3].h == 15,
          "as high as a button; with a 16-texel icon 16 + padding (%d %d)", f[0].h, f[1].h);
    const r3_ui_command *image = NULL, *label = NULL;
    for (int i = 0; i < ui.command_count; i++) {
        if (commands[i].type == R3_UI_IMAGE && !image) image = &commands[i];
        if (commands[i].type == R3_UI_GLYPHS && commands[i].length == 4 && !memcmp(text + commands[i].text, "Save", 4))
            label = &commands[i];
    }
    int label_width = r3_ui_text_width(&ui, "Save");
    CHECK(image && label && label->x == image->x + 8 + 2 && image->y == f[0].y + (15 - 8) / 2,
          "the icon, 2 pixels, the label");
    int middle = f[0].x + f[0].w / 2, content_middle = image ? image->x + (8 + 2 + label_width) / 2 : 0;
    CHECK(image && (content_middle - middle) * (content_middle - middle) <= 1, "icon and label centred together (%d, %d)",
          content_middle, middle);
    r3_ui_record(&ui, NULL, 0, NULL, 0);
    (void)tick;

    /* a skin's panel edges wider than the padding keep the contents in */
    static const r3_ui_skin wide_edges = { { { &atlas, 0, 0, 6, 6 }, 5, 2, 4, 6 } };
    for (int skinned = 0; skinned < 2; skinned++) {
        r3_ui_init(&ui, &ctx, 2);
        ui.style.skin = skinned ? &wide_edges : NULL;
        int inner_x = 0, inner_width = 0, end_y = 0;
        for (int frame = 0; frame < 2; frame++) {
            r3_ui_begin(&ui, &none);
            r3_ui_panel_begin(&ui, "Edges", 5, 5, 60, 0);
            inner_x = ui.inner_x;
            inner_width = ui.inner_width;
            r3_ui_label(&ui, "x");
            end_y = ui.cursor_y;
            r3_ui_panel_end(&ui);
            r3_ui_end(&ui);
        }
        int height = -1;
        for (int i = 0; i < R3_UI_BUILT_IN_SLOTS; i++)
            if (ui.built_in_slots[i].size[0] == 60) height = (int)ui.built_in_slots[i].size[1];
        if (skinned) CHECK(inner_x == 5 + 10 && inner_width == 60 - 18 && height == end_y - 5 + 12,
                           "edges of 5, 4 and 6 texels at scale 2: inside by 10, 8 and 12 (%d %d %d)", inner_x, inner_width, height);
        else CHECK(inner_x == 5 + 4 && inner_width == 60 - 8 && height == end_y - 5 + 4, "no skin: the padding, 4");
    }
}

/* ---- skins ---- */

static const r3_ui_skin empty_skin; /* no pictures: the colours */
static r3_ui_skin skin;

static void make_skin(void)
{
    memset(&skin, 0, sizeof skin);
    skin.panel = frame_idle;
    skin.title = frame_lit;
    skin.widget = frame_idle;
    skin.widget_hot = frame_lit;
    skin.widget_held = frame_lit;
    skin.selected = frame_lit;
    skin.fill = frame_lit;
    skin.focus = frame_focus;
    skin.check = tick;
}

static int list_first, list_last, list_count;

/* every widget there is, a list among them */
static void menu(r3_ui *u, const r3_ui_input *in, int items)
{
    static int checked = 1, tab = 1, choice = 1, level = 4;
    static float volume = 0.6f;
    static const char *const tabs[3] = { "A", "B", "C" }, *const options[3] = { "Low", "Mid", "High" };
    static const char *const names[12] = { "I0", "I1", "I2", "I3", "I4", "I5", "I6", "I7", "I8", "I9", "I10", "I11" };
    r3_ui_begin(u, in);
    r3_ui_panel_begin(u, "Skin", 4, 2, 150, 0);
    r3_ui_tabs(u, tabs, 3, &tab);
    r3_ui_button(u, "Button");
    r3_ui_button_icon(u, &icon, "Icon");
    r3_ui_checkbox(u, "Check", &checked);
    r3_ui_slider(u, "Volume", &volume, 0.0f, 1.0f);
    r3_ui_slider_int(u, "Level", &level, 0, 10);
    r3_ui_choice(u, "Mode", options, 3, &choice);
    r3_ui_progress(u, 0.4f);
    r3_ui_list_begin(u, "list", 24);
    list_first = u->command_count;
    for (int i = 0; i < items; i++) {
        r3_ui_push_id(u, i);
        r3_ui_button(u, names[i]);
        r3_ui_pop_id(u);
    }
    list_last = u->command_count;
    r3_ui_list_end(u);
    r3_ui_image(u, &icon, 0, 0);
    r3_ui_button(u, "After");
    r3_ui_panel_end(u);
    r3_ui_draw_picture(u, &icon, 140, 100, 0, 0, 0xFFFF);
    r3_ui_end(u);
    list_count = items;
}

static void test_skins(const char *out)
{
    make_atlas();
    make_skin();
    static uint16_t plain[W * H];
    r3_ui_input in;
    memset(&in, 0, sizeof in);
    in.pointer_x = 30;
    in.pointer_y = 40; /* over a widget, lit */
    in.pressed = 0;

    /* a skin without pictures is the colours */
    static r3_ui a, b;
    reset(r3_rgb565(30, 60, 90));
    r3_ui_init(&a, &ctx, 1);
    for (int i = 0; i < 3; i++) menu(&a, &in, 12);
    memcpy(plain, color, sizeof plain);
    reset(r3_rgb565(30, 60, 90));
    r3_ui_init(&b, &ctx, 1);
    b.style.skin = &empty_skin;
    for (int i = 0; i < 3; i++) menu(&b, &in, 12);
    CHECK(!memcmp(plain, color, sizeof plain), "a skin with no pictures draws exactly the colours");

    /* skinned: recorded and drawn in two bands, the frames drawn at once */
    static uint16_t direct[W * H];
    static r3_ui_command commands[2048];
    static char text[8192];
    r3_ui_input pad = in;
    pad.pointer_x = pad.pointer_y = -1;
    pad.pressed = R3_UI_NAV_DOWN;
    reset(r3_rgb565(30, 60, 90));
    r3_ui_init(&a, &ctx, 1);
    a.style.skin = &skin;
    r3_ui_init(&b, &ctx, 1);
    b.style.skin = &skin;
    r3_ui_record(&b, commands, 2048, text, sizeof text);
    int same = 0, frames = 6;
    for (int frame = 0; frame < frames; frame++) {
        r3_ui_input i = frame < 2 ? in : pad; /* the mouse, then the pad: the focus frame drawn */
        if (frame == 3) { i.scroll = 1; i.pointer_x = 40; i.pointer_y = 0; }
        r3_clear(&ctx, r3_rgb565(30, 60, 90));
        ctx.blend_phase = 0;
        menu(&a, &i, 12);
        memcpy(direct, color, sizeof direct);
        menu(&b, &i, 12);
        r3_context top, bottom;
        r3_init(&top, W, H, color, depth, NULL, NULL, 0);
        r3_init(&bottom, W, H, color, depth, NULL, NULL, 0);
        r3_set_band(&top, 0, 53);
        r3_set_band(&bottom, 53, H);
        r3_clear(&top, r3_rgb565(30, 60, 90));
        r3_clear(&bottom, r3_rgb565(30, 60, 90));
        r3_ui_render(&bottom, &b);
        r3_ui_render(&top, &b);
        same += !memcmp(direct, color, sizeof direct);
    }
    int images = 0;
    for (int i = 0; i < b.command_count; i++) images += commands[i].type == R3_UI_IMAGE;
    CHECK(same == frames && images > 60, "a skinned menu recorded (%d pictures) and drawn in two bands is the menu drawn at "
          "once (%d of %d frames)", images, same, frames);
    CHECK(b.dropped_commands == 0, "nothing dropped");
    const r3_ui_focusable *box = &b.focusables[b.this_frame][2]; /* Button, Icon, Check */
    const r3_ui_command *tick_drawn = NULL;
    for (int i = 0; i < b.command_count; i++)
        if (commands[i].type == R3_UI_IMAGE && commands[i].sx == 8 && commands[i].sy == 8) tick_drawn = &commands[i];
    CHECK(tick_drawn && tick_drawn->x == box->x + 5 && tick_drawn->y == box->y + 5 && tick_drawn->w == 4,
          "the tick in the middle of the 15-pixel box");
    const r3_ui_focusable *focused = NULL;
    for (int i = 0; i < b.focusable_count[b.this_frame]; i++)
        if (b.focusables[b.this_frame][i].id == b.focus) focused = &b.focusables[b.this_frame][i];
    int reds = 0;
    for (int i = 0; i < W * H; i++) reds += color[i] == FOCUS_MIDDLE;
    CHECK(focused && color[(focused->y + focused->h / 2) * W + focused->x - 1] == FOCUS_EDGE && reds == 0,
          "the focus frame round the focused widget, its middle left out (%d red pixels)", reds);

    /* the list's pictures: their rows cut to its box, nothing outside it */
    int ly = b.list_y, lh = b.list_h, cut = 1;
    for (int i = list_first; i < list_last; i++)
        if (commands[i].type == R3_UI_IMAGE) cut &= commands[i].clip_top == ly && commands[i].clip_bottom == ly + lh;
    CHECK(cut && list_last > list_first, "the pictures in the list carry its box");
    static uint16_t full[W * H];
    r3_ui_input still = in;
    still.pointer_x = still.pointer_y = -1;
    r3_ui_init(&a, &ctx, 1);
    a.style.skin = &skin;
    for (int frame = 0; frame < 3; frame++) {
        r3_ui_input i = still;
        if (frame == 1) { i.scroll = 1; i.pointer_x = 40; i.pointer_y = ly + 2; }
        r3_clear(&ctx, 0);
        ctx.blend_phase = 0;
        menu(&a, &i, 12);
    }
    memcpy(full, color, sizeof full);
    CHECK(a.list_scroll > 0, "the list scrolled (%d)", a.list_scroll);
    int scroll = a.list_scroll;
    r3_clear(&ctx, 0);
    ctx.blend_phase = 0;
    menu(&a, &still, 0); /* the same, the list empty */
    int outside = 0;
    for (int y = 0; y < H; y++)
        if (y < ly || y >= ly + lh)
            for (int x = 0; x < W; x++) outside += full[y * W + x] != color[y * W + x];
    CHECK(outside == 0, "scrolled by %d, the items draw nothing outside the box (%d pixels)", scroll, outside);

    /* a list too small: what fits, nothing past it */
    static r3_ui_command few[9];
    memset(&few[8], 0x5A, sizeof few[8]);
    r3_ui_record(&b, few, 8, text, sizeof text);
    menu(&b, &in, 12);
    const uint8_t *guard = (const uint8_t *)&few[8];
    int intact = 1;
    for (size_t i = 0; i < sizeof few[8]; i++) intact &= guard[i] == 0x5A;
    CHECK(b.command_count == 8 && b.dropped_commands > 0 && intact, "eight commands kept, %d dropped, nothing written past",
          b.dropped_commands);

    /* the screenshot: the skinned menu at 3x, the focus on the choice */
    static uint16_t shot[480 * 600], shot_depth[480 * 600];
    r3_context c;
    r3_init(&c, 480, 600, shot, shot_depth, NULL, NULL, 0);
    r3_ui_init(&a, &c, 1);
    r3_ui_virtual(&a, W, 200);
    a.style.skin = &skin;
    for (int frame = 0; frame < 8; frame++) {
        r3_ui_input i = still;
        i.pressed = frame >= 2 ? R3_UI_NAV_DOWN : 0; /* shows the focus, then 5 down: the choice */
        r3_clear(&c, r3_rgb565(30, 60, 90));
        menu(&a, &i, 12);
    }
    char path[512];
    snprintf(path, sizeof path, "%s/%s", out, "ui_skin.bmp");
    save_bmp_565(path, shot, 480, 600);
}

/* ---- random input ---- */

static uint32_t seed = 777;
static int next_random(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 8) % (uint32_t)n); }

static int any_int(void)
{
    static const int odd[] = { 0, 1, -1, 255, 256, 65536, -65536, 16777216, 16777217, INT32_MAX, INT32_MIN };
    return next_random(3) ? next_random(400) - 100 : odd[next_random((int)(sizeof odd / sizeof odd[0]))];
}

static void test_random(void)
{
    make_atlas();
    make_skin();
    static uint16_t no_texels_bits[1];
    r3_texture broken = { NULL, 4, 4, NULL, 0, 0 }, wide = { no_texels_bits, 20, 0, NULL, 0, 0 };
    const r3_texture *textures[4] = { &atlas, &broken, &wide, NULL };
    static r3_ui_command few[33];
    static char few_text[216];
    memset(&few[32], 0x5A, sizeof few[32]);
    memset(few_text + 200, 0x5A, 16);
    static r3_ui ui;
    reset(0);
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_skin odd;
    for (int frame = 0; frame < 3000; frame++) {
        r3_ui_picture p = { textures[next_random(4)], any_int(), any_int(), any_int(), any_int() };
        r3_ui_frame f = { p, (uint8_t)next_random(256), (uint8_t)next_random(256), (uint8_t)next_random(256),
                          (uint8_t)next_random(256) };
        memset(&odd, 0, sizeof odd);
        odd.panel = odd.widget = odd.fill = odd.focus = f;
        odd.check = p;
        ui.style.skin = next_random(3) == 0 ? NULL : next_random(2) ? &skin : &odd;
        if (frame % 40 == 0) { ui.scale = 1 + next_random(4); r3_ui_virtual(&ui, next_random(2) ? 0 : 1 + next_random(300), 120); }
        r3_ui_record(&ui, frame % 3 ? few : NULL, 32, few_text, 200);
        r3_ui_input in;
        memset(&in, 0, sizeof in);
        in.pointer_x = next_random(W + 40) - 20;
        in.pointer_y = next_random(H + 40) - 20;
        in.pointer_down = next_random(2);
        in.scroll = next_random(5) - 2;
        in.pressed = (uint32_t)next_random(256) & (uint32_t)next_random(256);
        in.dt = 0.02f;
        r3_ui_begin(&ui, &in);
        r3_ui_panel_begin(&ui, "R", any_int(), any_int(), any_int(), next_random(2) ? 0 : any_int());
        for (int i = 0; i < 10; i++) {
            int value = next_random(2);
            switch (next_random(8)) {
            case 0: r3_ui_image(&ui, &p, any_int(), any_int()); break;
            case 1: r3_ui_button_icon(&ui, next_random(2) ? &p : NULL, next_random(2) ? "B" : NULL); break;
            case 2: r3_ui_checkbox(&ui, "C", &value); break;
            case 3: r3_ui_list_begin(&ui, "L", next_random(60)); break;
            case 4: r3_ui_list_end(&ui); break;
            case 5: r3_ui_draw_picture(&ui, &p, any_int(), any_int(), any_int(), any_int(), (uint16_t)next_random(65536)); break;
            case 6: r3_ui_draw_frame(&ui, &f, any_int(), any_int(), any_int(), any_int()); break;
            default: r3_ui_button(&ui, "X"); break;
            }
        }
        r3_ui_end(&ui);
        if (frame % 3) r3_ui_render(&ctx, &ui);
        r3_draw_image(&ctx, p.texture, p.x, p.y, p.w, p.h, any_int(), any_int(), any_int(), any_int(),
                      (uint16_t)next_random(65536), (uint8_t)next_random(256));
    }
    int intact = 1;
    const uint8_t *after = (const uint8_t *)&few[32];
    for (size_t i = 0; i < sizeof few[32]; i++) intact &= after[i] == 0x5A;
    for (int i = 0; i < 16; i++) intact &= few_text[200 + i] == 0x5A;
    CHECK(intact, "3000 random frames of pictures and frames wrote nothing past the lists");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : ".";
    test_draw_image();
    test_clipped_render();
    test_frames();
    test_skins(out);
    test_random();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
