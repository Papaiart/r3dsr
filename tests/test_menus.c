/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
/*
 * Tests for menus driven by a gamepad: the repeat of held directions, the focus moving to the nearest widget in a
 * grid, the mouse taking over; and the acceptance test - main menu, settings with tabs, a choice, sliders and a
 * scrolling list, back, and quitting through a confirmation window, with nothing but pad actions. Then the parts
 * one by one (windows, lists, choices, tabs), the same frames recorded and drawn at once, random input, and
 * screenshots (ui_settings.bmp, ui_quit.bmp).
 *
 *   test_menus <output folder>
 */
#include "r3dsr.h"
#include "r3dsr_ui.h"
#include "test_util.h"

#define W 640
#define H 360

static uint16_t color[W * H], depth[W * H];
static r3_context ctx;
static r3_ui ui;
static r3_ui_command commands[2048];
static char text[32768];

static void reset_buffer(void)
{
    r3_init(&ctx, W, H, color, depth, NULL, NULL, 0);
    r3_clear(&ctx, r3_rgb565(20, 40, 50));
}

static r3_ui_input pad(uint32_t pressed)
{
    r3_ui_input in;
    memset(&in, 0, sizeof in);
    in.pointer_x = in.pointer_y = -1;
    in.pressed = pressed;
    in.held = pressed;
    in.dt = 1.0f / 60.0f;
    return in;
}

static r3_ui_input mouse(int x, int y, int down)
{
    r3_ui_input in = pad(0);
    in.pointer_x = x;
    in.pointer_y = y;
    in.pointer_down = down;
    return in;
}

/* ---- the repeat ---- */

static int list_frame(r3_ui_input in, int *pressed)
{
    static const char *names[10] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "List", 10, 10, 120, 0);
    for (int i = 0; i < 10; i++) {
        r3_ui_describe(&ui, names[i]);
        if (r3_ui_button(&ui, names[i]) && pressed) *pressed = i;
    }
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    return ui.description[0] ? ui.description[0] - '0' : -1;
}

static void test_repeat(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    CHECK(ui.repeat_delay == 0.4f && ui.repeat_interval == 0.08f, "0.4 s, then every 0.08 s by default");
    ui.repeat_delay = 0.5f; /* exact in binary, as are the steps below */
    ui.repeat_interval = 0.25f;
    list_frame(pad(0), NULL);
    CHECK(list_frame(pad(R3_UI_NAV_DOWN), NULL) == 0, "the first press shows the focus on the first widget");
    CHECK(list_frame(pad(R3_UI_NAV_DOWN), NULL) == 1, "the next moves it");
    r3_ui_input held = pad(0);
    held.held = R3_UI_NAV_DOWN;
    held.dt = 0.125f;
    int at[6];
    for (int i = 0; i < 6; i++) at[i] = list_frame(held, NULL);
    CHECK(at[0] == 1 && at[1] == 1 && at[2] == 1 && at[3] == 2, "held: the first repeat after 0.5 s (%d %d %d %d)", at[0],
          at[1], at[2], at[3]);
    CHECK(at[4] == 2 && at[5] == 3, "then every 0.25 s (%d %d)", at[4], at[5]);
    CHECK(list_frame(pad(0), NULL) == 3, "let go: no more");
    volatile float zero = 0.0f;
    held.dt = zero / zero;
    for (int i = 0; i < 4; i++) list_frame(held, NULL);
    held.dt = 1e30f;
    list_frame(held, NULL);
    CHECK(list_frame(held, NULL) <= 5, "a NaN or a huge dt repeats once a frame at most");
    held.dt = 10.0f;
    int last = list_frame(held, NULL);
    CHECK(list_frame(held, NULL) == last + 1, "a long frame repeats once, not ten times");
    held.held = 0;
    held.pressed = R3_UI_NAV_CONFIRM;
    int pressed = -1;
    list_frame(held, &pressed);
    CHECK(pressed == last + 1, "CONFIRM presses the focused widget (%d)", pressed);
    held.pressed = 0;
    held.held = R3_UI_NAV_CONFIRM;
    held.dt = 1.0f;
    pressed = -1;
    list_frame(held, &pressed);
    list_frame(held, &pressed);
    CHECK(pressed == -1, "CONFIRM held does not repeat");

    /* the mouse moved away: CONFIRM does not press the hidden focus, it shows it; the next press acts */
    list_frame(mouse(300, 300, 0), NULL);
    CHECK(list_frame(mouse(300, 300, 0), NULL) == -1, "the mouse moved: the focus is hidden");
    pressed = -1;
    CHECK(list_frame(pad(R3_UI_NAV_CONFIRM), &pressed) == last + 1 && pressed == -1, "CONFIRM shows it, presses nothing");
    list_frame(pad(R3_UI_NAV_CONFIRM), &pressed);
    CHECK(pressed == last + 1, "the next CONFIRM presses it (%d)", pressed);
    list_frame(mouse(300, 300, 0), NULL);
    CHECK(list_frame(pad(R3_UI_NAV_DOWN), NULL) == last + 1, "nor does a direction move it from where it was hidden");
}

/* ---- the focus in a grid ---- */

static int grid_frame(r3_ui_input in, int *checked)
{
    static const char *names[11] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ":" };
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Grid", 100, 20, 250, 0);
    r3_ui_grid(&ui, 3, 0, 20);
    for (int i = 0; i < 9; i++) {
        r3_ui_describe(&ui, names[i]);
        r3_ui_button(&ui, names[i]);
    }
    r3_ui_column(&ui);
    r3_ui_describe(&ui, names[9]);
    r3_ui_button(&ui, "Below");
    r3_ui_describe(&ui, names[10]);
    r3_ui_checkbox(&ui, "Check", checked);
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
    return ui.description[0] ? ui.description[0] - '0' : -1;
}

static void test_grid(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    int checked = 0;
    grid_frame(pad(0), &checked);
    static const struct { uint32_t action; int expect; const char *why; } steps[] = {
        { R3_UI_NAV_RIGHT, 0, "the first press: the first cell" },
        { R3_UI_NAV_RIGHT, 1, "right" },
        { R3_UI_NAV_RIGHT, 2, "right again" },
        { R3_UI_NAV_RIGHT, 0, "right off the end of the line wraps to its start" },
        { R3_UI_NAV_LEFT, 2, "and left back" },
        { R3_UI_NAV_DOWN, 5, "down, in the same column" },
        { R3_UI_NAV_DOWN, 8, "down again" },
        { R3_UI_NAV_DOWN, 9, "down off the grid: the wide button under it" },
        { R3_UI_NAV_UP, 7, "up from the wide button: the cell nearest its middle" },
        { R3_UI_NAV_UP, 4, "up" },
        { R3_UI_NAV_UP, 1, "up" },
        { R3_UI_NAV_UP, 10, "up off the top wraps to the bottom" },
        { R3_UI_NAV_RIGHT, 10, "right on a checkbox changes it and keeps the focus" },
        { R3_UI_NAV_DOWN, 1, "down off the bottom wraps to the top, in the column nearest" },
    };
    for (size_t i = 0; i < sizeof steps / sizeof steps[0]; i++) {
        int got = grid_frame(pad(steps[i].action), &checked);
        CHECK(got == steps[i].expect, "%s: %d (wanted %d)", steps[i].why, got, steps[i].expect);
    }
    CHECK(checked == 1, "the checkbox was turned on");

    /* the mouse moving hides the focus; a key brings it back */
    grid_frame(mouse(300, 300, 0), &checked);
    CHECK(!ui.navigating && grid_frame(mouse(300, 300, 0), &checked) == -1, "the mouse moved: no focus shown");
    CHECK(grid_frame(pad(0), &checked) == -1, "the mouse leaving the buffer changes nothing");
    CHECK(grid_frame(pad(R3_UI_NAV_LEFT), &checked) == 1 && ui.navigating, "a key: the focus is back where it was");
}

/* ---- the acceptance test: a whole menu with the pad alone ---- */

enum { MAIN = 1, SETTINGS = 2 };
typedef struct { int play, quit, tab, resolution, fullscreen, volume, music; } game;

static const char *const bindings[12] = { "El\xC5\x91re", "H\xC3\xA1tra", "Balra", "Jobbra", "Ugr\xC3\xA1s", "Guggol\xC3\xA1s",
                                          "Fut\xC3\xA1s", "Haszn\xC3\xA1l", "Fegyver 1", "Fegyver 2", "T\xC3\xA9rk\xC3\xA9p",
                                          "Sz\xC3\xBCnet" };
static const char *const keys_of[12] = { "W", "S", "A", "D", "Sz\xC3\xB3k\xC3\xB6z", "Ctrl", "Shift", "E", "1", "2", "M", "Esc" };

static void menu_frame(r3_ui *u, const r3_ui_input *in, game *g)
{
    static const char *const tabs[3] = { "K\xC3\xA9p", "Hang", "Ir\xC3\xA1ny\xC3\xADt\xC3\xA1s" };
    static const char *const resolutions[3] = { "640 x 360", "1280 x 720", "1920 x 1080" };
    r3_ui_begin(u, in);
    switch (r3_ui_screen(u)) {
    case MAIN:
        r3_ui_panel_begin(u, "F\xC5\x91men\xC3\xBC", 220, 90, 200, 0);
        r3_ui_describe(u, "\xC3\x9Aj j\xC3\xA1t\xC3\xA9k ind\xC3\xADt\xC3\xA1sa");
        if (r3_ui_button(u, "J\xC3\xA1t\xC3\xA9k")) g->play = 1;
        r3_ui_describe(u, "K\xC3\xA9p, hang, ir\xC3\xA1ny\xC3\xADt\xC3\xA1s");
        if (r3_ui_button(u, "Be\xC3\xA1ll\xC3\xADt\xC3\xA1sok")) r3_ui_screen_push(u, SETTINGS);
        r3_ui_describe(u, "Vissza az asztalra");
        if (r3_ui_button(u, "Kil\xC3\xA9p\xC3\xA9s")) r3_ui_modal_open(u, "Kil\xC3\xA9p\xC3\xA9s##quit");
        r3_ui_panel_end(u);
        break;
    case SETTINGS:
        r3_ui_panel_begin(u, "Be\xC3\xA1ll\xC3\xADt\xC3\xA1sok", 170, 30, 300, 0);
        r3_ui_tabs(u, tabs, 3, &g->tab);
        if (g->tab == 0) {
            r3_ui_describe(u, "A k\xC3\xA9p felbont\xC3\xA1sa");
            r3_ui_choice(u, "Felbont\xC3\xA1s", resolutions, 3, &g->resolution);
            r3_ui_describe(u, "Ablak vagy teljes k\xC3\xA9perny\xC5\x91");
            r3_ui_checkbox(u, "Teljes k\xC3\xA9perny\xC5\x91", &g->fullscreen);
        } else if (g->tab == 1) {
            r3_ui_describe(u, "Hanger\xC5\x91");
            r3_ui_slider_int(u, "Hanger\xC5\x91", &g->volume, 0, 10);
            r3_ui_describe(u, "Zene");
            r3_ui_slider_int(u, "Zene", &g->music, 0, 10);
        } else {
            r3_ui_list_begin(u, "keys", 100);
            for (int i = 0; i < 12; i++) {
                r3_ui_push_id(u, i);
                r3_ui_row(u, 2, NULL);
                r3_ui_label(u, "%s", bindings[i]);
                r3_ui_describe(u, bindings[i]);
                r3_ui_button(u, keys_of[i]);
                r3_ui_pop_id(u);
            }
            r3_ui_list_end(u);
        }
        r3_ui_separator(u);
        r3_ui_describe(u, "Vissza a f\xC5\x91men\xC3\xBC" "be");
        if (r3_ui_button(u, "Vissza")) r3_ui_screen_pop(u);
        r3_ui_panel_end(u);
        break;
    }
    if (r3_ui_modal_begin(u, "Kil\xC3\xA9p\xC3\xA9s##quit", 200)) {
        r3_ui_label(u, "Biztosan kil\xC3\xA9psz?");
        r3_ui_row(u, 2, NULL);
        r3_ui_describe(u, "Igen, kil\xC3\xA9p\xC3\xA9s");
        if (r3_ui_button(u, "Igen")) g->quit = 1;
        r3_ui_default_focus(u);
        r3_ui_describe(u, "Nem, maradok");
        if (r3_ui_button(u, "Nem")) r3_ui_modal_close(u);
        r3_ui_modal_end(u);
    }
    r3_ui_text_style ts;
    memset(&ts, 0, sizeof ts);
    ts.color = 0xFFFF;
    ts.edge = R3_UI_SHADOW;
    ts.align = R3_UI_CENTER;
    int x, y;
    r3_ui_anchor(u, R3_UI_BOTTOM_CENTER, 0, r3_ui_line_height(u), 0, 0, &x, &y);
    r3_ui_print(u, x, y, &ts, "%s", r3_ui_description(u));
    r3_ui_end(u);
}

/* the glyphs command of a text, in the recorded frame */
static const r3_ui_command *find_text(const r3_ui *u, const char *wanted)
{
    for (int i = 0; i < u->command_count; i++) {
        const r3_ui_command *c = &u->commands[i];
        if (c->type == R3_UI_GLYPHS && c->length == strlen(wanted) && !memcmp(u->text + c->text, wanted, c->length)) return c;
    }
    return NULL;
}

typedef struct { uint32_t action; const char *expect; const char *why; } step;

static void test_whole_menu(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 2048, text, sizeof text);
    game g = { 0, 0, 0, 0, 0, 5, 7 };
    r3_ui_screen_push(&ui, MAIN);
    const step steps[] = {
        { 0, "", "nothing pressed: no focus shown" },
        { R3_UI_NAV_DOWN, "\xC3\x9Aj j\xC3\xA1t\xC3\xA9k ind\xC3\xADt\xC3\xA1sa", "a press shows the focus on the first button" },
        { R3_UI_NAV_DOWN, "K\xC3\xA9p, hang, ir\xC3\xA1ny\xC3\xADt\xC3\xA1s", "down: Settings" },
        { R3_UI_NAV_CONFIRM, NULL, "pressed: the settings screen is pushed" },
        { 0, "", "the new screen's first frame: the focus is placed at its end" },
        { 0, "A k\xC3\xA9p felbont\xC3\xA1sa", "on the screen's first widget" },
        { R3_UI_NAV_RIGHT, "A k\xC3\xA9p felbont\xC3\xA1sa", "right changes the choice and keeps the focus" },
        { R3_UI_NAV_DOWN, "Ablak vagy teljes k\xC3\xA9perny\xC5\x91", "down: the checkbox" },
        { R3_UI_NAV_RIGHT, NULL, "right turns it on" },
        { R3_UI_NAV_TAB_NEXT, "", "the shoulder: the next tab; its widgets get the focus at the frame's end" },
        { R3_UI_NAV_RIGHT, "Hanger\xC5\x91", "right: the volume up a step" },
        { R3_UI_NAV_DOWN, "Zene", "down: music" },
        { R3_UI_NAV_LEFT, "Zene", "left: music down a step" },
        { R3_UI_NAV_TAB_NEXT, "", "the controls tab, a scrolling list" },
        { 0, "El\xC5\x91re", "its first binding" },
        { R3_UI_NAV_DOWN, "H\xC3\xA1tra", "down the list" },
    };
    int n = (int)(sizeof steps / sizeof steps[0]);
    for (int i = 0; i < n; i++) {
        r3_ui_input in = pad(steps[i].action);
        menu_frame(&ui, &in, &g);
        if (steps[i].expect)
            CHECK(!strcmp(ui.description, steps[i].expect), "step %d, %s: \"%s\"", i, steps[i].why, ui.description);
    }
    CHECK(r3_ui_screen(&ui) == SETTINGS && g.resolution == 1 && g.fullscreen == 1 && g.volume == 6 && g.music == 6,
          "the settings changed by the pad (%d %d %d %d)", g.resolution, g.fullscreen, g.volume, g.music);

    /* down to the last binding: the list follows the focus */
    r3_ui_input down = pad(R3_UI_NAV_DOWN), none = pad(0);
    for (int i = 2; i < 12; i++) menu_frame(&ui, &down, &g);
    CHECK(!strcmp(ui.description, bindings[11]), "the last binding (%s)", ui.description);
    menu_frame(&ui, &none, &g);
    const r3_ui_command *last = find_text(&ui, bindings[11]), *first = find_text(&ui, bindings[0]);
    int line = r3_ui_line_height(&ui);
    CHECK(last && last->y >= last->clip_top && last->y + line <= last->clip_bottom,
          "scrolled: the last binding is in the list's box (%d in %d..%d)", last ? last->y : 0, last ? last->clip_top : 0,
          last ? last->clip_bottom : 0);
    CHECK(!first || first->y + line <= first->clip_top, "and the first is above it, clipped");
    menu_frame(&ui, &down, &g);
    CHECK(!strcmp(ui.description, "Vissza a f\xC5\x91men\xC3\xBC" "be"), "down out of the list: Back (%s)", ui.description);

    /* back with CANCEL: the main menu, the focus on Settings again */
    const step back[] = {
        { R3_UI_NAV_CANCEL, NULL, "CANCEL pops the screen" },
        { 0, "K\xC3\xA9p, hang, ir\xC3\xA1ny\xC3\xADt\xC3\xA1s", "the main menu, Settings focused as it was left" },
        { R3_UI_NAV_CANCEL, "K\xC3\xA9p, hang, ir\xC3\xA1ny\xC3\xADt\xC3\xA1s", "CANCEL on the first screen does nothing" },
        { R3_UI_NAV_DOWN, "Vissza az asztalra", "down: Quit" },
        { R3_UI_NAV_CONFIRM, NULL, "pressed: the window opens" },
        { 0, "Nem, maradok", "the focus is in the window, on its default button" },
        { R3_UI_NAV_UP, "Nem, maradok", "up: nothing else in the window that way, the screen behind is out of reach" },
        { R3_UI_NAV_CANCEL, NULL, "CANCEL closes the window" },
        { 0, "Vissza az asztalra", "the focus back on Quit" },
        { R3_UI_NAV_CONFIRM, NULL, "the window again" },
        { R3_UI_NAV_LEFT, "Igen, kil\xC3\xA9p\xC3\xA9s", "left: Yes" },
        { R3_UI_NAV_CONFIRM, NULL, "pressed" },
    };
    for (int i = 0; i < (int)(sizeof back / sizeof back[0]); i++) {
        r3_ui_input in = pad(back[i].action);
        menu_frame(&ui, &in, &g);
        if (back[i].expect) CHECK(!strcmp(ui.description, back[i].expect), "back %d, %s: \"%s\"", i, back[i].why, ui.description);
        if (i == 0) CHECK(r3_ui_screen(&ui) == MAIN, "the main menu again");
    }
    CHECK(g.quit == 1 && !g.play, "quit, confirmed, with nothing but the pad");
    CHECK(ui.dropped_commands == 0 && ui.dropped_slots == 0 && ui.dropped_focusables == 0, "nothing dropped");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- windows and screens ---- */

/* the glyphs of a text in the frame just recorded: where to click it */
static int click_text(const char *wanted, int *x, int *y)
{
    const r3_ui_command *c = find_text(&ui, wanted);
    if (!c) return 0;
    *x = c->x + 1;
    *y = c->y + 2;
    return 1;
}

static void click(game *g, int x, int y)
{
    r3_ui_input in = mouse(x, y, 0);
    menu_frame(&ui, &in, g);
    in.pointer_down = 1;
    menu_frame(&ui, &in, g);
    in.pointer_down = 0;
    menu_frame(&ui, &in, g);
}

static void test_window(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 2048, text, sizeof text);
    game g;
    memset(&g, 0, sizeof g);
    r3_ui_screen_push(&ui, MAIN);
    r3_ui_input none = pad(0);
    menu_frame(&ui, &none, &g);
    menu_frame(&ui, &none, &g);
    int play_x, play_y, quit_x, quit_y;
    CHECK(click_text("J\xC3\xA1t\xC3\xA9k", &play_x, &play_y) && click_text("Kil\xC3\xA9p\xC3\xA9s", &quit_x, &quit_y),
          "the main menu's buttons are drawn");
    click(&g, quit_x, quit_y);
    CHECK(ui.modal != 0 && !ui.navigating, "a click on Quit opens the window, the mouse leading");
    menu_frame(&ui, &none, &g);
    CHECK(find_text(&ui, "Biztosan kil\xC3\xA9psz?") != NULL, "the window is drawn");
    click(&g, play_x, play_y);
    CHECK(ui.modal != 0 && !g.play, "a click on the screen behind it does nothing");
    int no_x, no_y;
    CHECK(click_text("Nem", &no_x, &no_y), "its No button is drawn");
    click(&g, no_x, no_y);
    CHECK(ui.modal == 0 && !g.quit, "No closes it");
    click(&g, play_x, play_y);
    CHECK(g.play == 1, "and the screen hears the mouse again");

    /* a window opened in the frame CANCEL was pressed in stays open: CANCEL was meant for what was there before */
    r3_ui_input cancel = pad(R3_UI_NAV_CANCEL);
    r3_ui_begin(&ui, &cancel);
    r3_ui_modal_open(&ui, "X");
    r3_ui_end(&ui);
    CHECK(ui.modal != 0, "opened while CANCEL was pressed: still open");
    for (int i = 0; i < 2; i++) {
        r3_ui_begin(&ui, i ? &cancel : &none);
        if (r3_ui_modal_begin(&ui, "X", 100)) {
            r3_ui_button(&ui, "A");
            r3_ui_modal_end(&ui);
        }
        r3_ui_end(&ui);
    }
    CHECK(ui.modal == 0 && r3_ui_screen(&ui) == MAIN, "the next CANCEL closes it, and only it");
    r3_ui_modal_close(&ui);
    CHECK(ui.modal == 0, "closing a closed window changes nothing");

    /* a window the game closes itself on CANCEL: the screen under it stays */
    r3_ui_screen_push(&ui, SETTINGS);
    menu_frame(&ui, &none, &g);
    r3_ui_modal_open(&ui, "X");
    menu_frame(&ui, &none, &g);
    r3_ui_begin(&ui, &cancel);
    r3_ui_modal_close(&ui);
    r3_ui_end(&ui);
    CHECK(ui.modal == 0 && r3_ui_screen(&ui) == SETTINGS, "one CANCEL, one thing closed: the window, not the screen too");
    r3_ui_screen_pop(&ui);

    /* the stack: full, the top is replaced; empty, popping does nothing */
    for (int i = 0; i < 10; i++) r3_ui_screen_push(&ui, 10 + i);
    CHECK(ui.screen_depth == R3_UI_SCREEN_DEPTH && r3_ui_screen(&ui) == 19, "pushed past the depth: %d deep, on %d",
          ui.screen_depth, r3_ui_screen(&ui));
    r3_ui_screen_pop(&ui);
    CHECK(r3_ui_screen(&ui) == 15, "under it the screen pushed before it was replaced (%d)", r3_ui_screen(&ui));
    for (int i = 0; i < 10; i++) r3_ui_screen_pop(&ui);
    CHECK(ui.screen_depth == 0 && r3_ui_screen(&ui) == 0, "popped past the bottom: no screen");
    menu_frame(&ui, &none, &g);
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- scrolling lists ---- */

static int list_first, list_last;

static void list_of(r3_ui_input in, int count, int *pressed)
{
    static const char *const names[12] = { "Item 0", "Item 1", "Item 2", "Item 3", "Item 4", "Item 5",
                                           "Item 6", "Item 7", "Item 8", "Item 9", "Item 10", "Item 11" };
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Lista", 100, 40, 200, 0);
    if (r3_ui_button(&ui, "Before")) *pressed = -1;
    r3_ui_list_begin(&ui, "items", 60);
    list_first = ui.command_count;
    for (int i = 0; i < count; i++) {
        r3_ui_push_id(&ui, i);
        r3_ui_describe(&ui, names[i]);
        if (r3_ui_button(&ui, names[i])) *pressed = i;
        r3_ui_pop_id(&ui);
    }
    list_last = ui.command_count;
    r3_ui_list_end(&ui);
    if (r3_ui_button(&ui, "After")) *pressed = 100;
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
}

static int list_click(int x, int y, int count)
{
    int pressed = -2;
    list_of(mouse(x, y, 0), count, &pressed);
    list_of(mouse(x, y, 1), count, &pressed);
    list_of(mouse(x, y, 0), count, &pressed);
    return pressed;
}

static void test_list(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 2048, text, sizeof text);
    int pressed = -2;
    list_of(pad(0), 12, &pressed);
    CHECK(!ui.list_bar, "the first frame does not know how long the list is yet: no bar");
    list_of(pad(0), 12, &pressed);
    CHECK(ui.list_bar, "the second does");
    int lx = ui.list_x, ly = ui.list_y, lw = ui.list_w, lh = ui.list_h, outside = 0;
    CHECK(lh == 60, "the box is 60 pixels high (%d)", lh);
    for (int i = list_first; i < list_last; i++) {
        const r3_ui_command *c = &commands[i];
        if (c->type == R3_UI_RECT)
            outside += c->x < lx || c->y < ly || c->x + c->w > lx + lw || c->y + c->h > ly + lh;
        else
            outside += c->clip_top < ly || c->clip_bottom > ly + lh;
    }
    CHECK(outside == 0 && list_last > list_first, "nothing in the list draws outside its box (%d of %d)", outside,
          list_last - list_first);
    const r3_ui_command *item0 = find_text(&ui, "Item 0"), *item1 = find_text(&ui, "Item 1");
    int step = item0 && item1 ? item1->y - item0->y : 0;
    CHECK(step > 0, "the items are %d pixels apart", step);

    /* the bar, at the right edge of the box: its thumb at the top */
    r3_clear(&ctx, 0);
    r3_ui_render(&ctx, &ui);
    int bar = lx + lw - 1;
    CHECK(color[ly * W + bar] == ui.style.accent && color[(ly + lh - 1) * W + bar] == ui.style.widget,
          "the thumb at the top of the bar, the track below it");
    CHECK(color[(ly + lh) * W + bar] != ui.style.accent && color[(ly - 1) * W + bar] != ui.style.accent,
          "the bar stays in the box");

    /* the wheel scrolls by whole items, over the box only */
    r3_ui_input wheel = mouse(lx + 10, ly + 10, 0);
    wheel.scroll = 2;
    list_of(wheel, 12, &pressed);
    CHECK(ui.list_scroll == 2 * step, "two notches over the box: two items (%d)", ui.list_scroll);
    r3_ui_input away = mouse(lx + 10, ly - 30, 0);
    away.scroll = 2;
    list_of(away, 12, &pressed);
    CHECK(ui.list_scroll == 2 * step, "the wheel outside the box does not scroll it (%d)", ui.list_scroll);
    wheel.scroll = 100;
    list_of(wheel, 12, &pressed);
    int most = ui.list_scroll;
    const r3_ui_command *item11 = find_text(&ui, "Item 11");
    CHECK(item11 && item11->y < ly + lh && item11->y + step > ly + lh - 1, "scrolled to the end: the last item at the bottom");
    list_of(wheel, 12, &pressed);
    CHECK(ui.list_scroll == most && most > 0, "and no further (%d)", ui.list_scroll);
    r3_clear(&ctx, 0);
    r3_ui_render(&ctx, &ui);
    CHECK(color[(ly + lh - 1) * W + bar] == ui.style.accent && color[ly * W + bar] == ui.style.widget,
          "the thumb at the bottom now");

    /* the pad from there: up the list, which follows the focus back to the top */
    list_of(pad(R3_UI_NAV_DOWN), 12, &pressed);
    list_of(pad(R3_UI_NAV_DOWN), 12, &pressed);
    CHECK(strncmp(ui.description, "Item", 4) == 0, "down from the button before the list: an item in view (%s)",
          ui.description);
    for (int i = 0; i < 15 && strcmp(ui.description, "Item 0"); i++) list_of(pad(R3_UI_NAV_UP), 12, &pressed);
    list_of(pad(0), 12, &pressed);
    CHECK(!strcmp(ui.description, "Item 0") && ui.list_scroll == 0, "up to the first item: scrolled back to the top (%s, %d)",
          ui.description, ui.list_scroll);

    /* clicks: an item in the box; under the box, where items scrolled out of it lie, the button after the list */
    wheel.scroll = -100;
    list_of(wheel, 12, &pressed);
    CHECK(ui.list_scroll == 0, "back to the top");
    int x, y;
    CHECK(click_text("Item 1", &x, &y) && list_click(x, y, 12) == 1, "a click on an item in the box presses it");
    CHECK(click_text("After", &x, &y) && list_click(x, y, 12) == 100,
          "a click below the box presses the button there, not the item hidden under it");
    CHECK(list_click(lx + 10, ly - 3, 12) != 0, "a click just above the box does not press the first item");

    /* a short list: no bar, the items as wide as the box */
    list_of(pad(0), 2, &pressed);
    list_of(pad(0), 2, &pressed);
    r3_clear(&ctx, 0);
    r3_ui_render(&ctx, &ui);
    CHECK(!ui.list_bar && color[ly * W + bar] != ui.style.accent, "two items fit: no bar");
    CHECK(ui.dropped_commands == 0, "nothing dropped");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- choices and tabs ---- */

static void choice_frame(r3_ui_input in, int *index, int count, int *tab)
{
    static const char *const options[4] = { "A", "B", "C", "D" };
    static const char *const labels[3] = { "T0", "T1", "T2" };
    r3_ui_begin(&ui, &in);
    r3_ui_panel_begin(&ui, "Choice", 100, 40, 200, 0);
    r3_ui_tabs(&ui, labels, 3, tab);
    r3_ui_choice(&ui, "Mode", options, count, index);
    r3_ui_panel_end(&ui);
    r3_ui_end(&ui);
}

static void test_choice_and_tabs(void)
{
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_record(&ui, commands, 2048, text, sizeof text);
    int index = 0, tab = 0;
    choice_frame(pad(0), &index, 4, &tab);
    choice_frame(pad(R3_UI_NAV_DOWN), &index, 4, &tab);
    CHECK(ui.focus != 0 && index == 0, "the first press focuses the choice and changes nothing");
    for (int i = 0; i < 5; i++) choice_frame(pad(R3_UI_NAV_RIGHT), &index, 4, &tab);
    CHECK(index == 3, "right, five times: the last option, no further (%d)", index);
    choice_frame(pad(R3_UI_NAV_LEFT), &index, 4, &tab);
    CHECK(index == 2, "left: one back (%d)", index);
    for (int i = 0; i < 5; i++) choice_frame(pad(R3_UI_NAV_LEFT), &index, 4, &tab);
    CHECK(index == 0, "left, five times: the first (%d)", index);
    choice_frame(pad(R3_UI_NAV_CONFIRM), &index, 4, &tab);
    CHECK(index == 1, "CONFIRM: the next (%d)", index);
    index = 3;
    choice_frame(pad(R3_UI_NAV_CONFIRM), &index, 4, &tab);
    CHECK(index == 0, "CONFIRM on the last: round to the first (%d)", index);
    CHECK(find_text(&ui, "A") != NULL, "the option is drawn");

    /* the mouse: the right half of the value steps on, its left half back, the label to the next */
    const r3_ui_focusable *f = &ui.focusables[ui.this_frame][0];
    int x = f->x, w = f->w, my = f->y + f->h / 2, value_x = x + w / 2;
    int clicks[][2] = { { x + w - 3, 1 }, { x + w - 3, 2 }, { value_x + 2, 1 }, { x + 3, 2 }, { x + 3, 3 }, { x + 3, 0 } };
    for (size_t i = 0; i < sizeof clicks / sizeof clicks[0]; i++) {
        choice_frame(mouse(clicks[i][0], my, 0), &index, 4, &tab);
        choice_frame(mouse(clicks[i][0], my, 1), &index, 4, &tab);
        choice_frame(mouse(clicks[i][0], my, 0), &index, 4, &tab);
        CHECK(index == clicks[i][1], "click %d at x %d: %d (wanted %d)", (int)i, clicks[i][0], index, clicks[i][1]);
    }
    choice_frame(mouse(value_x + 2, my, 1), &index, 4, &tab);
    choice_frame(mouse(x + w + 20, my, 0), &index, 4, &tab);
    CHECK(index == 0, "pressed on the value, let go outside: nothing");

    /* what is out of range */
    index = 7;
    choice_frame(pad(0), &index, 4, &tab);
    CHECK(index == 3, "an index past the end is clamped to the last (%d)", index);
    index = -5;
    choice_frame(pad(0), &index, 4, &tab);
    CHECK(index == 0, "a negative one to the first (%d)", index);
    index = 2;
    choice_frame(pad(R3_UI_NAV_RIGHT), &index, 0, &tab);
    choice_frame(pad(R3_UI_NAV_CONFIRM), &index, 0, &tab);
    CHECK(index == 2 && find_text(&ui, "Mode") != NULL, "no options: the label alone, the index left alone");

    /* tabs: the shoulders step round; a press on one chooses it */
    tab = 0;
    choice_frame(pad(R3_UI_NAV_TAB_PREV), &index, 4, &tab);
    CHECK(tab == 2, "TAB_PREV from the first: the last (%d)", tab);
    choice_frame(pad(R3_UI_NAV_TAB_NEXT), &index, 4, &tab);
    CHECK(tab == 0, "TAB_NEXT from the last: the first (%d)", tab);
    choice_frame(pad(R3_UI_NAV_TAB_NEXT), &index, 4, &tab);
    CHECK(tab == 1, "and on (%d)", tab);
    int tx, ty;
    CHECK(click_text("T2", &tx, &ty), "the tabs are drawn");
    choice_frame(mouse(tx, ty, 0), &index, 4, &tab);
    choice_frame(mouse(tx, ty, 1), &index, 4, &tab);
    CHECK(tab == 2, "pressed on the third tab: chosen at once (%d)", tab);
    choice_frame(mouse(tx, ty, 0), &index, 4, &tab);
    tab = 9;
    choice_frame(pad(0), &index, 4, &tab);
    CHECK(tab == 2, "a tab past the end is clamped (%d)", tab);
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- the same frames recorded, drawn in two bands ---- */

static const uint32_t script[] = {
    0, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_CONFIRM, 0, R3_UI_NAV_RIGHT, R3_UI_NAV_DOWN, R3_UI_NAV_RIGHT,
    R3_UI_NAV_TAB_NEXT, R3_UI_NAV_RIGHT, R3_UI_NAV_TAB_NEXT, 0, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN,
    R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_CANCEL, 0, R3_UI_NAV_DOWN,
    R3_UI_NAV_CONFIRM, 0, R3_UI_NAV_LEFT, 0,
};

static void test_recorded(void)
{
    static uint16_t direct[W * H], banded[W * H], banded_depth[W * H];
    static r3_ui at_once, recorded;
    reset_buffer();
    r3_context top, bottom;
    r3_init(&top, W, H, banded, banded_depth, NULL, NULL, 0);
    r3_init(&bottom, W, H, banded, banded_depth, NULL, NULL, 0);
    r3_set_band(&top, 0, 151);
    r3_set_band(&bottom, 151, H);
    r3_ui_init(&at_once, &ctx, 1);
    r3_ui_init(&recorded, &ctx, 1);
    r3_ui_record(&recorded, commands, 2048, text, sizeof text);
    r3_ui_screen_push(&at_once, MAIN);
    r3_ui_screen_push(&recorded, MAIN);
    game a = { 0, 0, 0, 0, 0, 5, 7 }, b = a;
    int frames = (int)(sizeof script / sizeof script[0]), same = 0;
    for (int i = 0; i < frames; i++) {
        r3_ui_input in = pad(script[i]);
        if (i == 11) { /* the mouse over the list, scrolling it */
            in.pointer_x = 250;
            in.pointer_y = 120;
            in.scroll = 3;
        }
        r3_clear(&ctx, 0x0841);
        ctx.blend_phase = 0;
        menu_frame(&at_once, &in, &a);
        memcpy(direct, color, sizeof direct);
        menu_frame(&recorded, &in, &b);
        r3_clear(&top, 0x0841);
        r3_clear(&bottom, 0x0841);
        top.blend_phase = bottom.blend_phase = 0;
        r3_ui_render(&bottom, &recorded);
        r3_ui_render(&top, &recorded);
        same += memcmp(direct, banded, sizeof direct) == 0;
    }
    CHECK(same == frames, "every frame recorded and drawn in two bands is the frame drawn at once (%d of %d)", same, frames);
    CHECK(a.quit == b.quit && a.resolution == b.resolution && a.volume == b.volume && at_once.focus == recorded.focus,
          "and they behaved the same");
    CHECK(recorded.dropped_commands == 0, "nothing dropped");
}

/* ---- random input ---- */

static uint32_t seed = 12345;
static int next_random(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 8) % (uint32_t)n); }

static void test_random(void)
{
    static const char *const words[20] = { "a", "b", "c", "d", "e", "f", "g", "h", "i", "j",
                                            "k", "l", "m", "n", "o", "p", "q", "r", "s", "t" };
    static r3_ui_command few[41];
    static char few_text[316];
    static r3_ui_slot slots[5];
    memset(few_text + 300, 0x5A, 16);
    memset(&few[40], 0x5A, sizeof few[40]);
    memset(&slots[4], 0x5A, sizeof slots[4]);
    reset_buffer();
    r3_ui_init(&ui, &ctx, 1);
    r3_ui_slots(&ui, slots, 4);
    int value = 0, index = 0, tab = 0, lost = 0, deepest = 0;
    float volume = 0.5f;
    for (int frame = 0; frame < 4000; frame++) {
        if (frame % 50 == 0) ui.scale = 1 + next_random(3);
        r3_ui_record(&ui, frame % 3 ? few : NULL, 40, few_text, 300);
        r3_ui_input in = mouse(next_random(W + 40) - 20, next_random(H + 40) - 20, next_random(3) == 0);
        if (next_random(2)) in.pointer_x = in.pointer_y = -1;
        in.scroll = next_random(9) - 4;
        in.pressed = (uint32_t)next_random(256) & (uint32_t)next_random(256) & (uint32_t)next_random(256);
        in.held = (uint32_t)next_random(256) & (uint32_t)next_random(256);
        in.dt = next_random(5) * 0.05f - 0.05f;
        r3_ui_begin(&ui, &in);
        switch (next_random(12)) {
        case 0: r3_ui_screen_push(&ui, 1 + next_random(3)); break;
        case 1: r3_ui_screen_pop(&ui); break;
        case 2: r3_ui_modal_open(&ui, next_random(2) ? "M##a" : "M##b"); break;
        case 3: r3_ui_modal_close(&ui); break;
        default: break;
        }
        for (int p = 0; p < 1 + next_random(2); p++) {
            r3_ui_panel_begin(&ui, words[next_random(3)], next_random(400) - 50, next_random(300) - 50, next_random(300),
                              next_random(2) ? 0 : next_random(300));
            for (int i = 0; i < 14; i++) {
                switch (next_random(14)) {
                case 0: r3_ui_list_begin(&ui, words[next_random(2)], next_random(4) ? next_random(120) : -next_random(9)); break;
                case 1: r3_ui_list_end(&ui); break;
                case 2: r3_ui_row(&ui, next_random(5), NULL); break;
                case 3: r3_ui_default_focus(&ui); break;
                case 4: r3_ui_describe(&ui, words[next_random(20)]); break;
                case 5: r3_ui_choice(&ui, "C", words, next_random(6) - 1, &index); break;
                case 6: r3_ui_tabs(&ui, words, next_random(22) - 1, &tab); break;
                case 7: r3_ui_checkbox(&ui, "X", &value); break;
                case 8: r3_ui_slider(&ui, "S", &volume, 0.0f, 1.0f); break;
                case 9: r3_ui_push_id(&ui, next_random(4)); break;
                case 10: r3_ui_pop_id(&ui); break;
                case 11: r3_ui_label(&ui, "L"); break;
                default: r3_ui_button(&ui, words[next_random(20)]); break;
                }
            }
            if (next_random(2)) r3_ui_panel_end(&ui);
        }
        const char *window = next_random(2) ? "M##a" : "M##b";
        if (r3_ui_modal_begin(&ui, window, next_random(300) - 20)) {
            for (int i = 0; i < next_random(5); i++) {
                if (next_random(4) == 0) r3_ui_default_focus(&ui);
                r3_ui_button(&ui, words[next_random(4)]);
            }
            if (next_random(2)) r3_ui_modal_end(&ui);
        }
        if (next_random(30) == 0) r3_ui_modal_close(&ui);
        r3_ui_end(&ui);
        if (frame % 3) r3_ui_render(&ctx, &ui);
        /* the focus is on a widget of this frame, in the open window if there is one (or nowhere) */
        if (ui.focus && !ui.screen_changed) {
            int found = 0;
            for (int i = 0; i < ui.focusable_count[ui.this_frame]; i++)
                found |= ui.focusables[ui.this_frame][i].id == ui.focus && ui.focusables[ui.this_frame][i].scope == ui.modal;
            lost += !found;
        }
        if (ui.screen_depth > deepest) deepest = ui.screen_depth;
        if (ui.screen_depth < 0 || ui.screen_depth > R3_UI_SCREEN_DEPTH) lost++;
    }
    CHECK(lost == 0, "the focus is always on a widget it may be on (%d frames wrong)", lost);
    CHECK(deepest == R3_UI_SCREEN_DEPTH, "the stack was filled (%d)", deepest);
    int intact = 1;
    for (int i = 0; i < 16; i++) intact &= few_text[300 + i] == 0x5A;
    const uint8_t *after = (const uint8_t *)&few[40];
    for (size_t i = 0; i < sizeof few[40]; i++) intact &= after[i] == 0x5A;
    after = (const uint8_t *)&slots[4];
    for (size_t i = 0; i < sizeof slots[4]; i++) intact &= after[i] == 0x5A;
    CHECK(intact, "4000 random frames wrote nothing past the command list, the text buffer or the slot table");
    r3_ui_record(&ui, NULL, 0, NULL, 0);
}

/* ---- screenshots ---- */

static void shoot(const char *out, const char *name, const uint32_t *actions, int count)
{
    static uint16_t shot[1280 * 720], shot_depth[1280 * 720];
    r3_context c;
    r3_init(&c, 1280, 720, shot, shot_depth, NULL, NULL, 0);
    static r3_ui u;
    r3_ui_init(&u, &c, 1);
    r3_ui_virtual(&u, 640, 360);
    r3_ui_screen_push(&u, MAIN);
    game g = { 0, 0, 0, 1, 1, 6, 4 };
    for (int i = 0; i < count; i++) {
        r3_clear(&c, r3_rgb565(20, 40, 50));
        r3_ui_input in = pad(actions[i]);
        menu_frame(&u, &in, &g);
    }
    char path[512];
    snprintf(path, sizeof path, "%s/%s", out, name);
    save_bmp_565(path, shot, 1280, 720);
}

static void test_screenshots(const char *out)
{
    static const uint32_t settings[] = { 0, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_CONFIRM, 0, R3_UI_NAV_TAB_NEXT,
                                         R3_UI_NAV_TAB_NEXT, 0, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN,
                                         R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, 0, 0 };
    static const uint32_t quit[] = { 0, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_DOWN, R3_UI_NAV_CONFIRM, 0, 0, 0 };
    shoot(out, "ui_settings.bmp", settings, (int)(sizeof settings / sizeof settings[0]));
    shoot(out, "ui_quit.bmp", quit, (int)(sizeof quit / sizeof quit[0]));
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : ".";
    test_repeat();
    test_grid();
    test_whole_menu();
    test_window();
    test_list();
    test_choice_and_tabs();
    test_recorded();
    test_random();
    test_screenshots(out);
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
