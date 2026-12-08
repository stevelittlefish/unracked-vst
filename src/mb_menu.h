// Right-click menu for plugin panels, drawn with NanoVG.
//
// A plain struct: the panel fills it, opens it at the mouse, draws it
// last, and passes mouse events to it while it is open. Coordinates are
// in whatever units the panel draws in (its own transform applies).

#pragma once

#include "NanoVG.hpp"

#include <math.h>
#include <string.h>

#include <algorithm>

enum { MB_MENU_MAX = 32 };

struct mb_menu {
    const char* items[MB_MENU_MAX];   // NULL is a separator
    float values[MB_MENU_MAX];        // what each item sets, for the caller
    int count;
    int checked;                      // item drawn with a tick, or -1
    bool ticked[MB_MENU_MAX];         // more items with a tick
    int tag;                          // what the menu is for, for the caller
    bool open;
    int hover;
    float x, y, w;                    // top-left and width
    float font_size;
    unsigned press_ms;                // time of the last press while closed
    unsigned opened_ms;               // time of the press that opened it
};

static const float MB_MENU_ROW = 1.7f;       // row height, in font sizes
static const float MB_MENU_SEP = 0.7f;       // separator height, in font sizes

static inline void mb_menu_clear(mb_menu* m, int tag)
{
    const unsigned press_ms = m->press_ms;
    memset(m, 0, sizeof(*m));
    m->press_ms = press_ms;
    m->checked = -1;
    m->hover = -1;
    m->tag = tag;
}

static inline void mb_menu_add(mb_menu* m, const char* item, float value)
{
    if (m->count < MB_MENU_MAX) {
        m->items[m->count] = item;
        m->values[m->count] = value;
        ++m->count;
    }
}

static inline float mb_menu_row_h(const mb_menu* m, int i)
{
    return m->font_size * (m->items[i] ? MB_MENU_ROW : MB_MENU_SEP);
}

static inline float mb_menu_height(const mb_menu* m)
{
    float h = m->font_size * 0.4f;
    for (int i = 0; i < m->count; ++i)
        h += mb_menu_row_h(m, i);
    return h;
}

// Opens at (x, y), sized to its items, kept inside 0..area_w, 0..area_h.
static inline void mb_menu_open(mb_menu* m, DGL::NanoVG* vg, float x, float y,
                                float area_w, float area_h, float font_size)
{
    m->font_size = font_size;
    vg->fontSize(font_size);
    float w = 0.0f;
    for (int i = 0; i < m->count; ++i) {
        if (!m->items[i])
            continue;
        DGL::Rectangle<float> b;
        vg->textBounds(0, 0, m->items[i], NULL, b);
        if (b.getWidth() > w)
            w = b.getWidth();
    }
    m->w = w + font_size * 3.0f;
    const float h = mb_menu_height(m);
    m->x = x + m->w > area_w ? area_w - m->w : x;
    m->y = y + h > area_h ? area_h - h : y;
    if (m->x < 0.0f) m->x = 0.0f;
    if (m->y < 0.0f) m->y = 0.0f;
    m->hover = -1;
    m->open = true;
    m->opened_ms = m->press_ms;
}

// Call first thing in the panel's onMouse, with every event: notes the
// time of each press while the menu is closed, so a menu knows which
// press opened it.
static inline void mb_menu_note_event(mb_menu* m, bool press, unsigned time_ms)
{
    if (press && !m->open)
        m->press_ms = time_ms;
}

// True for a press that comes too soon after the one that opened the menu
// to be a real click: drop it and keep the menu open. In Reaper on macOS
// menus closed as soon as they opened and chose the item under the mouse,
// as if a second press came with the right-click that opened them (cause
// not pinned down; this guards against it whatever sends it).
// Hosts without timestamps (always 0) are never filtered.
static inline bool mb_menu_too_soon(const mb_menu* m, unsigned time_ms)
{
    return time_ms != 0 && time_ms - m->opened_ms < 250u;
}

// The item at (px, py), or -1 (separators and outside).
static inline int mb_menu_item_at(const mb_menu* m, float px, float py)
{
    if (px < m->x || px > m->x + m->w)
        return -1;
    float y = m->y + m->font_size * 0.2f;
    for (int i = 0; i < m->count; ++i) {
        const float h = mb_menu_row_h(m, i);
        if (py >= y && py < y + h)
            return m->items[i] ? i : -1;
        y += h;
    }
    return -1;
}

static inline bool mb_menu_contains(const mb_menu* m, float px, float py)
{
    return px >= m->x && px <= m->x + m->w &&
           py >= m->y && py <= m->y + mb_menu_height(m);
}

// Draw in pixels, not through the panel's transform: everything lands on
// whole pixels, so the text is as sharp as the host window allows.
// `scale` is pixels per panel unit; call it with the panel transform off.
static inline void mb_menu_draw(const mb_menu* m, DGL::NanoVG* vg, float scale)
{
    using DGL::Color;
    if (!m->open)
        return;
    const float fs = m->font_size;
    const float x = roundf(m->x * scale);
    const float top = roundf(m->y * scale);
    const float w = roundf(m->w * scale);
    const float h = roundf(mb_menu_height(m) * scale);
    const float f = roundf(fs * scale);     // font size, pixels

    vg->beginPath();
    vg->roundedRect(x + roundf(fs * 0.15f * scale), top + roundf(fs * 0.3f * scale), w, h, f * 0.3f);
    vg->fillColor(Color(0, 0, 0, 70));
    vg->fill();
    vg->beginPath();
    vg->roundedRect(x, top, w, h, f * 0.3f);
    vg->fillColor(Color(35, 31, 32, 245));
    vg->fill();

    vg->fontSize(f);
    vg->textAlign(DGL::NanoVG::ALIGN_LEFT | DGL::NanoVG::ALIGN_BASELINE);
    float y = m->y + fs * 0.2f;             // panel units, so rows match hit testing
    for (int i = 0; i < m->count; ++i) {
        const float rh = mb_menu_row_h(m, i);
        const float r0 = roundf(y * scale), r1 = roundf((y + rh) * scale);
        const float mid = roundf((r0 + r1) * 0.5f);
        if (!m->items[i]) {
            vg->beginPath();
            vg->rect(x + roundf(f * 0.5f), mid, w - 2.0f * roundf(f * 0.5f), 1.0f);
            vg->fillColor(Color(90, 88, 88));
            vg->fill();
        } else {
            if (i == m->hover) {
                vg->beginPath();
                vg->rect(x, r0, w, r1 - r0);
                vg->fillColor(Color(80, 78, 80));
                vg->fill();
            }
            vg->fillColor(Color(242, 242, 242));
            if (i == m->checked || m->ticked[i]) {
                const float cx = x + roundf(f * 0.9f), cy = mid;
                vg->beginPath();
                vg->moveTo(cx - f * 0.3f, cy);
                vg->lineTo(cx - f * 0.05f, cy + f * 0.25f);
                vg->lineTo(cx + f * 0.35f, cy - f * 0.3f);
                vg->strokeColor(Color(242, 242, 242));
                vg->strokeWidth(std::max(1.0f, roundf(f * 0.12f)));
                vg->stroke();
            }
            // Baseline about a third of the font below the row's middle.
            vg->text(x + roundf(f * 1.8f), mid + roundf(f * 0.35f), m->items[i], NULL);
        }
        y += rh;
    }
}
