// A panel screw head (silver, Phillips), drawn with NanoVG, for the
// mounting holes of plugin panels.

#pragma once

#include "NanoVG.hpp"

#include <math.h>

// A pan-head screw at (x, y), radius r, its cross turned by angle
// (radians), lit from the top left.
static inline void mb_screw_draw(DGL::NanoVG* vg, float x, float y, float r, float angle)
{
    // Shadow on the panel.
    vg->beginPath();
    vg->circle(x + 0.35f, y + 0.6f, r + 0.2f);
    vg->fillColor(DGL::Color(0, 0, 0, 0.25f));
    vg->fill();

    // Head: brushed metal, lit from the top left.
    vg->beginPath();
    vg->circle(x, y, r);
    vg->fillPaint(vg->linearGradient(x - r, y - r, x + r, y + r,
                                     DGL::Color(236, 236, 234), DGL::Color(128, 128, 130)));
    vg->fill();
    vg->beginPath();
    vg->circle(x, y, r * 0.82f);
    vg->fillPaint(vg->radialGradient(x - r * 0.3f, y - r * 0.3f, r * 0.1f, r * 0.9f,
                                     DGL::Color(226, 226, 224), DGL::Color(162, 162, 164)));
    vg->fill();
    vg->beginPath();
    vg->circle(x, y, r);
    vg->strokeColor(DGL::Color(96, 96, 98));
    vg->strokeWidth(0.3f);
    vg->stroke();

    // Phillips cross: a dark recess with a lit lower-right edge.
    vg->save();
    vg->translate(x, y);
    vg->rotate(angle);
    const float l = r * 0.6f, w = r * 0.34f;
    for (int pass = 0; pass < 2; ++pass) {
        const float o = pass ? 0.0f : 0.22f;
        vg->beginPath();
        vg->rect(-l + o, -w * 0.5f + o, 2.0f * l, w);
        vg->rect(-w * 0.5f + o, -l + o, w, 2.0f * l);
        // The cone in the middle, wider than the slots.
        vg->circle(o, o, w * 0.9f);
        vg->fillColor(pass ? DGL::Color(52, 52, 54) : DGL::Color(250, 250, 248, 0.7f));
        vg->fill();
    }
    vg->restore();
}

// Turns for the four screws of a panel, so they don't all sit square.
static const float mb_screw_angles[4] = { 0.35f, 1.1f, 0.8f, 0.15f };

// The screw heads' radius, in panel points (a little over the M3 hole).
static const float MB_SCREW_R = 4.2f;
