/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * Tests for the immediate-mode UI: glyph pixels, clipping, mouse and keyboard / pad behaviour of every widget,
 * recording, and a screenshot (ui_menu.bmp) to read. Text itself (UTF-8, fonts, wrapping) is in test_text.c.
 *
 *   test_ui <output folder>
 */
#include "r3dsr.h"
#include "r3dsr_ui.h"
#include "test_util.h"

#define W 320
#define H 200

static uint16_t color[W * H], depth[W * H];
static r3_context ctx;
static r3_ui ui;

static void reset_buffer(void)
{
    r3_init(&ctx, W, H, color, depth, NULL, NULL, 0);
    r3_clear(&ctx, 0x0000);
}

static r3_ui_input mouse(int x, int y, int down)
{
    r3_ui_input in;
    memset(&in, 0, sizeof in);
    in.pointer_x = x;
    in.pointer_y = y;
    in.pointer_down = down;
    return in;
}

static r3_ui_input key(int which) /* 0 up, 1 down, 2 left, 3 right, 4 confirm */
{
    static const uint32_t actions[5] = { R3_UI_NAV_UP, R3_UI_NAV_DOWN, R3_UI_NAV_LEFT, R3_UI_NAV_RIGHT, R3_UI_NAV_CONFIRM };
    r3_ui_input in = mouse(-100, -100, 0);
    in.pressed = actions[which];
    return in;
}

static const r3_ui_glyph *find_glyph(const r3_ui_font *font, uint32_t c)
{
    for (int i = 0; i < font->glyph_count; i++)
        if (font->glyphs[i].codepoint == c) return &font->glyphs[i];
    return NULL;
}

static int glyph_bit(const r3_ui_font *font, const r3_ui_glyph *g, int x, int y)
{
    if (x < 0 || y < 0 || x >= g->width || y >= g->height) return 0;
    return (font->bitmap[g->bitmap + (size_t)y * ((g->width + 7) / 8) + (size_t)(x >> 3)] & (0x80 >> (x & 7))) != 0;
}

/* the width of ASCII text in a font: the pen's travel to the right edge of the last ink */
static int ascii_width(const r3_ui_font *font, int k, const char *text)
{
    int pen = 0, right = 0;
    for (; *text; text++) {
        const r3_ui_glyph *g = find_glyph(font, (uint8_t)*text);
        if (g->width && pen + (g->x + g->width) * k > right) right = pen + (g->x + g->width) * k;
        pen += g->advance * k;
    }
    return right;
}

static void test_glyphs(void)
{
    const r3_ui_font *font = &r3_ui_font_small;
    const r3_ui_glyph *a = find_glyph(font, 'A');
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    ui.style.text_shadow = 0xFFFF; /* same as the colour below: no shadow */
    r3_ui_text(&ui, 10, 20, 0xFFFF, "A");
    int exact = 1;
    for (int y = -1; y < font->line_height + 1; y++)
        for (int x = -1; x < a->advance + 1; x++)
            exact &= (color[(20 + y) * W + 10 + x] == 0xFFFF) == glyph_bit(font, a, x - a->x, y - a->y);
    CHECK(exact, "'A' drawn exactly as the font says, nothing around it");

    reset_buffer();
    r3_ui_init(&ui, &ctx, 3);
    ui.style.text_shadow = 0xFFFF;
    r3_ui_text(&ui, 0, 0, 0xFFFF, "A");
    int scaled = 1;
    for (int y = 0; y < font->line_height * 3; y++)
        for (int x = 0; x < a->advance * 3; x++)
            scaled &= (color[y * W + x] == 0xFFFF) == glyph_bit(font, a, x / 3 - a->x, y / 3 - a->y);
    CHECK(scaled, "scale 3: every font pixel is a 3x3 block");

    CHECK(r3_ui_text_width(&ui, "Hello") == ascii_width(font, 3, "Hello"), "text width (%d)", r3_ui_text_width(&ui, "Hello"));
    CHECK(r3_ui_line_height(&ui) == font->line_height * 3, "line height (%d)", r3_ui_line_height(&ui));
    /* r3_ui_text draws "##" like any text, so its width counts it; only widget labels hide the suffix */
    CHECK(r3_ui_text_width(&ui, "Play##level2") == ascii_width(font, 3, "Play##level2"),
          "the width of free text counts \"##\" and what follows (%d)", r3_ui_text_width(&ui, "Play##level2"));
}

static void test_clipping(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 2);
    int coords[] = { -2147483647 - 1, -100000, -50, -1, 0, 5, W - 3, W, W + 7, 100000, 2147483647 };
    int n = (int)(sizeof coords / sizeof *coords);
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            r3_ui_text(&ui, coords[i], coords[j], 0xFFFF, "Clip me %d", i);
            r3_fill_rect(&ctx, coords[i], coords[j], coords[(i + j) % n], coords[(i * 3 + j) % n], 0x07E0, (uint8_t)(i * 40));
        }
    r3_ui_input in = mouse(0, 0, 0);
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Off the edge", W - 40, H - 30, 200, 0);
    r3_ui_button(&ui, "A button that does not fit");
    r3_ui_slider(&ui, "Slider", &(float){ 0.5f }, 0.0f, 1.0f);
    r3_ui_end(&ui);
    CHECK(1, "drawing past every edge stays inside the buffer (run under AddressSanitizer)");
}

/* A panel with two buttons, a checkbox and a slider, as a game would build it each frame. */
typedef struct { int start, quit, shadows; float volume; int changed_check, changed_slider; } menu_result;
static int shadows_value;
static float volume_value;

static menu_result run_menu(r3_ui_input in)
{
    menu_result r;
    memset(&r, 0, sizeof r);
    reset_buffer();
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Menu", 20, 20, 160, 0);
    r.start = r3_ui_button(&ui, "Start");
    r.quit = r3_ui_button(&ui, "Quit");
    r.changed_check = r3_ui_checkbox(&ui, "Shadows", &shadows_value);
    r.changed_slider = r3_ui_slider(&ui, "Volume", &volume_value, 0.0f, 10.0f);
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    r.shadows = shadows_value;
    r.volume = volume_value;
    return r;
}

/* Rows (scale 1): a line is 11 high plus 2 padding above and below = 15; the title row, 4 of spacing, then each
   widget 15 high with 2 between, from y = 20 + 15 + 4 = 39. x runs from 22 to 177. ROWn is a row's middle. */
enum { ROW_H = 15, TOP = 20 + ROW_H + 4, ROW_STEP = ROW_H + 2, ROW0 = TOP + ROW_H / 2, ROW1 = ROW0 + ROW_STEP,
       ROW2 = ROW1 + ROW_STEP, ROW3 = ROW2 + ROW_STEP, LEFT = 22, RIGHT = 177 };

static void test_mouse(void)
{
    r3_ui_init(&ui, &ctx, 1);
    shadows_value = 0;
    volume_value = 5.0f;
    run_menu(mouse(0, 0, 0));
    menu_result r = run_menu(mouse(100, ROW0, 1));
    CHECK(!r.start, "press alone is no click");
    r = run_menu(mouse(101, ROW0, 0));
    CHECK(r.start && !r.quit, "release on the button clicks it");
    r = run_menu(mouse(100, ROW1, 1));
    r = run_menu(mouse(100, ROW0, 0));
    CHECK(!r.start && !r.quit, "released over another button: neither");
    r = run_menu(mouse(5, 5, 1));
    r = run_menu(mouse(100, ROW1, 0));
    CHECK(!r.quit, "pressed outside, released on it: no click");

    r = run_menu(mouse(60, ROW2, 1));
    r = run_menu(mouse(60, ROW2, 0));
    CHECK(r.shadows == 1 && r.changed_check, "checkbox click turns it on");
    r = run_menu(mouse(60, ROW2, 1));
    r = run_menu(mouse(60, ROW2, 0));
    CHECK(r.shadows == 0, "and off");

    r = run_menu(mouse(LEFT, ROW3, 1));
    CHECK(close_to(r.volume, 0.0f, 1e-4f) && r.changed_slider, "slider at its left edge is the minimum (%g)", r.volume);
    r = run_menu(mouse(RIGHT, ROW3, 1));
    CHECK(close_to(r.volume, 10.0f, 1e-4f), "dragged to the right edge: maximum (%g)", r.volume);
    r = run_menu(mouse(300, ROW0, 1));
    CHECK(close_to(r.volume, 10.0f, 1e-4f), "dragging past the end clamps (%g)", r.volume);
    r = run_menu(mouse((LEFT + RIGHT) / 2, ROW3 + 50, 1));
    CHECK(close_to(r.volume, 5.0f, 0.05f), "the slider follows the mouse while held, off its row too (%g)", r.volume);
    r = run_menu(mouse((LEFT + RIGHT) / 2, ROW3, 0));
    r = run_menu(mouse(LEFT, ROW0, 0));
    CHECK(close_to(r.volume, 5.0f, 0.05f), "released: moving the mouse no longer changes it");
}

static void test_keys(void)
{
    r3_ui_init(&ui, &ctx, 1);
    shadows_value = 0;
    volume_value = 5.0f;
    run_menu(mouse(-100, -100, 0)); /* the UI learns there are four focusable widgets */
    run_menu(key(1));               /* focus: Start */
    menu_result r = run_menu(key(1)); /* focus: Quit */
    CHECK(!r.quit, "moving the focus does not press");
    r = run_menu(key(4));
    CHECK(r.quit && !r.start, "activate presses the focused button");
    run_menu(key(1));               /* Shadows */
    r = run_menu(key(3));
    CHECK(r.shadows == 1, "right turns the focused checkbox on");
    r = run_menu(key(2));
    CHECK(r.shadows == 0, "left turns it off");
    run_menu(key(1));               /* Volume */
    r = run_menu(key(3));
    CHECK(close_to(r.volume, 5.5f, 1e-4f), "right on a slider: +5%% of its range (%g)", r.volume);
    run_menu(key(1));               /* wraps to Start */
    r = run_menu(key(4));
    CHECK(r.start, "down from the last widget wraps to the first");
    run_menu(key(0));               /* up from Start wraps to Volume */
    r = run_menu(key(2));
    CHECK(close_to(r.volume, 5.0f, 1e-4f), "up from the first wraps to the last (%g)", r.volume);
    /* the focus frame shows while navigating with keys */
    int frame = 0;
    for (int x = 18; x < 182; x++) frame |= color[(ROW3 - ROW_H / 2 - 1) * W + x] == ui.style.focus;
    CHECK(frame, "the focused widget is framed");
}

static void test_same_labels(void)
{
    r3_ui_init(&ui, &ctx, 1);
    int got[2] = { 0, 0 };
    for (int f = 0; f < 3; f++) {
        r3_ui_input in = mouse(100, ROW1, f == 1);
        reset_buffer();
        r3_ui_begin(&ui, &in);
        r3_ui_panel_begin(&ui, "Levels", 20, 20, 160, 0);
        got[0] |= r3_ui_button(&ui, "Play##1");
        got[1] |= r3_ui_button(&ui, "Play##2");
        r3_ui_end(&ui);
    }
    CHECK(!got[0] && got[1], "two \"Play\" buttons told apart by their ## suffix");
}

static void test_panel_height(void)
{
    r3_ui_init(&ui, &ctx, 1);
    ui.style.panel_alpha = 255;
    run_menu(mouse(0, 0, 0)); /* first frame: height unknown */
    run_menu(mouse(0, 0, 0));
    /* the slider's row ends at TOP + 3 * 17 + 15 = 105; with spacing after it and below it the panel ends at 108 */
    int bottom = TOP + 3 * ROW_STEP + ROW_H + 2 + 2 - 1;
    CHECK(bottom == 108, "the arithmetic above (%d)", bottom);
    CHECK(color[(bottom - 1) * W + 100] == ui.style.panel, "panel background under the last widget");
    CHECK(color[bottom * W + 100] == ui.style.border, "border at its measured bottom");
    CHECK(color[(bottom + 1) * W + 100] == 0x0000, "nothing below the panel");
    CHECK(r3_ui_line_height(&ui) + 4 == ROW_H, "rows as the font says");
}

/* ---- screenshots ---- */

/* One frame of a menu with every widget, the focus frame, HUD text off the edges and characters outside the font,
   into a context that may be a band of the buffer; record: commands for r3_ui_record, or NULL to draw at once. */
static void full_menu_frame(r3_ui *u, const r3_ui_input *in, int *shadows, float *volume)
{
    r3_ui_begin(u, in);
    r3_ui_panel_begin(u, "Options##main", 20, 12, 180, 0);
    r3_ui_label(u, "Frame %d", 3);
    r3_ui_button(u, "Start");
    r3_ui_checkbox(u, "Shadows", shadows);
    r3_ui_slider(u, "Volume", volume, 0.0f, 1.0f);
    r3_ui_progress(u, 0.4f);
    r3_ui_separator(u);
    r3_ui_button(u, "Quit, with a label too long for its button");
    r3_ui_panel_end(u);
    r3_ui_text(u, 230, 4, r3_rgb565(255, 255, 0), "%d fps", 60);
    r3_ui_text(u, W - 20, H - 6, 0xFFFF, "cut off at the edges \x80\xFF\t");
    r3_ui_text(u, -1000000, 50, 0xFFFF, "far off screen");
    r3_ui_end(u);
}

static void record_menu(r3_ui *u, r3_context *c, r3_ui_command *commands, int capacity, char *text, uint32_t text_capacity)
{
    r3_ui_init(u, c, 2);
    if (commands) r3_ui_record(u, commands, capacity, text, text_capacity);
    int shadows = 1;
    float volume = 0.5f;
    r3_ui_input none = mouse(0, 0, 0);
    r3_ui_input in[3] = { none, key(1), key(1) }; /* the focus frame needs keys; the panel's height needs a frame */
    for (int f = 0; f < 3; f++) {
        r3_clear(c, 0x0841);
        c->blend_phase = 0; /* every frame dithers its translucent rectangles alike */
        full_menu_frame(u, &in[f], &shadows, &volume);
    }
}

static void test_recording(void)
{
    static uint16_t direct[W * H];
    static r3_ui_command commands[1024];
    static char text[4096];

    /* drawn at once */
    reset_buffer();
    r3_ui at_once;
    record_menu(&at_once, &ctx, NULL, 0, NULL, 0);
    memcpy(direct, color, sizeof direct);

    /* recorded, then drawn in one go */
    reset_buffer();
    r3_ui recorded;
    record_menu(&recorded, &ctx, commands, 1024, text, sizeof text);
    ctx.blend_phase = 0; /* as the frame drawn at once started */
    r3_ui_render(&ctx, &recorded);
    CHECK(recorded.command_count > 20 && recorded.dropped_commands == 0, "%d commands recorded, %d dropped",
          recorded.command_count, recorded.dropped_commands);
    CHECK(memcmp(direct, color, sizeof direct) == 0, "the recorded frame should draw the pixels drawn at once");

    /* recorded, then drawn in two bands, as two threads would */
    r3_context top, bottom;
    r3_init(&top, W, H, color, depth, NULL, NULL, 0);
    r3_init(&bottom, W, H, color, depth, NULL, NULL, 0);
    r3_set_band(&top, 0, 77);
    r3_set_band(&bottom, 77, H);
    r3_clear(&top, 0x0841);
    r3_clear(&bottom, 0x0841);
    r3_ui_render(&bottom, &recorded);
    r3_ui_render(&top, &recorded);
    CHECK(memcmp(direct, color, sizeof direct) == 0, "two bands drawing the same commands should give the same pixels");

    /* lists too small: what fits is drawn, the rest counted, nothing written past them */
    static r3_ui_command small[9];
    static char small_text[13];
    memset(small, 0xAB, sizeof small);
    memset(small_text, 0xCD, sizeof small_text);
    reset_buffer();
    r3_ui tight;
    record_menu(&tight, &ctx, small, 8, small_text, 12);
    r3_ui_render(&ctx, &tight);
    const unsigned char *guard = (const unsigned char *)&small[8];
    int intact = (unsigned char)small_text[12] == 0xCD;
    for (size_t i = 0; i < sizeof small[8]; i++) intact &= guard[i] == 0xAB;
    CHECK(tight.command_count == 8 && tight.text_count <= 12 && tight.dropped_commands > 0 && intact,
          "full lists: %d commands, %u bytes of text, %d dropped, guards %s", tight.command_count,
          (unsigned)tight.text_count, tight.dropped_commands, intact ? "intact" : "overwritten");

    /* back to drawing at once */
    r3_ui_record(&tight, NULL, 0, NULL, 0);
    reset_buffer();
    r3_ui_text(&tight, 0, 0, 0xFFFF, "A");
    int lit = 0;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 10; x++) lit += color[y * W + x] == 0xFFFF;
    CHECK(tight.command_count == 0 && lit > 10, "r3_ui_record(NULL) should draw at once again: %d pixels lit", lit);
}

static void test_screenshots(const char *out)
{
    static uint8_t rgb[W * H * 3];
    char path[512];

    /* a menu over a 3D-looking background, focus on the slider, HUD text */
    r3_ui_init(&ui, &ctx, 1);
    shadows_value = 1;
    volume_value = 6.5f;
    int keys[] = { -1, 1, 1, 1, 1 };
    for (int f = 0; f < 5; f++) {
        r3_ui_input in = keys[f] < 0 ? mouse(-1, -1, 0) : key(keys[f]);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) color[y * W + x] = r3_rgb565(30 + y / 3, 40 + x / 8, 70 + ((x / 16 + y / 16) & 1) * 30);
        r3_ui_begin(&ui, &in);
        r3_ui_panel_begin(&ui, "Options", 20, 20, 170, 0);
        r3_ui_label(&ui, "Graphics");
        r3_ui_button(&ui, "Resume");
        r3_ui_checkbox(&ui, "Shadows", &shadows_value);
        r3_ui_slider(&ui, "Volume", &volume_value, 0.0f, 10.0f);
        r3_ui_separator(&ui);
        r3_ui_label(&ui, "Loading level");
        r3_ui_progress(&ui, 0.62f);
        r3_ui_button(&ui, "Quit");
        r3_ui_panel_end(&ui);
        r3_ui_text(&ui, 220, 6, r3_rgb565(255, 230, 90), "60 fps");
        r3_ui_text(&ui, 220, 20, r3_rgb565(120, 255, 140), "HP 87/100");
        r3_ui_end(&ui);
    }
    for (int i = 0; i < W * H; i++) rgb_from_565(color[i], rgb + i * 3);
    snprintf(path, sizeof path, "%s/ui_menu.bmp", out);
    save_bmp(path, rgb, W, H);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : ".";
    test_glyphs();
    test_clipping();
    test_mouse();
    test_keys();
    test_same_labels();
    test_panel_height();
    test_recording();
    test_screenshots(out);
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
