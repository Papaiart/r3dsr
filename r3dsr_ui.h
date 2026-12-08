/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
#ifndef R3DSR_UI_H
#define R3DSR_UI_H

/*
 * Immediate-mode UI for R3DSR: text, panels, buttons, checkboxes, sliders and progress bars, drawn into the
 * context's colour buffer after the 3D scene. Nothing is allocated and nothing is kept per widget: the widgets
 * are called every frame and answer at once.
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
 * Mouse and keyboard / gamepad both work: up and down move the focus from widget to widget, activate presses
 * the focused one, left and right change sliders and checkboxes. A widget is known by its label; two widgets
 * with the same text in one panel tell themselves apart with a suffix that is not shown: "Play##level2".
 *
 * Text is UTF-8. The two built-in fonts (r3_ui_font_small, r3_ui_font_large) are pixel fonts with ASCII,
 * Latin-1, Latin Extended-A, the typographic quotes and dashes, the bullet, the ellipsis and the euro, so
 * "Beállítások" and "Hangerő" come out as written; tools/make_font.py turns a TrueType font into another.
 *
 * Drawing at once or recording: by default every widget draws into the context as it is called. Given a command
 * list (r3_ui_record), the widgets write drawing commands into it instead, and r3_ui_render draws them - the same
 * pixels, but whenever and as often as you like: after the 3D scene, or once per band on several threads.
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

typedef struct {
    int mouse_x, mouse_y; /* in buffer pixels */
    int mouse_down;       /* the primary button is held */
    /* keyboard or pad: 1 on the frame the key goes down (the platform layer turns repeats into presses) */
    int up, down, left, right, activate, back;
} r3_ui_input;

typedef struct {
    uint16_t text, text_dim, title_text, text_shadow;
    uint16_t panel, title, border;
    uint16_t widget, widget_hot, widget_held, accent, focus;
    uint8_t panel_alpha; /* 255 = solid panels */
    int padding, spacing; /* in font pixels: multiplied by the scale */
    const r3_ui_font *font, *title_font; /* widgets and free text; panel titles. NULL: r3_ui_font_small */
} r3_ui_style;

typedef enum { R3_UI_LEFT, R3_UI_CENTER, R3_UI_RIGHT } r3_ui_align;
typedef enum { R3_UI_PLAIN, R3_UI_SHADOW, R3_UI_OUTLINE } r3_ui_edge;

/* How r3_ui_print sets text. All zeros is a valid start: the style's font at the UI's scale, black, left
   aligned, no wrapping, no edge. */
typedef struct {
    const r3_ui_font *font; /* NULL: style.font */
    int scale;              /* font pixel size; 0: the UI's */
    uint16_t color;
    uint16_t edge_color;
    r3_ui_edge edge;        /* SHADOW: one font pixel down and right. OUTLINE: one font pixel all round */
    r3_ui_align align;      /* of every line: within `width`, or around x when width is 0 (CENTER: x is the
                               middle, RIGHT: x is the right edge) */
    int width;              /* > 0: lines break between words to fit (inside a word only if it alone is wider) */
} r3_ui_text_style;

/* One drawing command of a recorded frame. */
typedef enum { R3_UI_RECT, R3_UI_GLYPHS } r3_ui_command_type;

typedef struct {
    uint8_t type;           /* r3_ui_command_type */
    uint8_t alpha;          /* RECT: 255 = solid */
    uint8_t scale;          /* GLYPHS: font pixel size */
    uint8_t reserved;
    uint16_t color, reserved2;
    int32_t x, y, w, h;     /* RECT: the rectangle. GLYPHS: the pen at the top of the line, and in w the x that no
                               character may cross (h is not used) */
    uint32_t text, length;  /* GLYPHS: one line of UTF-8, in the text buffer given to r3_ui_record */
    const r3_ui_font *font; /* GLYPHS */
} r3_ui_command;

#define R3_UI_MAX_PANELS 16 /* panels whose height is remembered; past that, panels of height 0 may lose theirs */
#define R3_UI_FORMAT_BYTES 1024 /* the longest formatted text, the terminating zero included */

typedef struct {
    r3_context *ctx;
    r3_ui_style style;
    int scale; /* font pixel size: 1 = the font as drawn, 2 = every pixel 2 x 2, ... (at most 255) */
    r3_ui_input input;
    int mouse_was_down, mouse_pressed, mouse_released;
    uint32_t held;         /* the widget the mouse went down on, until it comes up */
    int focus;             /* keyboard / pad focus: the widget's place in the frame's order, -1 = none */
    int focus_count, last_focus_count;
    int navigating;        /* the focus frame is drawn once keys or the pad were used */
    /* the panel being filled */
    int in_panel;
    uint32_t panel_id;
    int panel_x, panel_y, panel_width, cursor_y;
    struct { uint32_t id; int height; } panel_heights[R3_UI_MAX_PANELS];
    /* recording (r3_ui_record): the frame's commands, from r3_ui_begin on; NULL commands = draw at once */
    r3_ui_command *commands;
    int command_count, command_capacity;
    char *text;
    uint32_t text_count, text_capacity;
    int dropped_commands;  /* this frame's commands that did not fit, in either list */
} r3_ui;

void r3_ui_init(r3_ui *ui, r3_context *ctx, int scale);
void r3_ui_begin(r3_ui *ui, const r3_ui_input *input);
void r3_ui_end(r3_ui *ui);

/* Records from now on into commands (capacity of them) and text (text_capacity bytes, the characters of the
   GLYPHS commands); every r3_ui_begin starts the list again. Commands that do not fit are left out and counted in
   dropped_commands. commands NULL: draw at once again. A menu takes a few hundred commands and a few KB of text. */
void r3_ui_record(r3_ui *ui, r3_ui_command *commands, int capacity, char *text, uint32_t text_capacity);
/* Draws the recorded commands into ctx, in order, clipped to its band: call it once per band to share the work
   between threads. The pixels are those the widgets would have drawn at once. */
void r3_ui_render(r3_context *ctx, const r3_ui *ui);

/* height 0 fits the panel to what was in it last frame (so the very first frame draws no background). */
void r3_ui_panel_begin(r3_ui *ui, const char *title, int x, int y, int width, int height);
void r3_ui_panel_end(r3_ui *ui);

/* Widgets go into the open panel, one under the other. */
void r3_ui_label(r3_ui *ui, const char *format, ...);
int r3_ui_button(r3_ui *ui, const char *label);                    /* 1 when pressed */
int r3_ui_checkbox(r3_ui *ui, const char *label, int *value);      /* 1 when changed */
int r3_ui_slider(r3_ui *ui, const char *label, float *value, float min, float max); /* 1 when changed */
void r3_ui_progress(r3_ui *ui, float fraction);
void r3_ui_separator(r3_ui *ui);

/* Free text anywhere (HUD), x and y its top left corner, with a one-pixel shadow when style.text_shadow differs
   from the colour. "\n" starts a new line; the formatted text is cut at R3_UI_FORMAT_BYTES - 1 bytes. */
void r3_ui_text(r3_ui *ui, int x, int y, uint16_t color, const char *format, ...);
/* Free text set as `style` says: font, size, alignment, wrapping, shadow or outline. */
void r3_ui_print(r3_ui *ui, int x, int y, const r3_ui_text_style *style, const char *format, ...);

/* The size r3_ui_print gives text (the edge not counted): the widest line, to the right edge of its last ink,
   and the lines times the line height. */
void r3_ui_text_size(const r3_ui *ui, const r3_ui_text_style *style, const char *text, int *width, int *height);
int r3_ui_text_width(const r3_ui *ui, const char *text); /* in style.font, of the whole string, "##" included */
int r3_ui_line_height(const r3_ui *ui);                  /* of style.font */

#endif
