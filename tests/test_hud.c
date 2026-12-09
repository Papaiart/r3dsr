/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * Tests for the HUD and the life of the UI: the events a frame reports (focus, hover, press, change, back,
 * blocked); no animation by default, whatever dt is; with animations, the fade of a lit widget, the flash of a
 * pressed one and the slide of a new screen; bars and their trail, counters, notices and button hints placed to the
 * pixel; key bindings waiting for a key; everything recorded and drawn in bands against the same drawn at once;
 * random input; and a screenshot (ui_hud.bmp).
 *
 *   test_hud <output folder>
 */
#include "r3dsr.h"
#include "r3dsr_ui.h"
#include "test_util.h"

#define W 320
#define H 200

static uint16_t color[W * H], depth[W * H];
static r3_context ctx;
static r3_ui ui;
static r3_ui_command commands[4096];
static char text[32768];
static const uint16_t background = 0x0841;

static void reset(void)
{
    r3_init(&ctx, W, H, color, depth, NULL, NULL, 0);
    r3_clear(&ctx, background);
}

static r3_ui_input input(uint32_t pressed, float dt)
{
    r3_ui_input in;
    memset(&in, 0, sizeof in);
    in.pointer_x = in.pointer_y = -1;
    in.pressed = pressed;
    in.dt = dt;
    return in;
}

static r3_ui_input mouse(int x, int y, int down, float dt)
{
    r3_ui_input in = input(0, dt);
    in.pointer_x = x;
    in.pointer_y = y;
    in.pointer_down = down;
    return in;
}

static int has_event(const r3_ui *u, r3_ui_event_type type, uint32_t id)
{
    for (int i = 0; i < u->event_count; i++)
        if (u->events[i].type == (uint32_t)type && u->events[i].id == id) return 1;
    return 0;
}

static uint32_t focused_id(const r3_ui *u, int index) { return u->focusables[u->this_frame][index].id; }

/* ---- events ---- */

enum { MAIN = 1, SETTINGS };
static int checked = 1, level = 10, choice = 2, tab, presses;
static float volume = 1.0f;
static const char *const options[3] = { "A", "B", "C" }, *const tab_names[2] = { "One", "Two" };

static void events_frame(r3_ui *u, const r3_ui_input *in)
{
    r3_ui_begin(u, in);
    r3_ui_panel_begin(u, "Events", 10, 10, 140, 0);
    if (r3_ui_screen(u) == MAIN) {
        presses += r3_ui_button(u, "Go");
        r3_ui_checkbox(u, "Check", &checked);
        r3_ui_slider_int(u, "Level", &level, 0, 10);
        r3_ui_choice(u, "Choice", options, 3, &choice);
        r3_ui_slider(u, "Volume", &volume, 0.0f, 1.0f);
        if (r3_ui_button(u, "Settings")) r3_ui_screen_push(u, SETTINGS);
        if (r3_ui_button(u, "Ask")) r3_ui_modal_open(u, "Sure?");
    } else {
        r3_ui_tabs(u, tab_names, 2, &tab);
        r3_ui_button(u, "Only");
    }
    r3_ui_panel_end(u);
    if (r3_ui_modal_begin(u, "Sure?", 100)) {
        r3_ui_button(u, "Yes");
        r3_ui_modal_end(u);
    }
    r3_ui_end(u);
}

static void test_events(void)
{
    reset();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_screen_push(&ui, MAIN);
    r3_ui_input none = input(0, 0.016f);
    events_frame(&ui, &none);
    events_frame(&ui, &none);
    CHECK(ui.event_count == 0, "nothing done, nothing reported (%d)", ui.event_count);
    uint32_t go = focused_id(&ui, 0), check_id = focused_id(&ui, 1), level_id = focused_id(&ui, 2);
    uint32_t choice_id = focused_id(&ui, 3), volume_id = focused_id(&ui, 4);

    r3_ui_input down = input(R3_UI_NAV_DOWN, 0.016f);
    events_frame(&ui, &down);
    CHECK(ui.focus == go && ui.event_count == 0, "the first press shows the focus: no event (%d)", ui.event_count);
    events_frame(&ui, &down);
    CHECK(ui.focus == check_id && has_event(&ui, R3_UI_EVENT_FOCUS, check_id) && ui.event_count == 1,
          "down: FOCUS on the checkbox");
    r3_ui_input right = input(R3_UI_NAV_RIGHT, 0.016f), left = input(R3_UI_NAV_LEFT, 0.016f);
    events_frame(&ui, &right);
    CHECK(has_event(&ui, R3_UI_EVENT_BLOCKED, check_id) && ui.event_count == 1 && checked == 1,
          "right on a ticked box: BLOCKED");
    events_frame(&ui, &left);
    CHECK(has_event(&ui, R3_UI_EVENT_CHANGE, check_id) && ui.event_count == 1 && checked == 0, "left: CHANGE");
    events_frame(&ui, &down);
    events_frame(&ui, &right);
    CHECK(ui.focus == level_id && has_event(&ui, R3_UI_EVENT_BLOCKED, level_id) && level == 10,
          "a slider at its end: BLOCKED");
    events_frame(&ui, &left);
    CHECK(has_event(&ui, R3_UI_EVENT_CHANGE, level_id) && level == 9 && r3_ui_event_count(&ui, R3_UI_EVENT_CHANGE) == 1,
          "a step back: CHANGE");
    events_frame(&ui, &down);
    events_frame(&ui, &right);
    CHECK(ui.focus == choice_id && has_event(&ui, R3_UI_EVENT_BLOCKED, choice_id) && choice == 2,
          "a choice at its last option: BLOCKED");
    events_frame(&ui, &down);
    events_frame(&ui, &right);
    CHECK(ui.focus == volume_id && has_event(&ui, R3_UI_EVENT_BLOCKED, volume_id), "a float slider at its end: BLOCKED");

    r3_ui_input confirm = input(R3_UI_NAV_CONFIRM, 0.016f), cancel = input(R3_UI_NAV_CANCEL, 0.016f);
    ui.focus = go;
    presses = 0;
    events_frame(&ui, &confirm);
    CHECK(presses == 1 && has_event(&ui, R3_UI_EVENT_PRESS, go) && ui.event_count == 1, "CONFIRM on a button: PRESS");
    events_frame(&ui, &cancel);
    CHECK(has_event(&ui, R3_UI_EVENT_BLOCKED, 0) && ui.event_count == 1 && r3_ui_screen(&ui) == MAIN,
          "CANCEL on the first screen: BLOCKED");

    /* the window, and back out of it */
    ui.focus = focused_id(&ui, 6); /* Ask */
    events_frame(&ui, &confirm);
    events_frame(&ui, &none);
    CHECK(ui.modal != 0, "the window opened");
    uint32_t window = ui.modal;
    events_frame(&ui, &cancel);
    CHECK(!ui.modal && has_event(&ui, R3_UI_EVENT_BACK, window) && ui.event_count == 1, "CANCEL in it: BACK, the window");

    /* a screen of one widget and the tabs */
    ui.focus = focused_id(&ui, 5); /* Settings */
    events_frame(&ui, &confirm);
    events_frame(&ui, &none);
    CHECK(r3_ui_screen(&ui) == SETTINGS, "on the second screen");
    events_frame(&ui, &down);
    events_frame(&ui, &down);
    CHECK(ui.event_count == 1 && has_event(&ui, R3_UI_EVENT_BLOCKED, ui.focus), "one widget: down is BLOCKED");
    r3_ui_input next = input(R3_UI_NAV_TAB_NEXT, 0.016f);
    events_frame(&ui, &next);
    CHECK(tab == 1 && has_event(&ui, R3_UI_EVENT_CHANGE, 0), "a shoulder: CHANGE, of the tabs (id 0)");
    events_frame(&ui, &cancel);
    CHECK(r3_ui_screen(&ui) == MAIN && has_event(&ui, R3_UI_EVENT_BACK, 0), "CANCEL on it: BACK");
    events_frame(&ui, &none);
    CHECK(ui.event_count == 0, "and nothing the frame after");

    /* the mouse: HOVER once per widget it comes onto, PRESS on release */
    const r3_ui_focusable *f = ui.focusables[ui.this_frame];
    int gx = f[0].x + 3, gy = f[0].y + 3, cx = f[1].x + 3, cy = f[1].y + 3;
    r3_ui_input m = mouse(gx, gy, 0, 0.016f);
    events_frame(&ui, &m);
    CHECK(has_event(&ui, R3_UI_EVENT_HOVER, go) && ui.event_count == 1, "onto Go: HOVER");
    m.pointer_x++;
    events_frame(&ui, &m);
    CHECK(ui.event_count == 0, "moving on it: nothing more");
    m.pointer_down = 1;
    presses = 0;
    events_frame(&ui, &m);
    CHECK(ui.event_count == 0, "pressed: nothing yet");
    m.pointer_down = 0;
    events_frame(&ui, &m);
    CHECK(presses == 1 && has_event(&ui, R3_UI_EVENT_PRESS, go), "released: PRESS");
    r3_ui_input other = mouse(cx, cy, 0, 0.016f);
    events_frame(&ui, &other);
    CHECK(has_event(&ui, R3_UI_EVENT_HOVER, check_id), "onto the checkbox: HOVER");
    r3_ui_input away = mouse(300, 190, 0, 0.016f);
    events_frame(&ui, &away);
    events_frame(&ui, &other);
    CHECK(has_event(&ui, R3_UI_EVENT_HOVER, check_id), "off and on again: HOVER again");

    /* more than fit */
    r3_ui u2;
    r3_ui_init(&u2, &ctx, 1);
    r3_ui_begin(&u2, &next);
    r3_ui_panel_begin(&u2, "Many", 0, 0, 300, 0);
    int tabs[20] = { 0 };
    for (int i = 0; i < 20; i++) {
        r3_ui_push_id(&u2, i);
        r3_ui_tabs(&u2, tab_names, 2, &tabs[i]);
        r3_ui_pop_id(&u2);
    }
    r3_ui_panel_end(&u2);
    r3_ui_end(&u2);
    CHECK(u2.event_count == R3_UI_MAX_EVENTS && u2.dropped_events == 20 - R3_UI_MAX_EVENTS &&
              r3_ui_event_count(&u2, R3_UI_EVENT_CHANGE) == R3_UI_MAX_EVENTS,
          "20 changes: 16 kept, 4 counted as dropped");
    r3_ui_begin(&u2, &none);
    r3_ui_end(&u2);
    CHECK(u2.event_count == 0 && u2.dropped_events == 0, "the next frame starts empty");
}

/* ---- animations ---- */

static uint16_t pixel(int x, int y) { return color[y * W + x]; }
static int green(uint16_t c) { return c >> 5 & 63; }

static void one_button(r3_ui *u, const r3_ui_input *in, int *panel_x)
{
    r3_ui_begin(u, in);
    if (r3_ui_screen(u) <= 1) {
        r3_ui_panel_begin(u, "Anim", 10, 10, 100, 0);
        if (panel_x) *panel_x = u->panel_x;
        r3_ui_button(u, "Button");
        r3_ui_button(u, "Other");
    } else {
        r3_ui_panel_begin(u, "Second", 10, 10, 100, 0);
        if (panel_x) *panel_x = u->panel_x;
        r3_ui_button(u, "Back");
    }
    r3_ui_panel_end(u);
    r3_ui_end(u);
}

static void test_animations(void)
{
    /* off: dt changes nothing, in any frame */
    static uint16_t first[6][W * H];
    int same = 0;
    for (int run = 0; run < 2; run++) {
        reset();
        r3_ui_init(&ui, &ctx, 1);
        r3_ui_screen_push(&ui, MAIN);
        static const float dts[2] = { 0.016f, 0.5f };
        for (int f = 0; f < 6; f++) {
            r3_clear(&ctx, background);
            r3_ui_input in = f < 3 ? mouse(30, 32, f == 1, dts[run]) : input(f == 4 ? R3_UI_NAV_DOWN : 0, dts[run]);
            if (f == 5) r3_ui_screen_push(&ui, 2);
            one_button(&ui, &in, NULL);
            if (run == 0) memcpy(first[f], color, sizeof first[f]);
            else same += !memcmp(first[f], color, sizeof first[f]);
        }
    }
    CHECK(same == 6, "animations off: frames 16 ms or half a second apart are the same pixels (%d of 6)", same);

    /* the fade: the mouse onto the button and off it */
    reset();
    r3_ui_init(&ui, &ctx, 1);
    ui.style.animations = 1;
    const r3_ui_style *s = &ui.style;
    r3_ui_input still = input(0, 0.04f);
    one_button(&ui, &still, NULL);
    one_button(&ui, &still, NULL);
    const r3_ui_focusable *b = &ui.focusables[ui.this_frame][0];
    int px_ = b->x + 2, py = b->y + 2;
    uint16_t seen[8];
    for (int f = 0; f < 8; f++) {
        r3_ui_input in = f < 4 ? mouse(px_, py, 0, 0.04f) : mouse(300, 190, 0, 0.04f);
        r3_clear(&ctx, background);
        one_button(&ui, &in, NULL);
        seen[f] = pixel(px_, py);
    }
    CHECK(seen[0] == s->widget && seen[3] == s->widget_hot && seen[4] == s->widget_hot && seen[7] == s->widget,
          "idle, lit after 0.1 s, still lit the frame the mouse leaves, idle 0.1 s later");
    CHECK(green(seen[0]) < green(seen[1]) && green(seen[1]) < green(seen[2]) && green(seen[2]) < green(seen[3]) &&
              green(seen[4]) > green(seen[5]) && green(seen[5]) > green(seen[6]) && green(seen[6]) > green(seen[7]),
          "in between it fades both ways (%d %d %d %d / %d %d %d %d)", green(seen[0]), green(seen[1]), green(seen[2]),
          green(seen[3]), green(seen[4]), green(seen[5]), green(seen[6]), green(seen[7]));

    /* the flash: CONFIRM, brighter for a moment */
    r3_ui_input down = input(R3_UI_NAV_DOWN, 0.04f), confirm = input(R3_UI_NAV_CONFIRM, 0.04f);
    one_button(&ui, &down, NULL);
    for (int f = 0; f < 4; f++) one_button(&ui, &still, NULL); /* the focus lit for good */
    long before = 0, flashed = 0, after = 0;
    r3_clear(&ctx, background);
    one_button(&ui, &still, NULL);
    for (int y = b->y + 1; y < b->y + 4; y++)
        for (int x = b->x + 1; x < b->x + 9; x++) before += green(pixel(x, y));
    r3_clear(&ctx, background);
    one_button(&ui, &confirm, NULL);
    for (int y = b->y + 1; y < b->y + 4; y++)
        for (int x = b->x + 1; x < b->x + 9; x++) flashed += green(pixel(x, y));
    for (int f = 0; f < 6; f++) {
        r3_clear(&ctx, background);
        one_button(&ui, &still, NULL);
    }
    for (int y = b->y + 1; y < b->y + 4; y++)
        for (int x = b->x + 1; x < b->x + 9; x++) after += green(pixel(x, y));
    CHECK(flashed > before && after == before, "pressed: brighter (%ld against %ld), as before 0.2 s later (%ld)", flashed,
          before, after);

    /* the slide: a new screen's panels from the right, an old one's back from the left */
    reset();
    r3_ui_init(&ui, &ctx, 1);
    ui.style.animations = 1;
    r3_ui_screen_push(&ui, 1);
    int x0 = 0, xs[6];
    r3_ui_input slow = input(0, 0.05f);
    for (int f = 0; f < 5; f++) one_button(&ui, &slow, &x0);
    CHECK(x0 == 10, "at rest at 10 (%d)", x0);
    r3_ui_screen_push(&ui, 2);
    for (int f = 0; f < 6; f++) one_button(&ui, &slow, &xs[f]);
    CHECK(xs[0] > xs[1] && xs[1] > xs[2] && xs[2] > 10 && xs[3] == 10 && xs[4] == 10 && xs[0] <= 10 + 40,
          "pushed: in from the right, at rest after 0.2 s (%d %d %d %d)", xs[0], xs[1], xs[2], xs[3]);
    r3_ui_screen_pop(&ui);
    for (int f = 0; f < 6; f++) one_button(&ui, &slow, &xs[f]);
    CHECK(xs[0] < xs[1] && xs[1] < xs[2] && xs[2] < 10 && xs[4] == 10, "popped: back in from the left (%d %d %d)", xs[0],
          xs[1], xs[2]);
    ui.style.animations = 0;
    r3_ui_screen_push(&ui, 2);
    one_button(&ui, &slow, &x0);
    CHECK(x0 == 10, "animations off: no slide");
}

/* ---- bars, counters, notices, hints ---- */

static int run_of(int x, int y, uint16_t c) /* how many pixels from x on are c */
{
    int n = 0;
    while (x + n < W && pixel(x + n, y) == c) n++;
    return n;
}

static void bar_frame(const char *key, float fraction, float dt)
{
    r3_ui_input in = input(0, dt);
    r3_clear(&ctx, background);
    r3_ui_begin(&ui, &in);
    r3_ui_bar(&ui, key, 10, 10, 100, 6, fraction, 0xF800);
    r3_ui_end(&ui);
}

static void test_bar(void)
{
    reset();
    r3_ui_init(&ui, &ctx, 1);
    const r3_ui_style *s = &ui.style;
    bar_frame(NULL, 0.25f, 0.1f);
    CHECK(run_of(10, 12, 0xF800) == 25 && run_of(35, 12, s->widget) == 75 && pixel(9, 12) == background &&
              pixel(10, 9) == background && pixel(10, 15) == 0xF800 && pixel(10, 16) == background,
          "a quarter of 100 x 6: 25 pixels filled, 75 empty");
    bar_frame(NULL, 2.0f, 0.1f);
    int full = run_of(10, 12, 0xF800);
    volatile float zero = 0.0f;
    bar_frame(NULL, zero / zero, 0.1f);
    CHECK(full == 100 && run_of(10, 12, s->widget) == 100, "past 1: full; NaN: empty");

    /* the trail: what was lost waits half a second, then drains at 0.5 a second; a gain shows at once */
    ui.trail_speed = 0.5f;
    bar_frame("hp", 1.0f, 0.125f);
    int trail[14];
    for (int f = 0; f < 14; f++) {
        bar_frame("hp", 0.5f, 0.125f);
        trail[f] = run_of(60, 12, s->trail);
    }
    CHECK(run_of(10, 12, 0xF800) == 50 && trail[0] == 50 && trail[3] == 50 && trail[4] == 44 && trail[5] == 38 &&
              trail[10] == 6 && trail[11] == 0 && run_of(60, 12, s->widget) == 50,
          "half lost: the trail stays 0.5 s, then drains 1/16 a frame, down to the fill (%d %d %d %d)", trail[3], trail[4],
          trail[5], trail[12]);
    bar_frame("hp", 0.8f, 0.125f);
    CHECK(run_of(10, 12, 0xF800) == 80 && run_of(90, 12, s->widget) == 20, "a gain: at once, no trail");
    bar_frame("hp", 0.6f, 0.125f);
    bar_frame("hp", 0.6f, 0.125f);
    bar_frame("hp", 0.3f, 0.125f); /* a new loss while it waits */
    for (int f = 0; f < 3; f++) bar_frame("hp", 0.3f, 0.125f);
    CHECK(run_of(40, 12, s->trail) == 50, "a second loss waits again from where the trail was: 0.3 to 0.8");
    bar_frame(NULL, 0.3f, 0.125f);
    CHECK(run_of(40, 12, s->widget) == 70, "no key, no trail");
    bar_frame("mp", 0.6f, 0.125f);
    bar_frame("mp", 0.3f, 0.125f); /* the trail waits at 0.6 */
    bar_frame("mp", 0.9f, 0.125f); /* a gain past it while it waits */
    bar_frame("mp", 0.7f, 0.125f);
    CHECK(run_of(10, 12, 0xF800) == 70 && run_of(80, 12, s->trail) == 20, "a gain past a waiting trail moves it: "
          "a loss after it trails from 0.9 (%d)", run_of(80, 12, s->trail));
}

static const r3_ui_command *find_glyphs(const char *wanted)
{
    for (int i = 0; i < ui.command_count; i++)
        if (commands[i].type == R3_UI_GLYPHS && commands[i].length == strlen(wanted) &&
            !memcmp(text + commands[i].text, wanted, commands[i].length) && commands[i].color == ui.style.text)
            return &commands[i];
    return NULL;
}

static uint16_t icon_texels[64];
static r3_texture icon_texture;
static const r3_ui_picture icon = { &icon_texture, 0, 0, 8, 8 };

static void test_counter_notices_hints(void)
{
    for (int i = 0; i < 64; i++) icon_texels[i] = r3_rgb565(255, 200, (i * 4) & 255);
    icon_texture.texels = icon_texels;
    icon_texture.width_bits = icon_texture.height_bits = 3;
    reset();
    r3_ui_init(&ui, &ctx, 2);
    r3_ui_record(&ui, commands, 4096, text, sizeof text);
    r3_ui_input none = input(0, 0.0f);

    /* a counter: the icon, the padding, the text; x its left edge, middle or right edge */
    int widths[3];
    for (int align = 0; align < 3; align++) {
        r3_ui_begin(&ui, &none);
        widths[align] = r3_ui_counter(&ui, &icon, 200, 20, (r3_ui_align)align, "x %d", 24);
        r3_ui_end(&ui);
        int total = 16 + 4 + r3_ui_text_width(&ui, "x 24");
        const r3_ui_command *image = &commands[0], *glyphs = find_glyphs("x 24");
        int left = align == 0 ? 200 : align == 1 ? 200 - total / 2 : 200 - total;
        CHECK(widths[align] == total && image->type == R3_UI_IMAGE && image->x == left && image->w == 16 && glyphs &&
                  glyphs->x == left + 20 && image->y == 20 + (22 - 16) / 2 && glyphs->y == 20,
              "align %d: %d wide, the icon at %d (%d), the text 20 after it", align, total, left, image->x);
    }
    r3_ui_begin(&ui, &none);
    int bare = r3_ui_counter(&ui, NULL, 0, 0, R3_UI_LEFT, "7");
    r3_ui_end(&ui);
    CHECK(bare == r3_ui_text_width(&ui, "7") && ui.command_count == 2, "no icon: the text alone (and its shadow)");

    /* notices: the oldest pushed out by a fifth, gone after notice_time, cut on a whole character */
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 4096, text, sizeof text);
    for (int i = 1; i <= 5; i++) r3_ui_notify(&ui, "Notice %d", i);
    CHECK(ui.notice_count == 4 && !strcmp(ui.notices[0].text, "Notice 2") && !strcmp(ui.notices[3].text, "Notice 5"),
          "five notices: the last four kept");
    char longest[200];
    memset(longest, 'a', 94);
    strcpy(longest + 94, "\xC3\xA9tag"); /* an e acute across the 95th byte */
    r3_ui_notify(&ui, "%s", longest);
    CHECK(strlen(ui.notices[3].text) == 94, "cut at 95 bytes, back to a whole character (%d)", (int)strlen(ui.notices[3].text));
    r3_ui_input second = input(0, 1.0f);
    r3_ui_begin(&ui, &second);
    r3_ui_end(&ui);
    r3_ui_begin(&ui, &second);
    r3_ui_end(&ui);
    CHECK(ui.notice_count == 4, "two seconds: all there");
    r3_ui_notify(&ui, "Fresh");
    r3_ui_begin(&ui, &second);
    r3_ui_end(&ui);
    CHECK(ui.notice_count == 1 && !strcmp(ui.notices[0].text, "Fresh"), "three: only the fresh one left");

    /* where they stand: from a corner of the safe area, away from its edge */
    r3_ui_notify(&ui, "Second");
    for (int point = 0; point < 9; point++) {
        r3_ui_begin(&ui, &none);
        r3_ui_notices(&ui, (r3_ui_anchor_point)point, point - 4, 2 * point - 8, 80); /* moved a little */
        r3_ui_end(&ui);
        int ax, ay;
        r3_ui_anchor(&ui, (r3_ui_anchor_point)point, 80, 15, point - 4, 2 * point - 8, &ax, &ay);
        const r3_ui_command *a = &commands[0], *b = NULL;
        for (int i = 1; i < ui.command_count; i++)
            if (commands[i].type == R3_UI_RECT && commands[i].w == 80 && commands[i].h == 15) { b = &commands[i]; break; }
        int second_y = point / 3 == 2 ? ay - 17 : ay + 17;
        CHECK(a->type == R3_UI_RECT && a->x == ax && a->y == ay && a->w == 80 && a->h == 15 && b && b->x == ax &&
                  b->y == second_y && find_glyphs("Fresh") && find_glyphs("Fresh")->x == ax + 2,
              "point %d: boxes at %d, %d and below or above it (%d)", point, ax, ay, b ? b->y : -1);
    }

    /* animated: in from the right edge, out again at the end */
    ui.style.animations = 1;
    r3_ui_notify(&ui, "Third"); /* age 0 */
    int xs[4];
    for (int f = 0; f < 4; f++) {
        r3_ui_input in = input(0, 0.05f);
        r3_ui_begin(&ui, &in);
        r3_ui_notices(&ui, R3_UI_TOP_RIGHT, 0, 0, 80);
        r3_ui_end(&ui);
        const r3_ui_command *t = find_glyphs("Third");
        xs[f] = t ? t->x : -1;
    }
    int ax, ay;
    r3_ui_anchor(&ui, R3_UI_TOP_RIGHT, 80, 15, 0, 0, &ax, &ay);
    CHECK(xs[0] > xs[1] && xs[1] > xs[2] && xs[3] == ax + 2, "slides in from the right (%d %d %d %d)", xs[0], xs[1], xs[2],
          xs[3]);
    ui.style.animations = 0;

    /* hints: an icon, then a key in a box, at the bottom in the middle */
    static const r3_ui_hint hints[2] = { { &icon, NULL, "Choose" }, { NULL, "Esc", "Back" } };
    r3_ui_begin(&ui, &none);
    r3_ui_hints(&ui, hints, 2, R3_UI_BOTTOM_CENTER, 3, -5);
    r3_ui_end(&ui);
    int choose = r3_ui_text_width(&ui, "Choose"), esc = r3_ui_text_width(&ui, "Esc"), back = r3_ui_text_width(&ui, "Back");
    int total = 8 + 2 + choose + 12 + (esc + 4) + 2 + back, hx, hy;
    r3_ui_anchor(&ui, R3_UI_BOTTOM_CENTER, total, 15, 3, -5, &hx, &hy);
    const r3_ui_command *image = NULL, *box = NULL;
    for (int i = 0; i < ui.command_count; i++) {
        if (commands[i].type == R3_UI_IMAGE) image = &commands[i];
        if (commands[i].type == R3_UI_RECT && commands[i].color == ui.style.widget) box = &commands[i];
    }
    int box_x = hx + 8 + 2 + choose + 12;
    CHECK(image && image->x == hx && image->y == hy + 3 && find_glyphs("Choose") && find_glyphs("Choose")->x == hx + 10,
          "the icon at the left edge of the line, its text after it");
    CHECK(box && box->x == box_x && box->y == hy && box->w == esc + 4 && box->h == 15 && find_glyphs("Esc") &&
              find_glyphs("Esc")->x == box_x + 2 && find_glyphs("Back") && find_glyphs("Back")->x == box_x + esc + 6,
          "12 pixels on: the key in its box, then its text");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- key bindings ---- */

static const char *jump_key = "Space";
static int bound, waiting_frames;

static void binding_frame(r3_ui *u, const r3_ui_input *in, int key_pressed, int show)
{
    r3_ui_begin(u, in);
    if (show) {
        r3_ui_panel_begin(u, "Keys", 10, 10, 160, 0);
        if (r3_ui_binding(u, "Jump", jump_key)) {
            waiting_frames++;
            if (key_pressed) {
                jump_key = "J";
                bound++;
                r3_ui_binding_done(u);
            }
        }
        r3_ui_button(u, "Under");
        r3_ui_panel_end(u);
    }
    r3_ui_end(u);
}

static void test_binding(void)
{
    reset();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 4096, text, sizeof text);
    r3_ui_screen_push(&ui, MAIN);
    r3_ui_screen_push(&ui, SETTINGS);
    r3_ui_input none = input(0, 0.016f), down = input(R3_UI_NAV_DOWN, 0.016f), confirm = input(R3_UI_NAV_CONFIRM, 0.016f);
    r3_ui_input cancel = input(R3_UI_NAV_CANCEL, 0.016f);
    binding_frame(&ui, &none, 0, 1);
    binding_frame(&ui, &down, 0, 1); /* shows the focus on it */
    uint32_t jump = ui.focus;
    CHECK(find_glyphs("Space") != NULL, "the key's name on the right");
    waiting_frames = 0;
    binding_frame(&ui, &confirm, 1, 1); /* the key that started it is not the one bound */
    CHECK(ui.binding == jump && waiting_frames == 0 && has_event(&ui, R3_UI_EVENT_PRESS, jump) && bound == 0,
          "CONFIRM: it waits, from the next frame on");
    CHECK(find_glyphs("\xE2\x80\xA6") == NULL, "this frame drawn as it was asked: ellipsis only if drawn waiting");
    binding_frame(&ui, &down, 0, 1);
    CHECK(waiting_frames == 1 && ui.focus == jump && ui.event_count == 0, "waiting: down is the game's, not the focus's");
    const r3_ui_command *dots = NULL;
    for (int i = 0; i < ui.command_count; i++)
        if (commands[i].type == R3_UI_GLYPHS && commands[i].length == 3 && !memcmp(text + commands[i].text, "\xE2\x80\xA6", 3))
            dots = &commands[i];
    CHECK(dots && dots->color == ui.style.focus, "an ellipsis while it waits");
    binding_frame(&ui, &confirm, 1, 1);
    CHECK(bound == 1 && !strcmp(jump_key, "J") && !ui.binding && has_event(&ui, R3_UI_EVENT_CHANGE, jump),
          "the next key bound: CHANGE, waiting no more");
    binding_frame(&ui, &none, 0, 1);
    CHECK(find_glyphs("J") != NULL, "the new name shown");

    /* CANCEL stops the wait and does not go back a screen; a click stops it too */
    binding_frame(&ui, &confirm, 0, 1);
    binding_frame(&ui, &cancel, 0, 1);
    CHECK(!ui.binding && r3_ui_screen(&ui) == SETTINGS && has_event(&ui, R3_UI_EVENT_BACK, jump) && ui.event_count == 1,
          "CANCEL: waits no more, still on the same screen");
    binding_frame(&ui, &confirm, 0, 1);
    r3_ui_input click = mouse(300, 190, 1, 0.016f);
    binding_frame(&ui, &click, 0, 1);
    CHECK(!ui.binding && has_event(&ui, R3_UI_EVENT_BACK, jump), "a click: waits no more");
    click.pointer_down = 0;
    binding_frame(&ui, &click, 0, 1);
    /* the widget gone: the wait with it */
    r3_ui_input keys = input(R3_UI_NAV_UP, 0.016f);
    binding_frame(&ui, &keys, 0, 1);
    ui.focus = jump;
    binding_frame(&ui, &confirm, 0, 1);
    binding_frame(&ui, &none, 0, 0);
    CHECK(!ui.binding, "not drawn: waits no more");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- recorded against drawn at once ---- */

static uint16_t hud_texels[256];
static uint8_t hud_alpha[256];
static r3_texture hud_texture;
static r3_ui_skin hud_skin;

static void make_hud_skin(void)
{
    for (int v = 0; v < 16; v++)
        for (int u = 0; u < 16; u++) {
            int edge = u < 2 || v < 2 || u > 13 || v > 13;
            hud_texels[v * 16 + u] = edge ? r3_rgb565(200, 170, 90) : r3_rgb565(40 + u * 4, 44, 52 + v * 3);
            hud_alpha[v * 16 + u] = (u == 0 || u == 15) && (v == 0 || v == 15) ? 0 : 255;
        }
    hud_texture.texels = hud_texels;
    hud_texture.alpha = hud_alpha;
    hud_texture.width_bits = hud_texture.height_bits = 4;
    memset(&hud_skin, 0, sizeof hud_skin);
    r3_ui_frame f = { { &hud_texture, 0, 0, 16, 16 }, 2, 2, 2, 2 };
    hud_skin.panel = hud_skin.widget = f;
}

static const r3_ui_hint pad_hints[3] = { { &icon, NULL, "Choose" }, { NULL, "Esc", "Back" }, { NULL, NULL, "Bare" } };

static void hud_frame(r3_ui *u, const r3_ui_input *in, int frame)
{
    static float hp[2] = { 1.0f, 1.0f };
    r3_ui_begin(u, in);
    if (frame == 3 || frame == 9) r3_ui_notify(u, "Frame %d", frame);
    if (frame == 5) r3_ui_screen_push(u, 2);
    float health = frame < 4 ? 1.0f : frame < 12 ? 0.4f : 0.7f;
    r3_ui_bar(u, u == &ui ? "hp" : "hp", 8, 8, 90, 6, health, r3_rgb565(220, 40, 40));
    r3_ui_bar(u, NULL, 8, 16, 90, 4, 0.6f, r3_rgb565(60, 200, 90));
    r3_ui_counter(u, &icon, 312, 8, R3_UI_RIGHT, "x %d", 30 - frame);
    r3_ui_notices(u, R3_UI_TOP_RIGHT, 0, 20, 90);
    r3_ui_hints(u, pad_hints, 3, R3_UI_BOTTOM_CENTER, 0, 0);
    r3_ui_panel_begin(u, "Menu", 100, 40, 120, 0);
    r3_ui_button(u, "Play");
    r3_ui_binding(u, "Jump", "Space");
    r3_ui_checkbox(u, "Check", &checked);
    r3_ui_panel_end(u);
    r3_ui_end(u);
    (void)hp;
}

static void test_recorded(void)
{
    make_hud_skin();
    static uint16_t direct[W * H];
    static r3_ui a, b;
    for (int skinned = 0; skinned < 2; skinned++) {
        reset();
        r3_ui_init(&a, &ctx, 1);
        r3_ui_init(&b, &ctx, 1);
        a.style.animations = b.style.animations = 1;
        a.style.skin = b.style.skin = skinned ? &hud_skin : NULL;
        r3_ui_screen_push(&a, 1);
        r3_ui_screen_push(&b, 1);
        r3_ui_record(&b, commands, 4096, text, sizeof text);
        int same = 0, frames = 16;
        for (int f = 0; f < frames; f++) {
            r3_ui_input in = f < 6 ? mouse(130, 70 + 3 * f, f == 2, 0.03f) : input(f % 3 ? R3_UI_NAV_DOWN : R3_UI_NAV_CONFIRM, 0.03f);
            r3_clear(&ctx, background);
            ctx.blend_phase = 0;
            hud_frame(&a, &in, f);
            memcpy(direct, color, sizeof direct);
            hud_frame(&b, &in, f);
            r3_context top, bottom;
            r3_init(&top, W, H, color, depth, NULL, NULL, 0);
            r3_init(&bottom, W, H, color, depth, NULL, NULL, 0);
            r3_set_band(&top, 0, 77);
            r3_set_band(&bottom, 77, H);
            r3_clear(&top, background);
            r3_clear(&bottom, background);
            r3_ui_render(&bottom, &b);
            r3_ui_render(&top, &b);
            same += !memcmp(direct, color, sizeof direct);
        }
        CHECK(same == frames && b.dropped_commands == 0, "%s HUD with animations: recorded and drawn in two bands is "
              "the HUD drawn at once (%d of %d frames)", skinned ? "a skinned" : "the", same, frames);
    }
}

/* ---- random input ---- */

static uint32_t seed = 4242;
static int next_random(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 8) % (uint32_t)n); }

static int any_int(void)
{
    static const int odd[] = { 0, 1, -1, 255, 65536, -65536, INT32_MAX, INT32_MIN };
    return next_random(3) ? next_random(500) - 100 : odd[next_random((int)(sizeof odd / sizeof odd[0]))];
}

static float any_float(void)
{
    volatile float zero = 0.0f;
    switch (next_random(8)) {
    case 0: return zero / zero;
    case 1: return -1.0f;
    case 2: return 1e30f;
    default: return (float)next_random(1000) / 700.0f;
    }
}

static void test_random(void)
{
    make_hud_skin();
    static r3_ui_command few[65];
    static char few_text[516];
    memset(&few[64], 0x5A, sizeof few[64]);
    memset(few_text + 500, 0x5A, 16);
    static r3_ui u;
    reset();
    r3_ui_init(&u, &ctx, 1);
    r3_ui_screen_push(&u, 1);
    char long_text[300];
    memset(long_text, 'w', sizeof long_text - 1);
    long_text[sizeof long_text - 1] = 0;
    static const r3_ui_hint odd_hints[3] = { { &icon, "K", NULL }, { NULL, NULL, NULL }, { NULL, "", "" } };
    int stayed_inside = 1;
    for (int frame = 0; frame < 3000; frame++) {
        if (frame % 50 == 0) {
            u.scale = 1 + next_random(3);
            r3_ui_virtual(&u, next_random(2) ? 0 : 1 + next_random(400), 200);
            u.style.animations = next_random(2);
            u.style.skin = next_random(2) ? &hud_skin : NULL;
        }
        r3_ui_record(&u, frame % 3 ? few : NULL, 64, few_text, 500);
        r3_ui_input in;
        memset(&in, 0, sizeof in);
        in.pointer_x = next_random(W + 40) - 20;
        in.pointer_y = next_random(H + 40) - 20;
        in.pointer_down = next_random(2);
        in.pressed = (uint32_t)next_random(256) & (uint32_t)next_random(256);
        in.held = (uint32_t)next_random(256);
        in.dt = any_float();
        r3_ui_begin(&u, &in);
        for (int i = 0; i < 8; i++) {
            switch (next_random(9)) {
            case 0: r3_ui_bar(&u, next_random(2) ? "b" : NULL, any_int(), any_int(), any_int(), any_int(), any_float(), 0xFFFF); break;
            case 1: r3_ui_counter(&u, next_random(2) ? &icon : NULL, any_int(), any_int(), (r3_ui_align)next_random(3), "%d", any_int()); break;
            case 2: r3_ui_notify(&u, "%s", next_random(2) ? long_text : "n"); break;
            case 3: r3_ui_notices(&u, (r3_ui_anchor_point)(next_random(11) - 1), any_int(), any_int(), any_int()); break;
            case 4: r3_ui_hints(&u, next_random(2) ? pad_hints : odd_hints, next_random(5) - 1, (r3_ui_anchor_point)next_random(10), any_int(), any_int()); break;
            case 5: r3_ui_panel_begin(&u, "P", any_int(), any_int(), any_int(), 0); break;
            case 6: if (r3_ui_binding(&u, "K", "k") && next_random(2)) r3_ui_binding_done(&u); break;
            case 7: if (next_random(20) == 0) r3_ui_screen_push(&u, 1 + next_random(3)); else r3_ui_button(&u, "B"); break;
            default: r3_ui_checkbox(&u, "C", &checked); break;
            }
        }
        r3_ui_end(&u);
        if (frame % 3) r3_ui_render(&ctx, &u);
        stayed_inside &= u.event_count >= 0 && u.event_count <= R3_UI_MAX_EVENTS && u.notice_count >= 0 &&
                         u.notice_count <= R3_UI_MAX_NOTICES && u.lit_level >= 0.0f && u.lit_level <= 1.0f &&
                         u.slide >= 0.0f && u.slide <= 1.0f;
        for (int i = 0; i < u.notice_count; i++) stayed_inside &= memchr(u.notices[i].text, 0, R3_UI_NOTICE_BYTES) != NULL;
    }
    int intact = 1;
    const uint8_t *after = (const uint8_t *)&few[64];
    for (size_t i = 0; i < sizeof few[64]; i++) intact &= after[i] == 0x5A;
    for (int i = 0; i < 16; i++) intact &= few_text[500 + i] == 0x5A;
    CHECK(intact && stayed_inside, "3000 random frames of HUD, bindings and odd dt: nothing written past the lists, "
          "counts, levels and notices in range");
}

/* ---- the screenshot ---- */

static void screenshot(const char *out)
{
    static uint16_t shot[640 * 400], shot_depth[640 * 400];
    r3_context c;
    r3_init(&c, 640, 400, shot, shot_depth, NULL, NULL, 0);
    static r3_ui u;
    r3_ui_init(&u, &c, 1);
    r3_ui_virtual(&u, W, H);
    r3_ui_screen_push(&u, 1);
    for (int frame = 0; frame < 12; frame++) {
        for (int y = 0; y < 400; y++) r3_fill_rect(&c, 0, y, 640, 1, r3_rgb565(20 + y / 8, 30 + y / 6, 60 + y / 5), 255);
        r3_ui_input in = input(frame == 2 ? R3_UI_NAV_DOWN : frame == 3 ? R3_UI_NAV_DOWN : frame == 4 ? R3_UI_NAV_CONFIRM : 0, 0.1f);
        if (frame == 0) {
            r3_ui_notify(&u, "Checkpoint reached");
            r3_ui_notify(&u, "Picked up 12 coins");
        }
        r3_ui_begin(&u, &in);
        r3_ui_bar(&u, "hp", 8, 8, 100, 7, frame < 6 ? 1.0f : 0.45f, r3_rgb565(220, 50, 50));
        r3_ui_bar(&u, NULL, 8, 18, 70, 4, 0.7f, r3_rgb565(80, 210, 110));
        r3_ui_counter(&u, &icon, 312, 8, R3_UI_RIGHT, "x %d", 12);
        r3_ui_counter(&u, &icon, 312, 22, R3_UI_RIGHT, "%d / %d", 3, 7);
        r3_ui_notices(&u, R3_UI_TOP_CENTER, 0, 0, 110);
        r3_ui_panel_begin(&u, "Controls", 90, 50, 140, 0);
        r3_ui_binding(&u, "Jump", "Space");
        r3_ui_binding(&u, "Crouch", "Ctrl");
        r3_ui_binding(&u, "Use", "E");
        r3_ui_panel_end(&u);
        static const r3_ui_hint hints[2] = { { &icon, NULL, "Change" }, { NULL, "Esc", "Back" } };
        r3_ui_hints(&u, hints, 2, R3_UI_BOTTOM_CENTER, 0, 0);
        r3_ui_end(&u);
    }
    char path[512];
    snprintf(path, sizeof path, "%s/%s", out, "ui_hud.bmp");
    save_bmp_565(path, shot, 640, 400);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : ".";
    for (int i = 0; i < 64; i++) icon_texels[i] = r3_rgb565(255, 200, (i * 4) & 255);
    icon_texture.texels = icon_texels;
    icon_texture.width_bits = icon_texture.height_bits = 3;
    test_events();
    test_animations();
    test_bar();
    test_counter_notices_hints();
    test_binding();
    test_recorded();
    test_random();
    screenshot(out);
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
