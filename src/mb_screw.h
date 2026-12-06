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

// The four screws as toys: they turn when dragged (up/down) or
// scrolled, and do nothing else. Panel-only state, not saved.
struct mb_screws {
    float x[4], y[4];       // where they were last drawn
    float angle[4];
    int dragging;           // -1, or the screw being turned
    float drag_y, drag_angle;
};

static inline void mb_screws_init(mb_screws* s)
{
    for (int i = 0; i < 4; ++i) {
        s->x[i] = s->y[i] = -100.0f;
        s->angle[i] = mb_screw_angles[i];
    }
    s->dragging = -1;
}

static inline void mb_screws_draw(mb_screws* s, DGL::NanoVG* vg, const float holes[4][2])
{
    for (int i = 0; i < 4; ++i) {
        s->x[i] = holes[i][0];
        s->y[i] = holes[i][1];
        mb_screw_draw(vg, s->x[i], s->y[i], MB_SCREW_R, s->angle[i]);
    }
}

static inline int mb_screws_hit(const mb_screws* s, float px, float py)
{
    for (int i = 0; i < 4; ++i) {
        const float dx = px - s->x[i], dy = py - s->y[i];
        if (dx * dx + dy * dy <= (MB_SCREW_R + 1.0f) * (MB_SCREW_R + 1.0f))
            return i;
    }
    return -1;
}

// A mouse event (panel points). True if the screws took it: the panel
// repaints and returns true.
static inline bool mb_screws_mouse(mb_screws* s, bool press, bool left, float px, float py)
{
    if (!press) {
        if (s->dragging < 0)
            return false;
        s->dragging = -1;
        return true;
    }
    if (!left)
        return false;
    const int i = mb_screws_hit(s, px, py);
    if (i < 0)
        return false;
    s->dragging = i;
    s->drag_y = py;
    s->drag_angle = s->angle[i];
    return true;
}

// A drag (panel points): up turns clockwise, as a knob.
static inline bool mb_screws_motion(mb_screws* s, float py)
{
    if (s->dragging < 0)
        return false;
    s->angle[s->dragging] = s->drag_angle + (s->drag_y - py) * 0.08f;
    return true;
}

static inline bool mb_screws_scroll(mb_screws* s, float px, float py, float delta)
{
    const int i = mb_screws_hit(s, px, py);
    if (i < 0)
        return false;
    s->angle[i] += delta * 0.3f;
    return true;
}
