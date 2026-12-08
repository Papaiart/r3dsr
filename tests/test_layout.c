/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * Tests for the UI's layout: a menu designed for 640 x 360 drawn on 1920 x 1080 is the same menu, every pixel 3 x 3;
 * the border of a buffer that is no whole multiple; the safe area and the nine anchors; rows and grids; the ID
 * stack and r3_ui_next_id; the slot table; random layout calls; and a screenshot (ui_layout.bmp) to read.
 *
 *   test_layout <output folder>
 */
#include "r3dsr.h"
#include "r3dsr_ui.h"
#include "test_util.h"

#define W 640
#define H 400
#define BIG_W 2000
#define BIG_H 1100

static uint16_t color[W * H], depth[W * H];
static uint16_t big_color[BIG_W * BIG_H], big_depth[BIG_W * BIG_H];
static r3_context ctx;
static r3_ui ui;
static r3_ui_command commands[1024];
static char text[16384];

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

/* ---- the acceptance test: 640 x 360 at 3x ---- */

typedef struct { int shadows, clicked; float volume; } menu_state;

/* A settings menu designed for 640 x 360: a title in the large font, a slider, a checkbox, a row, a grid of eight
   levels, a progress bar and two buttons side by side; with hud, text at three anchors of the safe area. */
static void settings_frame(r3_ui *u, const r3_ui_input *in, menu_state *m, int hud)
{
    r3_ui_begin(u, in);
    u->style.panel_alpha = 255;
    u->style.title_font = &r3_ui_font_large;
    r3_ui_panel_begin(u, "Be\xC3\xA1ll\xC3\xADt\xC3\xA1sok", 190, 40, 260, 0);
    u->style.label_align = R3_UI_CENTER;
    r3_ui_label(u, "K\xC3\xA9p \xC3\xA9s hang");
    u->style.label_align = R3_UI_LEFT;
    r3_ui_slider(u, "Hanger\xC5\x91", &m->volume, 0.0f, 1.0f);
    r3_ui_checkbox(u, "\xC3\x81rny\xC3\xA9kok", &m->shadows);
    r3_ui_row(u, 3, NULL);
    r3_ui_button(u, "Alacsony");
    r3_ui_button(u, "K\xC3\xB6zepes");
    r3_ui_button(u, "Magas");
    r3_ui_separator(u);
    r3_ui_grid(u, 4, 0, 22);
    for (int i = 0; i < 8; i++) {
        r3_ui_push_id(u, i);
        char name[16];
        snprintf(name, sizeof name, "%d. p\xC3\xA1lya", i + 1);
        if (r3_ui_button(u, name)) m->clicked = i + 1;
        r3_ui_pop_id(u);
    }
    r3_ui_column(u);
    r3_ui_progress(u, 0.37f);
    static const int widths[2] = { -1, 70 };
    r3_ui_row(u, 2, widths);
    r3_ui_button(u, "Vissza");
    r3_ui_button(u, "Kil\xC3\xA9p\xC3\xA9s");
    r3_ui_panel_end(u);
    if (hud) {
        r3_ui_text_style ts;
        memset(&ts, 0, sizeof ts);
        ts.font = &r3_ui_font_large;
        ts.color = r3_rgb565(255, 220, 90);
        ts.edge = R3_UI_OUTLINE;
        int w, h, x, y;
        r3_ui_text_size(u, &ts, "\xE2\x82\xAC 1250", &w, &h);
        r3_ui_anchor(u, R3_UI_TOP_RIGHT, w, h, 0, 0, &x, &y);
        r3_ui_print(u, x, y, &ts, "\xE2\x82\xAC 1250");
        ts.color = r3_rgb565(120, 255, 140);
        r3_ui_text_size(u, &ts, "\xC3\x89let: 87%", &w, &h);
        r3_ui_anchor(u, R3_UI_BOTTOM_LEFT, w, h, 0, 0, &x, &y);
        r3_ui_print(u, x, y, &ts, "\xC3\x89let: 87%%");
        ts.font = NULL;
        ts.color = 0xFFFF;
        ts.edge = R3_UI_SHADOW;
        ts.align = R3_UI_CENTER;
        r3_ui_anchor(u, R3_UI_BOTTOM_CENTER, 0, r3_ui_line_height(u), 0, 0, &x, &y);
        r3_ui_print(u, x, y, &ts, "A: Kiv\xC3\xA1laszt   B: Vissza");
    }
    r3_ui_end(u);
}

/* Three frames into a w x h buffer: the panel learns its height, the focus goes to the slider, the mouse rests on
   UI pixel mx, my. The second frame is recorded (its commands are copied to commands_out if it is not NULL) and
   the third, the same, drawn at once. */
static void draw_settings(uint16_t *pixels, uint16_t *z, int w, int h, int hud, int mx, int my, r3_ui_command *commands_out,
                          int *count_out)
{
    r3_context c;
    r3_init(&c, w, h, pixels, z, NULL, NULL, 0);
    r3_clear(&c, r3_rgb565(10, 40, 30));
    r3_ui u;
    r3_ui_init(&u, &c, 1);
    r3_ui_virtual(&u, 640, 360);
    menu_state m = { 1, 0, 0.8f };
    int bx = u.origin_x + mx * u.unit + u.unit / 2, by = u.origin_y + my * u.unit + u.unit / 2; /* the same UI pixel */
    for (int frame = 0; frame < 3; frame++) {
        r3_ui_input in = mouse(bx, by, 0);
        in.pressed = frame > 0 ? R3_UI_NAV_DOWN : 0;
        if (frame < 2) {
            r3_ui_record(&u, commands, 1024, text, sizeof text);
            settings_frame(&u, &in, &m, hud);
            if (commands_out) {
                memcpy(commands_out, commands, sizeof commands);
                *count_out = u.command_count;
            }
            r3_ui_record(&u, NULL, 0, NULL, 0);
        } else {
            r3_ui_input again = in;
            again.pressed = 0;
            settings_frame(&u, &again, &m, hud); /* drawn at once, the state as the recorded frame left it */
        }
    }
    CHECK(u.dropped_commands == 0 && u.dropped_slots == 0, "nothing dropped (%d, %d)", u.dropped_commands, u.dropped_slots);
}

static r3_ui_command small_commands[1024], big_commands[1024];

static void test_three_times(void)
{
    static uint16_t small[640 * 360], small_depth[640 * 360];
    int small_count = 0, big_count = 0;
    draw_settings(small, small_depth, 640, 360, 1, 300, 140, small_commands, &small_count);
    draw_settings(big_color, big_depth, 1920, 1080, 1, 300, 140, big_commands, &big_count);

    /* the commands: the same, every position and size times 3 */
    CHECK(small_count > 50 && small_count == big_count, "the same number of commands (%d, %d)", small_count, big_count);
    int same = 1, translucent = 0;
    for (int i = 0; i < small_count && i < big_count && same; i++) {
        const r3_ui_command *a = &small_commands[i], *b = &big_commands[i];
        int w_ok = a->type == R3_UI_GLYPHS && a->w == INT32_MAX ? b->w == INT32_MAX : b->w == 3 * a->w;
        same = a->type == b->type && a->color == b->color && a->alpha == b->alpha && b->x == 3 * a->x &&
               b->y == 3 * a->y && w_ok && (a->type == R3_UI_GLYPHS ? b->scale == 3 * a->scale && b->length == a->length &&
                                                                         b->font == a->font
                                                                    : b->h == 3 * a->h);
        if (!same) printf("  command %d: type %d (%d, %d, %d, %d) against (%d, %d, %d, %d)\n", i, a->type, a->x, a->y, a->w,
                          a->h, b->x, b->y, b->w, b->h);
        if (a->type == R3_UI_RECT && a->alpha < 255) translucent++;
    }
    CHECK(same, "every command at 1920 x 1080 is the 640 x 360 one times 3");
    CHECK(translucent == 1, "one translucent rectangle, the slider's fill (%d)", translucent);

    /* the pixels: every one of the 640 x 360 drawing as 3 x 3, but where the slider's fill is dithered per pixel */
    const r3_ui_command *fill = NULL;
    for (int i = 0; i < small_count; i++)
        if (small_commands[i].type == R3_UI_RECT && small_commands[i].alpha < 255) fill = &small_commands[i];
    int wrong = 0, compared = 0;
    for (int y = 0; y < 1080; y++)
        for (int x = 0; x < 1920; x++) {
            int sx = x / 3, sy = y / 3;
            if (fill && sx >= fill->x && sx < fill->x + fill->w && sy >= fill->y && sy < fill->y + fill->h) continue;
            compared++;
            if (big_color[y * 1920 + x] != small[sy * 640 + sx]) {
                if (!wrong) printf("  first difference at %d, %d\n", x, y);
                wrong++;
            }
        }
    CHECK(!wrong && compared > 1900000, "1920 x 1080 is 640 x 360 at 3x, sharp (%d pixels differ)", wrong);
    CHECK(small[60 * 640 + 300] != r3_rgb565(10, 40, 30), "the menu was drawn");

    /* the mouse at the same UI pixel lights the same grid cell up, the keys the same widget: two lit rectangles */
    int hot = 0;
    for (int i = 0; i < big_count; i++) hot += big_commands[i].type == R3_UI_RECT && big_commands[i].color == r3_rgb565(66, 78, 108);
    CHECK(hot == 2, "the focused slider and the cell under the mouse (%d)", hot);
}

static void test_border(void)
{
    static uint16_t small[640 * 360], small_depth[640 * 360];
    int count = 0;
    draw_settings(small, small_depth, 640, 360, 0, 0, 0, small_commands, &count);
    draw_settings(big_color, big_depth, BIG_W, BIG_H, 0, 0, 0, NULL, NULL);
    const r3_ui_command *fill = NULL;
    for (int i = 0; i < count; i++)
        if (small_commands[i].type == R3_UI_RECT && small_commands[i].alpha < 255) fill = &small_commands[i];
    /* 2000 x 1100: 3x, centred, (2000 - 1920) / 2 = 40 and (1100 - 1080) / 2 = 10 */
    r3_context c;
    r3_init(&c, BIG_W, BIG_H, big_color, big_depth, NULL, NULL, 0);
    r3_ui u;
    r3_ui_init(&u, &c, 1);
    r3_ui_virtual(&u, 640, 360);
    CHECK(u.unit == 3 && u.origin_x == 40 && u.origin_y == 10, "3x at 40, 10 (%dx at %d, %d)", u.unit, u.origin_x, u.origin_y);
    int wrong = 0, border = 0;
    uint16_t clear = r3_rgb565(10, 40, 30);
    for (int y = 0; y < BIG_H; y++)
        for (int x = 0; x < BIG_W; x++) {
            uint16_t p = big_color[y * BIG_W + x];
            int vx = x - 40, vy = y - 10;
            if (vx < 0 || vy < 0 || vx >= 1920 || vy >= 1080) border += p != clear;
            else {
                int sx = vx / 3, sy = vy / 3;
                if (fill && sx >= fill->x && sx < fill->x + fill->w && sy >= fill->y && sy < fill->y + fill->h) continue;
                wrong += p != small[sy * 640 + sx];
            }
        }
    CHECK(!border, "the border is not touched (%d pixels)", border);
    CHECK(!wrong, "inside it the 640 x 360 menu at 3x (%d pixels differ)", wrong);

    /* the safe area is of the buffer, in UI pixels: margins 100 and 55 buffer pixels */
    int x, y, w, h;
    r3_ui_safe_area(&u, &x, &y, &w, &h);
    CHECK(x == 20 && y == 15 && w == 600 && h == 330, "safe area (%d, %d, %d, %d)", x, y, w, h);

    /* a buffer smaller than the design: 1x, centred, both sides cut the same */
    r3_init(&c, 320, 200, big_color, big_depth, NULL, NULL, 0);
    r3_ui_init(&u, &c, 2);
    r3_ui_virtual(&u, 640, 360);
    CHECK(u.unit == 1 && u.origin_x == -160 && u.origin_y == -80, "1x at -160, -80 (%dx at %d, %d)", u.unit, u.origin_x,
          u.origin_y);
    CHECK(r3_ui_line_height(&u) == 2 * r3_ui_font_small.line_height, "measured in UI pixels: scale 2");
    r3_ui_virtual(&u, 0, 0);
    CHECK(u.unit == 1 && u.origin_x == 0 && u.origin_y == 0, "virtual 0, 0: buffer pixels again");
    r3_ui_virtual(&u, 640, -5);
    CHECK(u.virtual_width == 0 && u.unit == 1, "a negative size turns it off");

    /* fonts grow with the unit; measuring stays in UI pixels */
    r3_init(&c, 1920, 1080, big_color, big_depth, NULL, NULL, 0);
    r3_ui_init(&u, &c, 1);
    r3_ui_virtual(&u, 640, 360);
    r3_ui_text_style ts;
    memset(&ts, 0, sizeof ts);
    int tw, th, tw1;
    r3_ui_text_size(&u, &ts, "Kil\xC3\xA9p\xC3\xA9s", &tw, &th);
    r3_ui_virtual(&u, 0, 0);
    r3_ui_text_size(&u, &ts, "Kil\xC3\xA9p\xC3\xA9s", &tw1, NULL);
    CHECK(tw == tw1 && th == r3_ui_font_small.line_height, "text size in UI pixels (%d, %d)", tw, th);
}

/* ---- anchors ---- */

static void test_anchors(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    int x, y, w, h;
    r3_ui_safe_area(&ui, &x, &y, &w, &h);
    CHECK(x == 32 && y == 20 && w == 576 && h == 360, "5%% of 640 x 400 (%d, %d, %d, %d)", x, y, w, h);
    static const int expect[9][2] = { { 32, 20 }, { 270, 20 }, { 508, 20 }, { 32, 180 }, { 270, 180 },
                                      { 508, 180 }, { 32, 340 }, { 270, 340 }, { 508, 340 } };
    int right = 1;
    for (int p = 0; p < 9; p++) {
        r3_ui_anchor(&ui, (r3_ui_anchor_point)p, 100, 40, 3, -2, &x, &y);
        if (x != expect[p][0] + 3 || y != expect[p][1] - 2) {
            right = 0;
            printf("  anchor %d: %d, %d\n", p, x, y);
        }
    }
    CHECK(right, "the nine anchors, moved by 3, -2");
    r3_ui_anchor(&ui, (r3_ui_anchor_point)42, 100, 40, 0, 0, &x, &y);
    CHECK(x == 32 && y == 20, "an unknown point is the top left");
    ui.safe_percent = 0;
    r3_ui_anchor(&ui, R3_UI_BOTTOM_RIGHT, 10, 10, 0, 0, &x, &y);
    CHECK(x == 630 && y == 390, "no margin: the corner of the buffer");
    ui.safe_percent = 1000;
    r3_ui_safe_area(&ui, &x, &y, &w, &h);
    CHECK(w >= 0 && h >= 0 && x <= 320 && y <= 200, "a margin past half is cut");
}

/* ---- rows and grids, read from the recorded commands ---- */

typedef struct { int x, y, w, h; } rect;

/* the buttons of the frame: rectangles in the widget colours, in order */
static int buttons(rect *out, int max)
{
    int n = 0;
    for (int i = 0; i < ui.command_count && n < max; i++) {
        const r3_ui_command *c = &ui.commands[i];
        if (c->type == R3_UI_RECT && c->alpha == 255 &&
            (c->color == ui.style.widget || c->color == ui.style.widget_hot || c->color == ui.style.widget_held)) {
            rect r = { c->x, c->y, c->w, c->h };
            out[n++] = r;
        }
    }
    return n;
}

static void test_rows(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 1024, text, sizeof text);
    r3_ui_input in = mouse(-100, -100, 0);
    int row_h = r3_ui_line_height(&ui) + 4, step = row_h + 2, top = 10 + (r3_ui_font_small.line_height + 4) + 4;
    rect b[32];

    /* equal shares: 200 - 2 * 2 padding = 196, less two gaps of 2 = 192, three times 64 */
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Rows", 10, 10, 200, 0);
    r3_ui_row(&ui, 3, NULL);
    r3_ui_button(&ui, "A");
    r3_ui_button(&ui, "B");
    r3_ui_button(&ui, "C");
    r3_ui_button(&ui, "Full");
    static const int widths[3] = { 50, -1, -2 };
    r3_ui_row(&ui, 3, widths);
    r3_ui_button(&ui, "D");
    r3_ui_button(&ui, "E");
    r3_ui_button(&ui, "F");
    r3_ui_row(&ui, 2, NULL);
    r3_ui_button(&ui, "Half"); /* a row cut short */
    r3_ui_column(&ui);
    r3_ui_button(&ui, "After");
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    int n = buttons(b, 32);
    CHECK(n == 9, "nine buttons (%d)", n);
    CHECK(b[0].x == 12 && b[1].x == 78 && b[2].x == 144 && b[0].w == 64 && b[1].w == 64 && b[2].w == 64,
          "three equal cells (%d %d %d, %d)", b[0].x, b[1].x, b[2].x, b[0].w);
    CHECK(b[0].y == top && b[1].y == top && b[2].y == top && b[0].h == row_h, "on one line (%d, %d)", b[0].y, top);
    CHECK(b[3].x == 12 && b[3].w == 196 && b[3].y == top + step, "then one widget a line again");
    /* 196 - 4 - 50 = 142 left: one part 47, two parts 95 */
    CHECK(b[4].w == 50 && b[5].w == 47 && b[6].w == 95 && b[5].x == 64 && b[6].x == 113 && b[4].y == top + 2 * step,
          "50, one part, two parts (%d %d %d at %d %d)", b[4].w, b[5].w, b[6].w, b[5].x, b[6].x);
    CHECK(b[7].w == 97 && b[7].y == top + 3 * step, "half a row (%d)", b[7].w);
    CHECK(b[8].y == top + 4 * step && b[8].w == 196, "the short row moved the cursor on (%d)", b[8].y);

    /* a grid: 4 columns of 40 x 30, six buttons, then a widget under its second line */
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Grid", 10, 10, 200, 0);
    r3_ui_grid(&ui, 4, 40, 30);
    for (int i = 0; i < 6; i++) {
        r3_ui_push_id(&ui, i);
        r3_ui_button(&ui, "Level");
        r3_ui_pop_id(&ui);
    }
    r3_ui_column(&ui);
    r3_ui_button(&ui, "Back");
    r3_ui_grid(&ui, 3, 0, 0);
    r3_ui_button(&ui, "X");
    r3_ui_button(&ui, "Y");
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    n = buttons(b, 32);
    int grid_ok = n == 9;
    for (int i = 0; i < 6 && grid_ok; i++)
        grid_ok = b[i].x == 12 + (i % 4) * 42 && b[i].y == top + (i / 4) * 32 && b[i].w == 40 && b[i].h == 30;
    CHECK(grid_ok, "six cells of 40 x 30, four to a line");
    CHECK(b[6].y == top + 64 && b[6].w == 196, "after the grid, one widget a line (%d)", b[6].y);
    CHECK(b[7].w == 64 && b[8].x == 78 && b[7].y == top + 64 + step && b[7].h == row_h, "equal cells of a widget row");

    /* the panel's height includes the last line: the next frame draws its background down to it */
    for (int frame = 0; frame < 2; frame++) {
        r3_ui_begin(&ui, &in);
        r3_ui_panel_begin(&ui, "Grid", 10, 10, 200, 0);
        r3_ui_grid(&ui, 4, 40, 30);
        for (int i = 0; i < 6; i++) {
            r3_ui_push_id(&ui, i);
            r3_ui_button(&ui, "Level");
            r3_ui_pop_id(&ui);
        }
        r3_ui_panel_end(&ui); /* ends the grid's short line */
        r3_ui_end(&ui);
    }
    CHECK(ui.commands[0].type == R3_UI_RECT && ui.commands[0].h == top + 64 - 10 + 2,
          "the panel ends under the grid (%d)", ui.commands[0].h);

    /* widgets in a cell: text upright in the middle, labels aligned, bars keep their thickness */
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Cell", 10, 10, 200, 0);
    r3_ui_grid(&ui, 2, 0, 31);
    ui.style.label_align = R3_UI_RIGHT;
    r3_ui_label(&ui, "Right");
    ui.style.label_align = R3_UI_CENTER;
    r3_ui_label(&ui, "Mid");
    r3_ui_progress(&ui, 0.5f);
    r3_ui_button(&ui, "Go");
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    int found = 0, line = r3_ui_line_height(&ui), cell_w = 97;
    for (int i = 0; i < ui.command_count; i++) {
        const r3_ui_command *c = &ui.commands[i];
        if (c->type != R3_UI_GLYPHS) continue;
        if (c->length == 5) { /* Right */
            CHECK(c->x == 12 + cell_w - r3_ui_text_width(&ui, "Right") && c->y == top + (31 - line) / 2,
                  "right aligned in its cell, upright in the middle (%d, %d)", c->x, c->y);
            found++;
        } else if (c->length == 3) { /* Mid */
            CHECK(c->x == 12 + cell_w + 2 + (cell_w - r3_ui_text_width(&ui, "Mid")) / 2, "centred in its cell (%d)", c->x);
            found++;
        } else if (c->length == 2) { /* Go */
            CHECK(c->y == top + 33 + (31 - line) / 2, "a tall button's text in its middle (%d)", c->y);
            found++;
        }
    }
    CHECK(found == 3, "the three texts (%d)", found);
    int bar = r3_ui_font_small.line_height / 2 + 2, bars = 0;
    for (int i = 0; i < ui.command_count; i++) {
        const r3_ui_command *c = &ui.commands[i];
        if (c->type == R3_UI_RECT && c->color == ui.style.accent) {
            CHECK(c->h == bar && c->y == top + 33 + (31 - bar) / 2 && c->w == 49, "a bar in the middle of its cell (%d, %d)",
                  c->y, c->w);
            bars++;
        }
    }
    CHECK(bars == 1, "the progress bar (%d)", bars);

    /* mouse and keys in a row: the second cell is pressed, the focus walks the cells in order */
    r3_ui_record(&ui, NULL, 0, NULL, 0);
    int pressed[3] = { 0, 0, 0 };
    for (int frame = 0; frame < 2; frame++) {
        r3_ui_input m = mouse(80, top + 2, frame == 0);
        r3_ui_begin(&ui, &m);
        r3_ui_panel_begin(&ui, "Rows", 10, 10, 200, 0);
        r3_ui_row(&ui, 3, NULL);
        for (int i = 0; i < 3; i++) pressed[i] += r3_ui_button(&ui, i == 0 ? "A" : i == 1 ? "B" : "C");
        r3_ui_panel_end(&ui);
        r3_ui_end(&ui);
    }
    CHECK(!pressed[0] && pressed[1] == 1 && !pressed[2], "the cell under the mouse is pressed (%d %d %d)", pressed[0],
          pressed[1], pressed[2]);
    int confirmed[3] = { 0, 0, 0 };
    r3_ui_input confirm = mouse(80, top + 2, 0);
    confirm.pressed = R3_UI_NAV_CONFIRM;
    r3_ui_begin(&ui, &confirm);
    r3_ui_panel_begin(&ui, "Rows", 10, 10, 200, 0);
    r3_ui_row(&ui, 3, NULL);
    for (int i = 0; i < 3; i++) confirmed[i] = r3_ui_button(&ui, i == 0 ? "A" : i == 1 ? "B" : "C");
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    CHECK(!confirmed[0] && confirmed[1] && !confirmed[2], "and takes the focus: CONFIRM presses it");
}

/* ---- IDs ---- */

static int drop_frame(r3_ui_input in, int push, int *clicked_at)
{
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Inventory", 10, 10, 200, 0);
    int clicks = 0;
    for (int i = 0; i < 10; i++) {
        if (push) r3_ui_push_id(&ui, i);
        if (r3_ui_button(&ui, "Drop")) { clicks++; *clicked_at = i; }
        if (push) r3_ui_pop_id(&ui);
    }
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    return clicks;
}

static void test_ids(void)
{
    reset_buffer();
    int top = 10 + (r3_ui_font_small.line_height + 4) + 4, step = r3_ui_font_small.line_height + 6, at = -1;
    /* pressed on the fourth "Drop", let go on the fifth: without IDs they are one widget, and the fifth clicks */
    for (int push = 0; push < 2; push++) {
        r3_ui_init(&ui, &ctx, 1);
        at = -1;
        drop_frame(mouse(50, top + 3 * step + 2, 1), push, &at);
        int clicks = drop_frame(mouse(50, top + 4 * step + 2, 0), push, &at);
        if (!push) CHECK(clicks == 1 && at == 4, "same labels: one widget (%d at %d)", clicks, at);
        else CHECK(clicks == 0, "pushed IDs keep them apart (%d)", clicks);
        drop_frame(mouse(50, top + 3 * step + 2, 1), push, &at);
        clicks = drop_frame(mouse(50, top + 3 * step + 2, 0), push, &at);
        CHECK(clicks == 1 && at == 3, "a click on one of them (%d at %d)", clicks, at);
    }

    /* a label that changes between press and release: known by its key, it still clicks */
    for (int keyed = 0; keyed < 2; keyed++) {
        r3_ui_init(&ui, &ctx, 1);
        int clicks = 0;
        for (int frame = 0; frame < 2; frame++) {
            r3_ui_input in = mouse(50, top + 2, frame == 0);
            r3_ui_begin(&ui, &in);
            r3_ui_panel_begin(&ui, "Menu", 10, 10, 200, 0);
            if (keyed) r3_ui_next_id(&ui, "start");
            clicks += r3_ui_button(&ui, frame == 0 ? "Start" : "Ind\xC3\xADt\xC3\xA1s");
            r3_ui_panel_end(&ui);
            r3_ui_end(&ui);
        }
        CHECK(clicks == keyed, keyed ? "r3_ui_next_id: the new label is the same widget" : "by label: another widget");
    }

    /* the stack: deeper than R3_UI_ID_DEPTH is counted, pops match, r3_ui_begin empties it */
    r3_ui_init(&ui, &ctx, 1);
    for (int i = 0; i < R3_UI_ID_DEPTH + 5; i++) r3_ui_push_id(&ui, i);
    CHECK(ui.id_depth == R3_UI_ID_DEPTH + 5, "pushes past the depth are counted");
    for (int i = 0; i < R3_UI_ID_DEPTH + 9; i++) r3_ui_pop_id(&ui);
    CHECK(ui.id_depth == 0, "and popped; more pops do nothing");
    r3_ui_push_id(&ui, 7);
    r3_ui_input in = mouse(0, 0, 0);
    r3_ui_begin(&ui, &in);
    CHECK(ui.id_depth == 0, "r3_ui_begin empties the stack");
    r3_ui_next_id(&ui, "x");
    r3_ui_panel_begin(&ui, "P", 0, 0, 100, 0);
    r3_ui_label(&ui, "takes it");
    CHECK(ui.next_key == 0, "any widget takes the waiting key");
    r3_ui_end(&ui);
}

/* ---- the slot table ---- */

static int panels_frame(int first, int count)
{
    r3_ui_input in = mouse(-100, -100, 0);
    r3_ui_record(&ui, commands, 1024, text, sizeof text);
    r3_ui_begin(&ui, &in);
    for (int i = first; i < first + count; i++) {
        char title[16];
        snprintf(title, sizeof title, "Panel %d", i);
        r3_ui_panel_begin(&ui, title, 10 + i * 20, 10, 100, 0);
        r3_ui_label(&ui, "x");
        r3_ui_panel_end(&ui);
    }
    r3_ui_end(&ui);
    int backgrounds = 0;
    for (int i = 0; i < ui.command_count; i++)
        backgrounds += ui.commands[i].type == R3_UI_RECT && ui.commands[i].color == ui.style.panel;
    return backgrounds;
}

static void test_slots(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    CHECK(panels_frame(0, 16) == 0, "the first frame knows no heights");
    CHECK(panels_frame(0, 16) == 16 && ui.dropped_slots == 0, "sixteen panels fit the table built in");
    CHECK(panels_frame(0, 17) == 16 && ui.dropped_slots == 1, "the seventeenth is counted (%d)", ui.dropped_slots);

    r3_ui_slot slots[4];
    memset(slots, 0xAB, sizeof slots);
    r3_ui_slots(&ui, slots, 4);
    CHECK(slots[0].id == 0 && slots[3].frame == 0, "a table given is cleared");
    panels_frame(0, 6);
    CHECK(ui.dropped_slots == 2, "four of six panels find a slot (%d dropped)", ui.dropped_slots);
    int drawn = panels_frame(0, 6);
    CHECK(drawn == 4, "and draw their background (%d)", drawn);

    /* two slots: panels 0 and 1 go, 2 and 3 come; the slots are free only once 0 and 1 missed a whole frame */
    r3_ui_slots(&ui, slots, 2);
    panels_frame(0, 2);
    panels_frame(0, 2);
    panels_frame(2, 2);
    CHECK(ui.dropped_slots == 2, "used last frame: not free yet (%d)", ui.dropped_slots);
    panels_frame(2, 2);
    CHECK(ui.dropped_slots == 0, "missed a frame: free (%d)", ui.dropped_slots);
    drawn = panels_frame(2, 2);
    CHECK(drawn == 2, "the new panels remember their height (%d)", drawn);
    drawn = panels_frame(0, 1);
    CHECK(drawn == 0 && ui.dropped_slots == 1, "a panel whose slot was given away starts again (%d, %d)", drawn,
          ui.dropped_slots);

    r3_ui_slots(&ui, NULL, 0);
    CHECK(ui.slots == NULL, "NULL: the table built in again");
    r3_ui_slot big[64];
    r3_ui_slots(&ui, big, 64);
    panels_frame(0, 40);
    CHECK(panels_frame(0, 40) == 40 && ui.dropped_slots == 0, "a table of 64 holds forty panels");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- random layout calls ---- */

static uint32_t seed = 12345;
static int next_random(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 8) % (uint32_t)n); }

static int random_size(void)
{
    static const int sizes[] = { 0, 1, -1, 7, 40, -3, 1000, -100000, INT32_MAX, INT32_MIN, 65536, -65536 };
    return next_random(3) ? next_random(300) - 50 : sizes[next_random((int)(sizeof sizes / sizeof sizes[0]))];
}

static void test_random(void)
{
    static r3_ui_command few[40];
    static char few_text[200 + 16];
    r3_ui_slot slots[3 + 1];
    memset(few_text + 200, 0x5A, 16);
    memset(&slots[3], 0x5A, sizeof slots[3]);
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_slots(&ui, slots, 3);
    int value = 0;
    float volume = 0.5f;
    for (int frame = 0; frame < 3000; frame++) {
        if (frame % 7 == 0) r3_ui_virtual(&ui, random_size(), random_size());
        ui.scale = 1 + next_random(4);
        ui.safe_percent = random_size();
        r3_ui_record(&ui, frame % 3 ? few : NULL, 40, few_text, 200);
        r3_ui_input in = mouse(next_random(W + 40) - 20, next_random(H + 40) - 20, next_random(2));
        in.pressed = (uint32_t)next_random(256) & (uint32_t)next_random(256);
        in.held = (uint32_t)next_random(256);
        in.dt = next_random(4) * 0.05f;
        r3_ui_begin(&ui, &in);
        for (int p = 0; p < 1 + next_random(3); p++) {
            char title[8];
            snprintf(title, sizeof title, "P%d", next_random(6));
            r3_ui_panel_begin(&ui, title, random_size(), random_size(), random_size(), next_random(2) ? 0 : random_size());
            for (int w = 0; w < 12; w++) {
                int widths[R3_UI_MAX_COLUMNS + 4];
                for (int i = 0; i < R3_UI_MAX_COLUMNS + 4; i++) widths[i] = random_size();
                switch (next_random(12)) {
                case 0: r3_ui_row(&ui, next_random(R3_UI_MAX_COLUMNS + 4) - 2, next_random(2) ? widths : NULL); break;
                case 1: r3_ui_grid(&ui, next_random(R3_UI_MAX_COLUMNS + 4) - 2, random_size(), random_size()); break;
                case 2: r3_ui_column(&ui); break;
                case 3: r3_ui_push_id(&ui, random_size()); break;
                case 4: r3_ui_pop_id(&ui); break;
                case 5: r3_ui_next_id(&ui, next_random(2) ? "k" : NULL); break;
                case 6: r3_ui_button(&ui, "B"); break;
                case 7: r3_ui_checkbox(&ui, "C", &value); break;
                case 8: r3_ui_slider(&ui, "S", &volume, 0.0f, 1.0f); break;
                case 9: r3_ui_progress(&ui, 0.5f); break;
                case 10: r3_ui_label(&ui, "L"); break;
                default: r3_ui_separator(&ui); break;
                }
            }
            if (next_random(2)) r3_ui_panel_end(&ui);
        }
        int x, y;
        r3_ui_anchor(&ui, (r3_ui_anchor_point)next_random(12), random_size(), random_size(), random_size(), random_size(), &x, &y);
        r3_ui_text(&ui, x, y, 0xFFFF, "HUD");
        r3_ui_end(&ui);
        if (frame % 3) r3_ui_render(&ctx, &ui);
    }
    int intact = 1;
    for (int i = 0; i < 16; i++) intact &= few_text[200 + i] == 0x5A;
    const uint8_t *after = (const uint8_t *)&slots[3];
    for (size_t i = 0; i < sizeof slots[3]; i++) intact &= after[i] == 0x5A;
    CHECK(intact, "3000 random frames wrote nothing past the text buffer or the slot table");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- screenshot ---- */

static void test_screenshot(const char *out)
{
    /* the settings menu at 1280 x 720 (2x), with the safe area outlined */
    static uint16_t shot[1280 * 720];
    draw_settings(shot, big_depth, 1280, 720, 1, 300, 200, NULL, NULL);
    r3_context c;
    r3_init(&c, 1280, 720, shot, big_depth, NULL, NULL, 0);
    r3_ui u;
    r3_ui_init(&u, &c, 1);
    r3_ui_virtual(&u, 640, 360);
    int x, y, w, h;
    r3_ui_safe_area(&u, &x, &y, &w, &h);
    uint16_t line = r3_rgb565(255, 90, 90);
    r3_draw_line_2d(&c, 2 * x, 2 * y, 2 * (x + w) - 1, 2 * y, line, 255);
    r3_draw_line_2d(&c, 2 * x, 2 * (y + h) - 1, 2 * (x + w) - 1, 2 * (y + h) - 1, line, 255);
    r3_draw_line_2d(&c, 2 * x, 2 * y, 2 * x, 2 * (y + h) - 1, line, 255);
    r3_draw_line_2d(&c, 2 * (x + w) - 1, 2 * y, 2 * (x + w) - 1, 2 * (y + h) - 1, line, 255);
    char path[512];
    snprintf(path, sizeof path, "%s/%s", out, "ui_layout.bmp");
    save_bmp_565(path, shot, 1280, 720);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : ".";
    test_three_times();
    test_border();
    test_anchors();
    test_rows();
    test_ids();
    test_slots();
    test_random();
    test_screenshot(out);
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
