// The settings cog that opens a plugin's settings menu (plugin-only
// options), drawn under the title strip at the panel's right edge.

#pragma once

#include "NanoVG.hpp"

#include <math.h>

// The settings cog (r about 4.2), darker while hovered.
static inline void mb_cog_draw(DGL::NanoVG* vg, float x, float y, float r, bool hover,
                               DGL::Color background)
{
    vg->save();
    vg->translate(x, y);
    vg->beginPath();
    for (int i = 0; i < 8; ++i) {
        vg->save();
        vg->rotate(i * (float)M_PI / 4.0f);
        vg->rect(-0.9f, -r, 1.8f, 1.6f);
        vg->restore();
    }
    vg->circle(0, 0, r - 1.0f);
    vg->fillColor(hover ? DGL::Color(35, 31, 32) : DGL::Color(120, 120, 118));
    vg->fill();
    vg->beginPath();
    vg->circle(0, 0, 1.3f);
    vg->fillColor(background);
    vg->fill();
    vg->restore();
}

static inline bool mb_cog_hit(float x, float y, float r, float px, float py)
{
    const float dx = px - x, dy = py - y;
    return dx * dx + dy * dy <= (r + 1.5f) * (r + 1.5f);
}
