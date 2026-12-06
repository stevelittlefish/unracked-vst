// The panels' hover hint: a dark rounded box centred across the panel,
// one line on the footer rule, wrapping onto more lines (up to
// MB_HINT_MAX_ROWS) when the text is wider than the panel.
//
// Coordinates are in whatever units the panel draws in (its own
// transform applies).

#pragma once

#include "NanoVG.hpp"

#include <algorithm>

enum { MB_HINT_MAX_ROWS = 3 };

// y: centre of the first line. grow_up: extra lines go above it (keep
// the hint off controls below the rule) instead of below.
static inline void mb_draw_hint(DGL_NAMESPACE::NanoVG& vg, const char* hint,
                                float panel_w, float y, float font_size, bool grow_up)
{
    const float pad = 4.0f;                 // left and right of the text
    const float row_h = font_size * 1.2f;
    const float max_text_w = panel_w - 4.0f - 2.0f * pad;

    vg.fontSize(font_size);
    vg.textAlign(DGL_NAMESPACE::NanoVG::ALIGN_CENTER | DGL_NAMESPACE::NanoVG::ALIGN_MIDDLE);
    DGL_NAMESPACE::NanoVG::TextRow rows[MB_HINT_MAX_ROWS];
    const int n = vg.textBreakLines(hint, nullptr, max_text_w, rows[0], MB_HINT_MAX_ROWS);
    if (n <= 0)
        return;

    float text_w = 0.0f;
    for (int i = 0; i < n; ++i)
        text_w = std::max(text_w, rows[i].width);
    const float w = std::min(text_w + 2.0f * pad, panel_w - 4.0f);
    const float h = 8.0f + (n - 1) * row_h;
    const float x = (panel_w - w) * 0.5f;
    const float top = grow_up ? y + 4.0f - h : y - 4.0f;

    vg.beginPath();
    vg.roundedRect(x, top, w, h, 2.0f);
    vg.fillColor(DGL_NAMESPACE::Color(35, 31, 32, 230));
    vg.fill();
    vg.fillColor(DGL_NAMESPACE::Color(245, 245, 245));
    for (int i = 0; i < n; ++i)
        vg.text(x + w * 0.5f, top + 4.1f + i * row_h, rows[i].start, rows[i].end);
}
