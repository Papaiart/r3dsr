/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
#ifndef R3DSR_UI_H
#define R3DSR_UI_H

/*
 * Immediate-mode UI for R3DSR: text, panels, buttons, checkboxes, sliders and progress bars, drawn into the
 * context's colour buffer after the 3D scene with the built-in 5x8 font (r3dsr_font.h). Nothing is allocated and
 * nothing is kept per widget: the widgets are called every frame and answer at once.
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
 * Drawing at once or recording: by default every widget draws into the context as it is called. Given a command
 * list (r3_ui_record), the widgets write drawing commands into it instead, and r3_ui_render draws them - the same
 * pixels, but whenever and as often as you like: after the 3D scene, or once per band on several threads.
 */

#include "r3dsr.h"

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
} r3_ui_style;

/* One drawing command of a recorded frame. */
typedef enum { R3_UI_RECT, R3_UI_GLYPHS } r3_ui_command_type;

typedef struct {
    uint8_t type;           /* r3_ui_command_type */
    uint8_t alpha;          /* RECT: 255 = solid */
    uint8_t scale;          /* GLYPHS: font pixel size */
    uint8_t reserved;
    uint16_t color, reserved2;
    int32_t x, y, w, h;     /* RECT: the rectangle. GLYPHS: where the text starts, and in w the x that no character
                               may cross (h is not used) */
    uint32_t text, length;  /* GLYPHS: the characters, in the text buffer given to r3_ui_record */
} r3_ui_command;

#define R3_UI_MAX_PANELS 16 /* panels whose height is remembered; past that, panels of height 0 may lose theirs */

typedef struct {
    r3_context *ctx;
    r3_ui_style style;
    int scale; /* font pixel size: 1 = 6 x 8 per character */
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

/* Free text anywhere (HUD), with a one-pixel shadow when style.text_shadow differs from the colour. */
void r3_ui_text(r3_ui *ui, int x, int y, uint16_t color, const char *format, ...);
int r3_ui_text_width(const r3_ui *ui, const char *text); /* of the whole string, "##" included, as r3_ui_text draws it */
int r3_ui_line_height(const r3_ui *ui);

#endif
