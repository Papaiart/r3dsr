/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
#ifndef R3DSR_UI_H
#define R3DSR_UI_H

/*
 * Immediate-mode UI for R3DSR: text, panels, buttons, checkboxes, sliders, choices, tabs, scrolling lists, modal
 * windows, a stack of screens and key bindings, and for a HUD bars, counters, notices and button hints; drawn into
 * the context's colour buffer after the 3D scene. Nothing is allocated: the widgets are called every frame and
 * answer at once.
 *
 *   r3_ui_begin(&ui, &input);
 *   r3_ui_panel_begin(&ui, "Options", 20, 20, 160, 0);
 *   if (r3_ui_button(&ui, "Start")) start_game();
 *   r3_ui_checkbox(&ui, "Shadows", &shadows);
 *   r3_ui_slider(&ui, "Volume", &volume, 0.0f, 1.0f);
 *   r3_ui_panel_end(&ui);
 *   r3_ui_text(&ui, 4, 4, r3_rgb565(255, 255, 0), "%d fps", fps);
 *   r3_ui_end(&ui);
 *
 * Mouse and keyboard / gamepad both work. The game turns its keys and buttons into actions (R3_UI_NAV_UP ...
 * R3_UI_NAV_TAB_NEXT); the directions move the focus to the nearest widget that way, CONFIRM presses it, left and
 * right change sliders, checkboxes and choices, CANCEL closes a modal window or goes back a screen. Moving the
 * mouse hides the focus; the next press only shows it again, where it was (after a click it is on the widget
 * clicked, and acts on it at once). A widget is
 * known by its label; two widgets with the same text in one panel tell themselves apart with a suffix that is not
 * shown, "Play##level2", or with r3_ui_push_id.
 *
 * Text is UTF-8. The two built-in fonts (r3_ui_font_small, r3_ui_font_large) are pixel fonts with ASCII,
 * Latin-1, Latin Extended-A, the typographic quotes and dashes, the bullet, the ellipsis and the euro, so
 * "Beállítások" and "Hangerő" come out as written; tools/make_font.py turns a TrueType font into another.
 *
 * Layout: by default positions are buffer pixels. r3_ui_virtual(&ui, 640, 360) makes the UI think in a design
 * resolution instead, put on the buffer at the largest whole multiple that fits (1920 x 1080: 3x), centred: every
 * position and size given to the UI is then a design pixel. r3_ui_anchor places a box at one of nine points of the
 * safe area (the screen less a margin, 5% by default, for TVs); r3_ui_row and r3_ui_grid set widgets side by side.
 *
 * Drawing at once or recording: by default every widget draws into the context as it is called. Given a command
 * list (r3_ui_record), the widgets write drawing commands into it instead, and r3_ui_render draws them - the same
 * pixels, but whenever and as often as you like: after the 3D scene, or once per band on several threads.
 *
 * Sound: the UI plays none. After r3_ui_end, ui.events lists what happened in the frame (the focus moved, a button
 * was pressed, a value changed, CANCEL went back, an action could do nothing), for the game to play its sounds by.
 * Animations (style.animations = 1) are off by default, so that every frame is what the input made it.
 */

#include "r3dsr.h"

/* ---- fonts ---- */

typedef struct {
    uint32_t codepoint;
    uint32_t bitmap;        /* where its rows begin in the font's bitmap, in bytes */
    uint8_t width, height;  /* of its ink, in font pixels; 0 for a space */
    int8_t x, y;            /* the ink's top left corner: x from the pen, y from the top of the line */
    uint8_t advance;        /* how far the pen moves on */
    uint8_t reserved;
} r3_ui_glyph;

typedef struct {
    const r3_ui_glyph *glyphs; /* sorted by codepoint */
    int glyph_count;
    const uint8_t *bitmap;     /* 1 bit a pixel, the leftmost the most significant; every row starts a new byte */
    int line_height;           /* from the top of one line to the top of the next */
    int baseline;              /* from the top of the line to the baseline */
    uint32_t fallback;         /* drawn for characters the font lacks and for broken UTF-8 */
} r3_ui_font;

/* Pixel fonts drawn for R3DSR. Small: capitals 7 pixels high, lines of 11 (the default). Large, for titles and
   for high resolutions: capitals 8 pixels high, lines of 15. Both are proportional, with equally wide digits. */
extern const r3_ui_font r3_ui_font_small;
extern const r3_ui_font r3_ui_font_large;

/* The character that begins at text[*i], of `length` bytes in all, and *i moved past it. Broken UTF-8 (a stray
   or missing continuation byte, an overlong form, a surrogate, past U+10FFFF) gives U+FFFD and moves one byte;
   nothing past `length` is read. */
uint32_t r3_ui_utf8_next(const char *text, size_t length, size_t *i);

/* ---- input, style and commands ---- */

/* The actions of r3_ui_input.pressed and .held: the game binds its keys and pad buttons to them. */
enum {
    R3_UI_NAV_UP = 1, R3_UI_NAV_DOWN = 2, R3_UI_NAV_LEFT = 4, R3_UI_NAV_RIGHT = 8,
    R3_UI_NAV_CONFIRM = 16, R3_UI_NAV_CANCEL = 32, R3_UI_NAV_TAB_PREV = 64, R3_UI_NAV_TAB_NEXT = 128
};

typedef struct {
    int pointer_x, pointer_y; /* the mouse, in buffer pixels; outside the buffer (-1, -1) when there is none */
    int pointer_down;         /* its primary button is held */
    int scroll;               /* wheel clicks this frame; positive moves a list on, towards its end */
    uint32_t pressed;         /* actions that went down this frame - once, not the platform's key repeats */
    uint32_t held;            /* actions held down now: a direction held repeats (r3_ui.repeat_delay, _interval) */
    float dt;                 /* seconds since the last frame, for the repeat */
} r3_ui_input;

typedef enum { R3_UI_LEFT, R3_UI_CENTER, R3_UI_RIGHT } r3_ui_align;
typedef enum { R3_UI_PLAIN, R3_UI_SHADOW, R3_UI_OUTLINE } r3_ui_edge;

/* A picture: a rectangle of a texture, in texels - an icon in an atlas, say. w or h 0: the whole texture. Drawn at
   its size times the UI's scale unless told otherwise, so pixel art stays sharp. */
typedef struct {
    const r3_texture *texture;
    int x, y, w, h;
} r3_ui_picture;

/* A nine-slice frame: a picture and how many texels of each edge do not stretch. The corners keep their size (times
   the scale), the edges stretch along, the middle both ways; a frame smaller than its corners shrinks them. */
typedef struct {
    r3_ui_picture picture;
    uint8_t left, top, right, bottom;
} r3_ui_frame;

/* A skin: pictures in place of the style's colours. Each part is optional - one without a texture is drawn in the
   style's colour as before - and drawn untinted (a panel with style.panel_alpha). */
typedef struct {
    r3_ui_frame panel, title;                    /* a panel's background with its border (its left, right and
                                                    bottom edges keep the contents in, where they are wider than
                                                    the padding); its title bar */
    r3_ui_frame widget, widget_hot, widget_held; /* buttons, boxes, slider tracks, choices, tabs: idle, lit, held */
    r3_ui_frame selected;                        /* the chosen tab */
    r3_ui_frame fill;                            /* what a slider or a progress bar has filled; a list's thumb */
    r3_ui_frame focus;                           /* around the focused widget, in place of the outline; its middle
                                                    is left out, so the widget shows through */
    r3_ui_picture check;                         /* in a checked box, in its middle */
} r3_ui_skin;

typedef struct {
    uint16_t text, text_dim, title_text, text_shadow;
    uint16_t panel, title, border;
    uint16_t widget, widget_hot, widget_held, accent, focus;
    uint8_t panel_alpha; /* 255 = solid panels */
    uint16_t dim;         /* laid over the screen behind a modal window, */
    uint8_t dim_alpha;    /* this opaque */
    int padding, spacing; /* in font pixels: multiplied by the scale */
    const r3_ui_font *font, *title_font; /* widgets and free text; panel titles. NULL: r3_ui_font_small */
    r3_ui_align label_align; /* of r3_ui_label in its line or cell */
    const r3_ui_skin *skin;  /* NULL: colours only */
    uint16_t trail;          /* r3_ui_bar: what was just lost, until it drains away */
    /* 1: a widget lighting up fades in and out (0.1 s), a pressed one flashes, the panels of a new screen slide in
       (0.2 s), notices slide in and out. 0 (the default): none; every frame is what the input made it. */
    int animations;
} r3_ui_style;

/* How r3_ui_print sets text. All zeros is a valid start: the style's font at the UI's scale, black, left
   aligned, no wrapping, no edge. */
typedef struct {
    const r3_ui_font *font; /* NULL: style.font */
    int scale;              /* font pixel size in UI pixels; 0: the UI's */
    uint16_t color;
    uint16_t edge_color;
    r3_ui_edge edge;        /* SHADOW: one font pixel down and right. OUTLINE: one font pixel all round */
    r3_ui_align align;      /* of every line: within `width`, or around x when width is 0 (CENTER: x is the
                               middle, RIGHT: x is the right edge) */
    int width;              /* in UI pixels; > 0: lines break between words to fit (inside a word only if it
                               alone is wider) */
} r3_ui_text_style;

/* One drawing command of a recorded frame. */
typedef enum { R3_UI_RECT, R3_UI_GLYPHS, R3_UI_IMAGE } r3_ui_command_type;

typedef struct {
    uint8_t type;           /* r3_ui_command_type */
    uint8_t alpha;          /* RECT, IMAGE: 255 = solid */
    uint8_t scale;          /* GLYPHS: font pixel size */
    uint8_t reserved;
    uint16_t color, reserved2; /* IMAGE: the tint */
    int32_t x, y, w, h;     /* RECT: the rectangle, clipped already. GLYPHS: the pen at the top of the line, and in
                               w the x that no character may cross (h is not used). IMAGE: where it is stretched to */
    uint32_t text, length;  /* GLYPHS: one line of UTF-8, in the text buffer given to r3_ui_record */
    int32_t clip_top, clip_bottom; /* GLYPHS, IMAGE: the rows it may draw, clip_top to clip_bottom - 1 (a list's box) */
    const r3_ui_font *font; /* GLYPHS */
    const r3_texture *texture; /* IMAGE: the texels sx, sy, sw x sh of it (r3_draw_image) */
    int32_t sx, sy, sw, sh;
} r3_ui_command;

/* What the UI remembers of a widget or panel from one frame to the next, kept by ID in a small table (r3_ui_slots).
   A slot not used in the last frame may be given to another ID. */
typedef struct {
    uint32_t id;        /* 0: never used */
    uint32_t frame;     /* the frame it was last used in */
    int32_t size[2];    /* what was measured: a panel's width and height, in buffer pixels */
    float value[4];     /* for animations and scrolling (later phases) */
} r3_ui_slot;

/* What happened in a frame, for the game's sounds: ui.events after r3_ui_end. */
typedef enum {
    R3_UI_EVENT_FOCUS,   /* the keys or the pad moved the focus to another widget */
    R3_UI_EVENT_HOVER,   /* the mouse came onto another widget */
    R3_UI_EVENT_PRESS,   /* a button was pressed; a key binding began to wait */
    R3_UI_EVENT_CHANGE,  /* a checkbox, slider, choice, tab or key binding changed */
    R3_UI_EVENT_BACK,    /* CANCEL closed a window, went back a screen or stopped a key binding waiting */
    R3_UI_EVENT_BLOCKED  /* an action that did nothing: a slider or choice at its end, a direction with nowhere to
                            go, CANCEL on the first screen */
} r3_ui_event_type;

typedef struct {
    uint32_t type;      /* r3_ui_event_type */
    uint32_t id;        /* the widget's ID; 0 for tabs, and for CANCEL the window or nothing */
} r3_ui_event;

/* A button hint of r3_ui_hints: the game's picture of the button (icon), or else a key's name in a box, then what
   it does. */
typedef struct {
    const r3_ui_picture *icon;
    const char *key;
    const char *text;
} r3_ui_hint;

/* The nine points of r3_ui_anchor: the row is anchor / 3, the column anchor % 3. */
typedef enum {
    R3_UI_TOP_LEFT, R3_UI_TOP_CENTER, R3_UI_TOP_RIGHT,
    R3_UI_MIDDLE_LEFT, R3_UI_MIDDLE_CENTER, R3_UI_MIDDLE_RIGHT,
    R3_UI_BOTTOM_LEFT, R3_UI_BOTTOM_CENTER, R3_UI_BOTTOM_RIGHT
} r3_ui_anchor_point;

#define R3_UI_FORMAT_BYTES 1024 /* the longest formatted text, the terminating zero included */
#define R3_UI_BUILT_IN_SLOTS 16 /* the slot table used until r3_ui_slots gives another */
#define R3_UI_MAX_COLUMNS 16    /* cells of a row or grid line; more are cut to this */
#define R3_UI_ID_DEPTH 16       /* r3_ui_push_id levels that count; deeper ones are kept apart no more */
#define R3_UI_MAX_FOCUSABLE 128 /* widgets a frame the focus can reach; past that, counted in dropped_focusables */
#define R3_UI_SCREEN_DEPTH 8    /* r3_ui_screen_push levels; deeper pushes replace the top */
#define R3_UI_DESCRIPTION_BYTES 256 /* the longest r3_ui_describe text kept, the terminating zero included */
#define R3_UI_MAX_EVENTS 16     /* a frame's events; past that, counted in dropped_events */
#define R3_UI_MAX_NOTICES 4     /* notices shown at once; a fifth pushes the oldest out */
#define R3_UI_NOTICE_BYTES 96   /* the longest notice kept, the terminating zero included */

/* A widget the focus can move to, as the frame placed it: in buffer pixels. */
typedef struct {
    uint32_t id, scope;     /* scope: the modal window it is in, 0 for the screen */
    int32_t x, y, w, h;
    uint32_t flags;         /* R3_UI_FOCUS_ */
} r3_ui_focusable;

enum { R3_UI_FOCUS_HORIZONTAL = 1, /* left and right change it rather than move the focus */
       R3_UI_FOCUS_DEFAULT = 2 };  /* takes the focus when its screen or window opens */

typedef struct {
    r3_context *ctx;
    r3_ui_style style;
    int scale; /* font pixel size: 1 = the font as drawn, 2 = every pixel 2 x 2, ... (scale x unit at most 255) */
    r3_ui_input input;
    uint32_t nav;          /* this frame's actions: input.pressed and the repeats of held directions */
    float repeat_delay, repeat_interval; /* a held direction repeats after 0.4 s, then every 0.08 s */
    float repeat_time[4];  /* of up, down, left, right: until the next repeat */
    int pointer_was_down, pointer_pressed, pointer_released, last_pointer_x, last_pointer_y;
    uint32_t held;         /* the widget the mouse went down on, until it comes up */
    uint32_t focus;        /* the keyboard / pad focus: a widget's ID, 0 = none */
    int navigating;        /* keys or the pad were used last: the focus is shown; the mouse moving hides it */
    int focus_clicked;     /* the focus was put by a click, not left hidden by keys */
    /* the widgets the focus can reach: this frame's and last frame's (where the directions look) */
    r3_ui_focusable focusables[2][R3_UI_MAX_FOCUSABLE];
    int focusable_count[2], this_frame; /* focusables[this_frame] is being filled */
    int dropped_focusables;
    uint32_t next_flags;   /* r3_ui_default_focus for the next widget */
    const char *next_description;
    char description[R3_UI_DESCRIPTION_BYTES]; /* of the widget focused or under the mouse this frame */
    /* screens and the modal window */
    struct { int screen; uint32_t focus; } screens[R3_UI_SCREEN_DEPTH];
    int screen_depth, screen_changed;
    uint32_t modal, modal_at_begin, modal_return; /* the open window; open when the frame began; focus to return to */
    int in_modal;
    /* what widgets may draw into (a list's box), in buffer pixels; clip_w < 0: all of the buffer */
    int clip_x, clip_y, clip_w, clip_h;
    /* the list being filled */
    int in_list, list_slot, list_x, list_y, list_w, list_h, list_scroll, list_follow, list_top, list_bar;
    int inner_x, inner_width, saved_inner_x, saved_inner_width, saved_clip[4];
    /* the view, worked out from the buffer's size by r3_ui_virtual and r3_ui_begin */
    int virtual_width, virtual_height; /* 0: positions are buffer pixels */
    int unit;              /* buffer pixels to a UI pixel: 1, or the whole multiple of the virtual resolution */
    int origin_x, origin_y; /* where the UI's (0, 0) is in the buffer */
    int safe_percent;      /* the margin left free on every side of the screen for r3_ui_anchor; 5 by default */
    /* the panel being filled, and how its widgets are laid out */
    int in_panel;
    uint32_t panel_id;
    int panel_x, panel_y, panel_width, cursor_y, panel_slot; /* inner_x, inner_width: where widgets go */
    int columns, column, repeat, cell_height, line_height; /* columns 0: one widget a line */
    int cell_x[R3_UI_MAX_COLUMNS], cell_width[R3_UI_MAX_COLUMNS];
    /* IDs: the r3_ui_push_id stack and an r3_ui_next_id waiting for its widget */
    uint32_t id_stack[R3_UI_ID_DEPTH];
    int id_depth;
    uint32_t next_key;
    /* the slot table: the caller's (r3_ui_slots), or the one built in */
    r3_ui_slot *slots;
    int slot_count;
    r3_ui_slot built_in_slots[R3_UI_BUILT_IN_SLOTS];
    uint32_t frame;
    int dropped_slots;     /* this frame's IDs that found the table full: a panel of height 0 draws no background */
    /* recording (r3_ui_record): the frame's commands, from r3_ui_begin on; NULL commands = draw at once */
    r3_ui_command *commands;
    int command_count, command_capacity;
    char *text;
    uint32_t text_count, text_capacity;
    int dropped_commands;  /* this frame's commands that did not fit, in either list */
    /* what happened this frame, filled from r3_ui_begin to r3_ui_end */
    r3_ui_event events[R3_UI_MAX_EVENTS];
    int event_count, dropped_events;
    float dt;              /* input.dt, made safe: 0 for NaN, negative or absurd values */
    uint32_t hover_now, hover_last; /* the widget under the mouse this frame and last */
    /* animations: the widget lit (fading in) and the one before it (fading out), a flash, the screen's slide */
    uint32_t lit_now, lit_id, faded_id, flash_id;
    float lit_level, faded_level, flash, slide;
    int slide_dir;
    /* notices (r3_ui_notify): the oldest first, each shown for notice_time seconds (3) */
    struct { char text[R3_UI_NOTICE_BYTES]; float age; } notices[R3_UI_MAX_NOTICES];
    int notice_count;
    float notice_time;
    /* r3_ui_bar: what was lost stays trail_delay seconds (0.5), then drains at trail_speed (0.6 of the bar) a second */
    float trail_delay, trail_speed;
    /* the key binding waiting for a key, and the frame it began in */
    uint32_t binding, binding_frame;
    int binding_seen;
} r3_ui;

void r3_ui_init(r3_ui *ui, r3_context *ctx, int scale);
void r3_ui_begin(r3_ui *ui, const r3_ui_input *input);
void r3_ui_end(r3_ui *ui);

/* How many of this frame's events (ui.events, after r3_ui_end) are of `type`. */
int r3_ui_event_count(const r3_ui *ui, r3_ui_event_type type);

/* ---- layout ---- */

/* From now on positions and sizes are pixels of a width x height design, drawn at the largest whole multiple that
   fits the buffer (at least 1) and centred; what is left over is a border the UI does not touch. The fonts grow
   with it. 0, 0: buffer pixels again. Mouse positions stay buffer pixels. */
void r3_ui_virtual(r3_ui *ui, int width, int height);
/* The safe area, in UI pixels: the whole buffer less safe_percent on every side (not only the virtual screen, so
   that a HUD sits in the corners of a wide screen too). */
void r3_ui_safe_area(const r3_ui *ui, int *x, int *y, int *width, int *height);
/* The top left corner for a width x height box at a point of the safe area, moved by dx, dy. */
void r3_ui_anchor(const r3_ui *ui, r3_ui_anchor_point point, int width, int height, int dx, int dy, int *x, int *y);

/* The next `columns` widgets of the panel side by side, in cells of the panel's width less the spacing between
   them. widths[i] > 0: UI pixels; < 0: a share of what the fixed cells leave (-1, -2: one part, two parts);
   widths NULL: all equal. Then one widget a line again. */
void r3_ui_row(r3_ui *ui, int columns, const int *widths);
/* Widgets in a grid until r3_ui_column or the panel's end: `columns` to a line, cells cell_width x cell_height
   (0: equal shares of the panel's width; the height of a widget row). */
void r3_ui_grid(r3_ui *ui, int columns, int cell_width, int cell_height);
void r3_ui_column(r3_ui *ui); /* back to one widget a line */

/* ---- focus, screens and windows ---- */

/* The next widget takes the focus when its screen or modal window opens (else the first one does). */
void r3_ui_default_focus(r3_ui *ui);
/* A line describing the next widget; r3_ui_description gives the one of the widget focused (or under the mouse)
   this frame, "" if none: call it after the widgets and draw it where you like. */
void r3_ui_describe(r3_ui *ui, const char *text);
const char *r3_ui_description(const r3_ui *ui);

/* A stack of screens, by numbers of the game's: draw the widgets of r3_ui_screen's. A push or pop takes effect at
   once; the focus a screen had is given back when it is on top again. CANCEL pops, down to the first screen. */
void r3_ui_screen_push(r3_ui *ui, int screen);
void r3_ui_screen_pop(r3_ui *ui);
int r3_ui_screen(const r3_ui *ui); /* 0 before the first push */

/* A modal window, known by its label ("Kilépés##quit"): r3_ui_modal_open opens it; every frame after the screen's
   widgets, if (r3_ui_modal_begin(ui, label, width)) { widgets; r3_ui_modal_end(ui); }. While it is open the screen
   behind is dimmed and deaf, the focus stays in the window, and CANCEL or r3_ui_modal_close closes it; the focus
   goes back to where it was. width in UI pixels; the window is centred on the screen. */
void r3_ui_modal_open(r3_ui *ui, const char *label);
void r3_ui_modal_close(r3_ui *ui);
int r3_ui_modal_begin(r3_ui *ui, const char *label, int width);
void r3_ui_modal_end(r3_ui *ui);

/* ---- IDs and remembered state ---- */

/* Widgets are known by their label within their panel. Inside push_id / pop_id they are also known by the values
   pushed, so a list of fifty "Drop" buttons needs no "##" suffixes. r3_ui_begin empties the stack. */
void r3_ui_push_id(r3_ui *ui, int value);
void r3_ui_pop_id(r3_ui *ui);
/* The next widget is known by `key`, not by its label: a translated label may then change freely. */
void r3_ui_next_id(r3_ui *ui, const char *key);
/* The slot table, count slots (cleared here): one per panel, with room to spare. NULL: the 16 built in. */
void r3_ui_slots(r3_ui *ui, r3_ui_slot *slots, int count);

/* Records from now on into commands (capacity of them) and text (text_capacity bytes, the characters of the
   GLYPHS commands); every r3_ui_begin starts the list again. Commands that do not fit are left out and counted in
   dropped_commands. commands NULL: draw at once again. A menu takes a few hundred commands and a few KB of text. */
void r3_ui_record(r3_ui *ui, r3_ui_command *commands, int capacity, char *text, uint32_t text_capacity);
/* Draws the recorded commands into ctx, in order, clipped to its band: call it once per band to share the work
   between threads. The pixels are those the widgets would have drawn at once. */
void r3_ui_render(r3_context *ctx, const r3_ui *ui);

/* In UI pixels. height 0 fits the panel to what was in it last frame (so the very first frame draws no background;
   the height is kept in the slot table). */
void r3_ui_panel_begin(r3_ui *ui, const char *title, int x, int y, int width, int height);
void r3_ui_panel_end(r3_ui *ui);

/* Widgets go into the open panel, one under the other, or as r3_ui_row and r3_ui_grid set them. In a cell a
   widget is as high as the cell, bars and lines keep their thickness in its middle, and text is centred upright. */
void r3_ui_label(r3_ui *ui, const char *format, ...);
int r3_ui_button(r3_ui *ui, const char *label);                    /* 1 when pressed */
int r3_ui_button_icon(r3_ui *ui, const r3_ui_picture *icon, const char *label); /* the icon before the label */
int r3_ui_checkbox(r3_ui *ui, const char *label, int *value);      /* 1 when changed */
int r3_ui_slider(r3_ui *ui, const char *label, float *value, float min, float max); /* 1 when changed */
int r3_ui_slider_int(r3_ui *ui, const char *label, int *value, int min, int max); /* steps of 1; 1 when changed */
/* label  < option >: left and right (or a click on either half) step through the options, CONFIRM moves to the
   next and wraps. 1 when changed. */
int r3_ui_choice(r3_ui *ui, const char *label, const char *const *options, int count, int *index);
/* A row of tabs: TAB_PREV and TAB_NEXT (shoulder buttons) or a click choose one. 1 when changed. */
int r3_ui_tabs(r3_ui *ui, const char *const *labels, int count, int *selected);
/* The widgets between list_begin and list_end scroll in a box `height` UI pixels high: the wheel scrolls it, the
   focus moving in it keeps the focused widget in view, a bar on the right shows where it is. Not nested. */
void r3_ui_list_begin(r3_ui *ui, const char *name, int height);
void r3_ui_list_end(r3_ui *ui);
void r3_ui_progress(r3_ui *ui, float fraction);
/* A picture in the panel, `width` x `height` UI pixels; 0 for both: its size times the scale; 0 for one: as the other
   keeps it in proportion. Narrowed to the line if wider; placed in it as style.label_align says. */
void r3_ui_image(r3_ui *ui, const r3_ui_picture *picture, int width, int height);
void r3_ui_separator(r3_ui *ui);
/* A key binding: label on the left, key_name on the right. CONFIRM or a click makes it wait for a key (it shows
   "..." and the UI takes no actions); from the next frame on it returns 1 while it waits, and the game gives it
   the next key or button it sees: set the binding, then r3_ui_binding_done. CANCEL or a click stops the wait. */
int r3_ui_binding(r3_ui *ui, const char *label, const char *key_name);
void r3_ui_binding_done(r3_ui *ui);

/* Free text anywhere (HUD), x and y its top left corner in UI pixels, with a one-pixel shadow when style.text_shadow differs
   from the colour. "\n" starts a new line; the formatted text is cut at R3_UI_FORMAT_BYTES - 1 bytes. */
void r3_ui_text(r3_ui *ui, int x, int y, uint16_t color, const char *format, ...);
/* Free text set as `style` says: font, size, alignment, wrapping, shadow or outline. */
void r3_ui_print(r3_ui *ui, int x, int y, const r3_ui_text_style *style, const char *format, ...);

/* A picture or a nine-slice frame anywhere (a HUD), at x, y in UI pixels, width x height (a picture: 0 as in
   r3_ui_image). tint multiplies the picture's colours: 0xFFFF leaves them. */
void r3_ui_draw_picture(r3_ui *ui, const r3_ui_picture *picture, int x, int y, int width, int height, uint16_t tint);
void r3_ui_draw_frame(r3_ui *ui, const r3_ui_frame *frame, int x, int y, int width, int height);

/* ---- HUD ---- */

/* A bar at x, y, width x height UI pixels, filled `fraction` (0..1) in `color` on style.widget (the skin's widget
   frame, the fill inside its edges). Given a key, what the fraction loses stays in style.trail for a moment and
   then drains (ui.trail_delay, trail_speed); what it gains shows at once. NULL: no trail. */
void r3_ui_bar(r3_ui *ui, const char *key, int x, int y, int width, int height, float fraction, uint16_t color);
/* An icon and a text after it ("x 24"), at x, y in UI pixels: x is its left edge, its middle or its right edge as
   align says. Returns its width in UI pixels. The icon may be NULL. */
int r3_ui_counter(r3_ui *ui, const r3_ui_picture *icon, int x, int y, r3_ui_align align, const char *format, ...);
/* A notice, shown for ui.notice_time seconds by r3_ui_notices; a fifth pushes the oldest out. */
void r3_ui_notify(r3_ui *ui, const char *format, ...);
/* The notices, each in a box `width` UI pixels wide, stacked from a point of the safe area (moved by dx, dy, as
   r3_ui_anchor does) away from its edge. */
void r3_ui_notices(r3_ui *ui, r3_ui_anchor_point point, int dx, int dy, int width);
/* A line of button hints ("A Choose   B Back") at a point of the safe area, moved by dx, dy. */
void r3_ui_hints(r3_ui *ui, const r3_ui_hint *hints, int count, r3_ui_anchor_point point, int dx, int dy);

/* The size r3_ui_print gives text, in UI pixels (the edge not counted): the widest line, to the right edge of its last ink,
   and the lines times the line height. */
void r3_ui_text_size(const r3_ui *ui, const r3_ui_text_style *style, const char *text, int *width, int *height);
int r3_ui_text_width(const r3_ui *ui, const char *text); /* in style.font, of the whole string, "##" included */
int r3_ui_line_height(const r3_ui *ui);                  /* of style.font */

#endif
