/*
 * R3DSR render engine - https://github.com/Papaiart/r3dsr
 * Copyright (c) 2026 PapaiArt. SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 OR LicenseRef-PapaiArt-Commercial (see LICENSE, COMMERCIAL.md)
 */
#include "r3dsr_ui.h"
#include "r3dsr_font.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const r3_ui_font r3_ui_font_small = R3_FONT_SMALL;
const r3_ui_font r3_ui_font_large = R3_FONT_LARGE;

#define NO_CLIP INT64_MAX
#define FAR_OFF ((int64_t)1 << 30) /* text placed further out than this cannot reach any buffer */

void r3_ui_init(r3_ui *ui, r3_context *ctx, int scale)
{
    memset(ui, 0, sizeof *ui);
    ui->ctx = ctx;
    ui->scale = scale < 1 ? 1 : scale > 255 ? 255 : scale;
    ui->focus = -1;
    r3_ui_style *s = &ui->style;
    s->text = r3_rgb565(230, 232, 238);
    s->text_dim = r3_rgb565(150, 155, 170);
    s->title_text = r3_rgb565(255, 255, 255);
    s->text_shadow = r3_rgb565(0, 0, 0);
    s->panel = r3_rgb565(24, 28, 40);
    s->title = r3_rgb565(52, 72, 120);
    s->border = r3_rgb565(80, 96, 140);
    s->widget = r3_rgb565(48, 56, 78);
    s->widget_hot = r3_rgb565(66, 78, 108);
    s->widget_held = r3_rgb565(36, 42, 60);
    s->accent = r3_rgb565(90, 150, 240);
    s->focus = r3_rgb565(255, 200, 80);
    s->panel_alpha = 220;
    s->padding = 2;
    s->spacing = 2;
    s->font = &r3_ui_font_small;
    s->title_font = &r3_ui_font_small;
}

/* ---- UTF-8 and glyphs ---- */

uint32_t r3_ui_utf8_next(const char *text, size_t length, size_t *i)
{
    const unsigned char *s = (const unsigned char *)text;
    size_t at = *i;
    if (at >= length) return 0xFFFD;
    unsigned lead = s[at];
    *i = at + 1; /* what a broken sequence moves */
    if (lead < 0x80) return lead;
    int more;
    uint32_t c, least;
    if (lead >= 0xC2 && lead <= 0xDF) { more = 1; c = lead & 0x1F; least = 0x80; }
    else if (lead >= 0xE0 && lead <= 0xEF) { more = 2; c = lead & 0x0F; least = 0x800; }
    else if (lead >= 0xF0 && lead <= 0xF4) { more = 3; c = lead & 0x07; least = 0x10000; }
    else return 0xFFFD; /* a continuation byte, C0, C1 or F5..FF */
    if (length - at - 1 < (size_t)more) return 0xFFFD;
    for (int k = 1; k <= more; k++) {
        unsigned next = s[at + k];
        if ((next & 0xC0) != 0x80) return 0xFFFD;
        c = c << 6 | (next & 0x3F);
    }
    if (c < least || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return 0xFFFD;
    *i = at + 1 + (size_t)more;
    return c;
}

static const r3_ui_glyph *lookup(const r3_ui_font *font, uint32_t c)
{
    int count = font->glyph_count;
    if (count <= 0) return NULL;
    uint32_t first = font->glyphs[0].codepoint;
    if (c >= first && c - first < (uint32_t)count && font->glyphs[c - first].codepoint == c)
        return &font->glyphs[c - first]; /* ASCII in the built-in fonts */
    int low = 0, high = count - 1;
    while (low <= high) {
        int middle = low + (high - low) / 2;
        uint32_t m = font->glyphs[middle].codepoint;
        if (m == c) return &font->glyphs[middle];
        if (m < c) low = middle + 1;
        else high = middle - 1;
    }
    return NULL;
}

/* the glyph of c, or of the fallback; NULL only if the font has neither */
static const r3_ui_glyph *glyph_of(const r3_ui_font *font, uint32_t c)
{
    const r3_ui_glyph *g = lookup(font, c);
    return g ? g : lookup(font, font->fallback);
}

/* ---- the R3DSR backend: what a command draws ---- */

/* An opaque rectangle, clipped to the buffer and the band; text does not move blend_phase. */
static void ink(r3_context *ctx, int64_t x, int64_t y, int64_t w, int64_t h, uint16_t color)
{
    int64_t top = ctx->band_begin > 0 ? ctx->band_begin : 0, bottom = ctx->band_end < ctx->height ? ctx->band_end : ctx->height;
    int64_t x0 = x < 0 ? 0 : x, x1 = x + w > ctx->width ? ctx->width : x + w;
    int64_t y0 = y < top ? top : y, y1 = y + h > bottom ? bottom : y + h;
    for (int64_t row = y0; row < y1; row++) {
        uint16_t *pixel = ctx->color + row * ctx->width + x0;
        for (int64_t column = x0; column < x1; column++) *pixel++ = color;
    }
}

static void draw_glyph(r3_context *ctx, const r3_ui_font *font, const r3_ui_glyph *g, int k, int64_t left, int64_t top, uint16_t color)
{
    int stride = (g->width + 7) / 8;
    const uint8_t *row = font->bitmap + g->bitmap;
    for (int r = 0; r < g->height; r++, row += stride) {
        int64_t y = top + (int64_t)r * k;
        if (y + k <= ctx->band_begin || y >= ctx->band_end) continue;
        for (int c = 0; c < g->width;) {
            if (!(row[c >> 3] & (0x80 >> (c & 7)))) { c++; continue; }
            int run = 1; /* runs of ink as one rectangle */
            while (c + run < g->width && (row[(c + run) >> 3] & (0x80 >> ((c + run) & 7)))) run++;
            ink(ctx, left + (int64_t)c * k, y, (int64_t)run * k, k, color);
            c += run;
        }
    }
}

/* One line of text, the pen starting at x and the line's top at y, stopping before a character would cross
   max_x. Positions are 64-bit so that text placed anywhere, however far off screen, cannot overflow. */
static void glyphs(r3_context *ctx, const r3_ui_font *font, int k, int64_t x, int64_t y, uint16_t color, const char *text, size_t length, int64_t max_x)
{
    if (!font || k <= 0) return;
    if (y + 384 * (int64_t)k <= ctx->band_begin || y - 128 * (int64_t)k >= ctx->band_end) return; /* any glyph's rows */
    size_t i = 0;
    while (i < length) {
        const r3_ui_glyph *g = glyph_of(font, r3_ui_utf8_next(text, length, &i));
        if (!g) continue;
        if (g->width && g->height) {
            int64_t left = x + (int64_t)g->x * k, right = left + (int64_t)g->width * k;
            if (right > max_x || left >= ctx->width) return;
            if (right > 0) draw_glyph(ctx, font, g, k, left, y + (int64_t)g->y * k, color);
        }
        x += (int64_t)g->advance * k;
    }
}

void r3_ui_render(r3_context *ctx, const r3_ui *ui)
{
    for (int i = 0; i < ui->command_count; i++) {
        const r3_ui_command *c = &ui->commands[i];
        if (c->type == R3_UI_RECT) r3_fill_rect(ctx, c->x, c->y, c->w, c->h, c->color, c->alpha);
        else if (c->type == R3_UI_GLYPHS) glyphs(ctx, c->font, c->scale, c->x, c->y, c->color, ui->text + c->text, c->length, c->w);
    }
}

/* ---- the core: commands, drawn at once or recorded ---- */

void r3_ui_record(r3_ui *ui, r3_ui_command *commands, int capacity, char *text, uint32_t text_capacity)
{
    ui->commands = commands;
    ui->command_capacity = commands && capacity > 0 ? capacity : 0;
    ui->text = commands ? text : NULL;
    ui->text_capacity = commands && text ? text_capacity : 0;
    ui->command_count = 0;
    ui->text_count = 0;
    ui->dropped_commands = 0;
}

static r3_ui_command *next_command(r3_ui *ui)
{
    if (ui->command_count >= ui->command_capacity) { ui->dropped_commands++; return NULL; }
    r3_ui_command *c = &ui->commands[ui->command_count++];
    memset(c, 0, sizeof *c);
    return c;
}

static void emit_rect(r3_ui *ui, int x, int y, int w, int h, uint16_t color, uint8_t alpha)
{
    if (!ui->commands) { r3_fill_rect(ui->ctx, x, y, w, h, color, alpha); return; }
    if (!alpha || w <= 0 || h <= 0) return; /* nothing r3_fill_rect would draw */
    r3_ui_command *c = next_command(ui);
    if (!c) return;
    c->type = R3_UI_RECT;
    c->x = x; c->y = y; c->w = w; c->h = h;
    c->color = color;
    c->alpha = alpha;
}

/* ---- setting text ---- */

typedef struct { const r3_ui_font *font; int k; } face;

static const r3_ui_font *font_or_default(const r3_ui_font *font) { return font ? font : &r3_ui_font_small; }

static face body_face(const r3_ui *ui) { face f = { font_or_default(ui->style.font), ui->scale }; return f; }

static face face_of(const r3_ui *ui, const r3_ui_text_style *ts)
{
    face f = { font_or_default(ts->font ? ts->font : ui->style.font), ts->scale > 0 ? ts->scale : ui->scale };
    if (f.k > 255) f.k = 255; /* what a command holds */
    return f;
}

/* Where the line that begins at `start` ends: at a newline, or with width > 0 before the first character that
   would cross it - after the last space, or inside the word if the line has no other place to break. *next is
   where the following line begins (spaces at a break are dropped), *extent the line's width to the right edge of
   its last ink. */
static size_t line_end(face f, const char *text, size_t length, size_t start, int64_t width, size_t *next, int64_t *extent)
{
    int64_t pen = 0, right = 0, right_at_space = 0;
    size_t space = start, i = start;
    while (i < length) {
        size_t after = i;
        uint32_t c = r3_ui_utf8_next(text, length, &after);
        if (c == '\n') { *next = after; *extent = right; return i; }
        if (c == ' ') { space = i; right_at_space = right; }
        const r3_ui_glyph *g = glyph_of(f.font, c);
        if (g && g->width) {
            int64_t edge = pen + (int64_t)(g->x + g->width) * f.k;
            if (width > 0 && edge > width && i > start) {
                if (space > start) {
                    size_t skip = space;
                    while (skip < length && text[skip] == ' ') skip++;
                    *next = skip;
                    *extent = right_at_space;
                    return space;
                }
                *next = i;
                *extent = right;
                return i;
            }
            if (edge > right) right = edge;
        }
        if (g) pen += (int64_t)g->advance * f.k;
        i = after;
    }
    *next = length;
    *extent = right;
    return length;
}

/* the widest line and the number of lines */
static int64_t measure(face f, const char *text, size_t length, int64_t width, int64_t *lines)
{
    int64_t widest = 0, count = 0;
    for (size_t start = 0, next; start < length; start = next, count++) {
        int64_t extent;
        line_end(f, text, length, start, width, &next, &extent);
        if (extent > widest) widest = extent;
    }
    if (lines) *lines = count;
    return widest;
}

static int clamp_int(int64_t v) { return v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : (int)v; }

/* One line with its edge: drawn at once, or recorded as commands that share one copy of the characters. */
static void put_line(r3_ui *ui, face f, int64_t x, int64_t y, uint16_t color, r3_ui_edge edge, uint16_t edge_color,
                     const char *text, size_t length, int64_t max_x)
{
    static const int8_t around[8][2] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
    static const int8_t shadow[1][2] = { { 1, 1 } };
    const int8_t (*offsets)[2] = edge == R3_UI_OUTLINE ? around : shadow;
    int edges = edge == R3_UI_OUTLINE ? 8 : edge == R3_UI_SHADOW ? 1 : 0;
    if (!length || x < -FAR_OFF || x > FAR_OFF || y < -FAR_OFF || y > FAR_OFF) return;
    int64_t k = f.k;
    if (!ui->commands) {
        for (int e = 0; e < edges; e++)
            glyphs(ui->ctx, f.font, f.k, x + offsets[e][0] * k, y + offsets[e][1] * k, edge_color, text, length,
                   max_x == NO_CLIP ? NO_CLIP : max_x + offsets[e][0] * k);
        glyphs(ui->ctx, f.font, f.k, x, y, color, text, length, max_x);
        return;
    }
    if (length > ui->text_capacity - ui->text_count) { ui->dropped_commands += edges + 1; return; }
    uint32_t at = ui->text_count;
    memcpy(ui->text + at, text, length);
    ui->text_count += (uint32_t)length;
    for (int e = 0; e <= edges; e++) {
        r3_ui_command *c = next_command(ui);
        if (!c) continue;
        int dx = e < edges ? offsets[e][0] : 0, dy = e < edges ? offsets[e][1] : 0;
        c->type = R3_UI_GLYPHS;
        c->scale = (uint8_t)f.k;
        c->font = f.font;
        c->x = clamp_int(x + dx * k);
        c->y = clamp_int(y + dy * k);
        c->w = clamp_int(max_x == NO_CLIP ? NO_CLIP : max_x + dx * k);
        c->color = e < edges ? edge_color : color;
        c->text = at;
        c->length = (uint32_t)length;
    }
}

/* Every line of the text, set as the style says. */
static void print_text(r3_ui *ui, int64_t x, int64_t y, const r3_ui_text_style *ts, const char *text, size_t length)
{
    face f = face_of(ui, ts);
    int64_t box = ts->width > 0 ? ts->width : 0, step = (int64_t)f.font->line_height * f.k;
    for (size_t start = 0, next; start < length; start = next, y += step) {
        int64_t extent;
        size_t end = line_end(f, text, length, start, box, &next, &extent);
        int64_t left = x;
        if (ts->align == R3_UI_CENTER) left += (box - extent) / 2;
        else if (ts->align == R3_UI_RIGHT) left += box - extent;
        put_line(ui, f, left, y, ts->color, ts->edge, ts->edge_color, text + start, end - start, NO_CLIP);
    }
}

/* A widget's text in the body font: one line, cut where a character would cross max_x. */
static void widget_text(r3_ui *ui, int64_t x, int64_t y, uint16_t color, const char *text, size_t length, int64_t max_x)
{
    put_line(ui, body_face(ui), x, y, color, R3_UI_PLAIN, 0, text, length, max_x);
}

/* vsnprintf, and a character cut in half at the end dropped */
static size_t format_text(char *out, const char *format, va_list args)
{
    int n = vsnprintf(out, R3_UI_FORMAT_BYTES, format, args);
    if (n < 0) { out[0] = 0; return 0; }
    size_t length = strlen(out);
    if ((size_t)n > length) { /* cut: back to the start of the last character */
        size_t lead = length;
        while (lead > 0 && length - lead < 4 && ((unsigned char)out[lead - 1] & 0xC0) == 0x80) lead--;
        if (lead > 0) {
            unsigned c = (unsigned char)out[lead - 1];
            size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
            if (length - (lead - 1) < need) length = lead - 1;
        }
        out[length] = 0;
    }
    return length;
}

void r3_ui_text(r3_ui *ui, int x, int y, uint16_t color, const char *format, ...)
{
    char text[R3_UI_FORMAT_BYTES];
    va_list args;
    va_start(args, format);
    size_t length = format_text(text, format, args);
    va_end(args);
    r3_ui_text_style ts;
    memset(&ts, 0, sizeof ts);
    ts.color = color;
    ts.edge = ui->style.text_shadow != color ? R3_UI_SHADOW : R3_UI_PLAIN;
    ts.edge_color = ui->style.text_shadow;
    print_text(ui, x, y, &ts, text, length);
}

void r3_ui_print(r3_ui *ui, int x, int y, const r3_ui_text_style *style, const char *format, ...)
{
    char text[R3_UI_FORMAT_BYTES];
    va_list args;
    va_start(args, format);
    size_t length = format_text(text, format, args);
    va_end(args);
    print_text(ui, x, y, style, text, length);
}

void r3_ui_text_size(const r3_ui *ui, const r3_ui_text_style *style, const char *text, int *width, int *height)
{
    face f = face_of(ui, style);
    int64_t lines;
    int64_t widest = measure(f, text, strlen(text), style->width > 0 ? style->width : 0, &lines);
    if (width) *width = clamp_int(widest);
    if (height) *height = clamp_int(lines * f.font->line_height * f.k);
}

/* the whole string, as r3_ui_text draws it: "##" hides a suffix only in widget labels */
int r3_ui_text_width(const r3_ui *ui, const char *text) { return clamp_int(measure(body_face(ui), text, strlen(text), 0, NULL)); }

int r3_ui_line_height(const r3_ui *ui) { return font_or_default(ui->style.font)->line_height * ui->scale; }

/* ---- frame and widgets ---- */

/* The visible part of a label: up to a "##" suffix. */
static size_t visible_length(const char *text)
{
    const char *hash = strstr(text, "##");
    return hash ? (size_t)(hash - text) : strlen(text);
}

static void outline(r3_ui *ui, int x, int y, int w, int h, uint16_t color)
{
    int k = ui->scale;
    emit_rect(ui, x, y, w, k, color, 255);
    emit_rect(ui, x, y + h - k, w, k, color, 255);
    emit_rect(ui, x, y + k, k, h - 2 * k, color, 255);
    emit_rect(ui, x + w - k, y + k, k, h - 2 * k, color, 255);
}

static uint32_t hash_label(uint32_t seed, const char *text)
{
    uint32_t h = seed ^ 2166136261u;
    for (; *text; text++) h = (h ^ (uint8_t)*text) * 16777619u;
    return h ? h : 1;
}

void r3_ui_begin(r3_ui *ui, const r3_ui_input *input)
{
    ui->input = *input;
    ui->command_count = 0; /* a recorded frame starts here */
    ui->text_count = 0;
    ui->dropped_commands = 0;
    ui->mouse_pressed = input->mouse_down && !ui->mouse_was_down;
    ui->mouse_released = !input->mouse_down && ui->mouse_was_down;
    ui->last_focus_count = ui->focus_count;
    ui->focus_count = 0;
    int count = ui->last_focus_count;
    if (count > 0) {
        if (input->down) { ui->focus = ui->focus < 0 ? 0 : (ui->focus + 1) % count; ui->navigating = 1; }
        if (input->up) { ui->focus = ui->focus <= 0 ? count - 1 : ui->focus - 1; ui->navigating = 1; }
        if (ui->focus >= count) ui->focus = count - 1;
    }
    if (input->left || input->right || input->activate) ui->navigating = 1;
}

void r3_ui_end(r3_ui *ui)
{
    if (ui->mouse_released) ui->held = 0;
    ui->mouse_was_down = ui->input.mouse_down;
    if (ui->in_panel) r3_ui_panel_end(ui);
}

typedef struct { int x, y, w, h, hovered, held, clicked, focused; } widget;

static int body_line(const r3_ui *ui) { return font_or_default(ui->style.font)->line_height; }

static int row_height(const r3_ui *ui) { return (body_line(ui) + 2 * ui->style.padding) * ui->scale; }

/* Takes the next row of the panel and works out what the mouse and the keys do to it. */
static widget place(r3_ui *ui, uint32_t id, int height, int focusable)
{
    widget w;
    memset(&w, 0, sizeof w);
    int pad = ui->style.padding * ui->scale;
    w.x = ui->panel_x + pad;
    w.y = ui->cursor_y;
    w.w = ui->panel_width - 2 * pad;
    w.h = height;
    ui->cursor_y += height + ui->style.spacing * ui->scale;
    if (!focusable) return w;
    int index = ui->focus_count++;
    w.focused = ui->focus == index;
    const r3_ui_input *in = &ui->input;
    w.hovered = in->mouse_x >= w.x && in->mouse_x < w.x + w.w && in->mouse_y >= w.y && in->mouse_y < w.y + w.h;
    if (w.hovered && ui->mouse_pressed) {
        ui->held = id;
        ui->focus = index;
        ui->navigating = 0;
        w.focused = 1;
    }
    w.held = ui->held == id;
    w.clicked = (w.held && ui->mouse_released && w.hovered) || (w.focused && in->activate);
    return w;
}

static void draw_focus(r3_ui *ui, const widget *w)
{
    if (w->focused && ui->navigating) outline(ui, w->x - ui->scale, w->y - ui->scale, w->w + 2 * ui->scale, w->h + 2 * ui->scale, ui->style.focus);
}

void r3_ui_panel_begin(r3_ui *ui, const char *title, int x, int y, int width, int height)
{
    if (ui->in_panel) r3_ui_panel_end(ui);
    ui->in_panel = 1;
    ui->panel_id = hash_label(0x50414E45u, title);
    ui->panel_x = x;
    ui->panel_y = y;
    ui->panel_width = width;
    if (height <= 0)
        for (int i = 0; i < R3_UI_MAX_PANELS; i++)
            if (ui->panel_heights[i].id == ui->panel_id) height = ui->panel_heights[i].height;
    const r3_ui_style *s = &ui->style;
    face title_face = { font_or_default(s->title_font), ui->scale };
    int k = ui->scale, title_height = (title_face.font->line_height + 2 * s->padding) * k;
    if (height > 0) {
        emit_rect(ui, x, y, width, height, s->panel, s->panel_alpha);
        outline(ui, x, y, width, height, s->border);
    }
    emit_rect(ui, x, y, width, title_height, s->title, 255);
    put_line(ui, title_face, x + s->padding * 2 * k, y + s->padding * k, s->title_text, R3_UI_PLAIN, 0, title,
             visible_length(title), x + width - s->padding * k);
    ui->cursor_y = y + title_height + s->spacing * 2 * k;
}

void r3_ui_panel_end(r3_ui *ui)
{
    if (!ui->in_panel) return;
    ui->in_panel = 0;
    int height = ui->cursor_y - ui->panel_y + ui->style.spacing * ui->scale;
    int slot = -1;
    for (int i = 0; i < R3_UI_MAX_PANELS && slot < 0; i++)
        if (ui->panel_heights[i].id == ui->panel_id) slot = i;
    for (int i = 0; i < R3_UI_MAX_PANELS && slot < 0; i++)
        if (ui->panel_heights[i].id == 0) slot = i;
    if (slot < 0) slot = (int)(ui->panel_id % R3_UI_MAX_PANELS); /* table full: take a slot */
    ui->panel_heights[slot].id = ui->panel_id;
    ui->panel_heights[slot].height = height;
}

void r3_ui_label(r3_ui *ui, const char *format, ...)
{
    char text[R3_UI_FORMAT_BYTES];
    va_list args;
    va_start(args, format);
    size_t length = format_text(text, format, args);
    va_end(args);
    widget w = place(ui, 0, body_line(ui) * ui->scale, 0);
    widget_text(ui, w.x, w.y, ui->style.text, text, length, w.x + w.w);
}

int r3_ui_button(r3_ui *ui, const char *label)
{
    widget w = place(ui, hash_label(ui->panel_id, label), row_height(ui), 1);
    const r3_ui_style *s = &ui->style;
    uint16_t fill = w.held && w.hovered ? s->widget_held : (w.hovered || w.focused) ? s->widget_hot : s->widget;
    emit_rect(ui, w.x, w.y, w.w, w.h, fill, 255);
    size_t length = visible_length(label);
    int text_width = clamp_int(measure(body_face(ui), label, length, 0, NULL));
    int tx = w.x + (w.w - text_width) / 2;
    if (tx < w.x + s->padding * ui->scale) tx = w.x + s->padding * ui->scale;
    widget_text(ui, tx, w.y + s->padding * ui->scale, s->text, label, length, w.x + w.w);
    draw_focus(ui, &w);
    return w.clicked;
}

int r3_ui_checkbox(r3_ui *ui, const char *label, int *value)
{
    widget w = place(ui, hash_label(ui->panel_id, label), row_height(ui), 1);
    const r3_ui_style *s = &ui->style;
    int k = ui->scale, before = *value != 0;
    if (w.clicked) *value = !before;
    if (w.focused && ui->input.left) *value = 0;
    if (w.focused && ui->input.right) *value = 1;
    int box = w.h;
    emit_rect(ui, w.x, w.y, box, box, (w.hovered || w.focused) ? s->widget_hot : s->widget, 255);
    if (*value) emit_rect(ui, w.x + 3 * k, w.y + 3 * k, box - 6 * k, box - 6 * k, s->accent, 255);
    widget_text(ui, w.x + box + 2 * s->padding * k, w.y + s->padding * k, s->text, label, visible_length(label), w.x + w.w);
    draw_focus(ui, &w);
    return (*value != 0) != before;
}

int r3_ui_slider(r3_ui *ui, const char *label, float *value, float min, float max)
{
    widget w = place(ui, hash_label(ui->panel_id, label), row_height(ui), 1);
    const r3_ui_style *s = &ui->style;
    float before = *value, range = max - min;
    if (w.held && ui->input.mouse_down && w.w > 1) {
        float t = (float)(ui->input.mouse_x - w.x) / (float)(w.w - 1);
        *value = min + (t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t) * range;
    }
    if (w.focused && ui->input.left) *value -= range * 0.05f;
    if (w.focused && ui->input.right) *value += range * 0.05f;
    if (min <= max) *value = *value < min ? min : *value > max ? max : *value;
    float t = range != 0.0f ? (*value - min) / range : 0.0f;
    emit_rect(ui, w.x, w.y, w.w, w.h, (w.hovered || w.focused) ? s->widget_hot : s->widget, 255);
    emit_rect(ui, w.x, w.y, (int)((float)w.w * (t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t) + 0.5f), w.h, s->accent, 160);
    char text[R3_UI_FORMAT_BYTES];
    int n = snprintf(text, sizeof text, "%.*s: %.2f", (int)visible_length(label), label, (double)*value);
    size_t length = n < 0 ? 0 : strlen(text);
    widget_text(ui, w.x + s->padding * 2 * ui->scale, w.y + s->padding * ui->scale, s->text, text, length, w.x + w.w);
    draw_focus(ui, &w);
    return *value != before;
}

void r3_ui_progress(r3_ui *ui, float fraction)
{
    widget w = place(ui, 0, (body_line(ui) / 2 + 2) * ui->scale, 0);
    float t = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
    if (!(fraction == fraction)) t = 0.0f; /* NaN */
    emit_rect(ui, w.x, w.y, w.w, w.h, ui->style.widget, 255);
    emit_rect(ui, w.x, w.y, (int)((float)w.w * t + 0.5f), w.h, ui->style.accent, 255);
}

void r3_ui_separator(r3_ui *ui)
{
    widget w = place(ui, 0, ui->scale, 0);
    emit_rect(ui, w.x, w.y, w.w, w.h, ui->style.border, 255);
}
