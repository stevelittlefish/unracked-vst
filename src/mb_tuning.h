// Tuning marks for plugin panels: arcs and faint wedges around a knob
// showing where it sounds in tune, and the settings cog that hides them.
//
// Zones are knob positions (0..1). The panel picks the zones for the
// current model and calls mb_tuning_draw after its markings, before its
// controls (so the knob covers the wedges' inner ends).

#pragma once

#include "NanoVG.hpp"

#include <math.h>

enum { MB_ZONE_TUNE, MB_ZONE_OCTAVE };

struct mb_zone {
    float lo, hi;           // knob positions
    int kind;               // MB_ZONE_TUNE: in tune; MB_ZONE_OCTAVE: in tune, octaves away
    const char* label;      // drawn outside the arc, or NULL
};

#define MB_ZONE_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

// The stiffness zones of Mutable's modal resonator (Rings' Structure,
// Elements' Geometry: the same lut_stiffness and partial stretching).
// No stiffness from 0.250 to 0.297, within 5 cents from 0.245 to 0.32;
// higher up the stretched partials land on harmonics again: 1, 3, 6, 10
// at 0.812; 1, 4, 9, 16 at about 0.90..0.93 (the 4th, two octaves up, is
// the loudest in Rings when bright); 1, 5, 12, 22 at 0.9715.
static const mb_zone mb_zones_modal[] = {
    { 0.245f, 0.32f, MB_ZONE_TUNE, NULL },
    { 0.809f, 0.814f, MB_ZONE_TUNE, NULL },
    { 0.900f, 0.928f, MB_ZONE_OCTAVE, "+2 oct" },
    { 0.969f, 0.973f, MB_ZONE_TUNE, NULL },
};
// The same, with the 1, 4, 9, 16 island as plain in tune (Elements: its
// upper partials are too quiet for the two octaves to be heard).
static const mb_zone mb_zones_modal_plain[] = {
    { 0.245f, 0.32f, MB_ZONE_TUNE, NULL },
    { 0.809f, 0.814f, MB_ZONE_TUNE, NULL },
    { 0.900f, 0.928f, MB_ZONE_TUNE, NULL },
    { 0.969f, 0.973f, MB_ZONE_TUNE, NULL },
};
// Mutable's dispersive string (Rings and Elements): no dispersion from
// 0.24 to 0.26; below, the curved bridge drifts a few cents sharp;
// above, the allpass sharpens quickly (+4 cents at 0.27, +25 at 0.30).
static const mb_zone mb_zones_string[] = {
    { 0.18f, 0.27f, MB_ZONE_TUNE, NULL },
};
static const mb_zone mb_zones_all[] = {
    { 0.0f, 1.0f, MB_ZONE_TUNE, NULL },
};

// Draws the zones around a knob at (cx, cy): a wedge from r_in to r_out
// and an arc at r_out. angle_range: the knob's travel each side of noon,
// in radians.
static inline void mb_tuning_draw(DGL::NanoVG* vg, float cx, float cy, float r_in, float r_out,
                                  float angle_range, const mb_zone* z, int n,
                                  bool show_tune, bool show_octave)
{
    const float min_arc = 0.012f;   // keep narrow zones visible
    for (int i = 0; i < n; ++i) {
        const bool oct = z[i].kind == MB_ZONE_OCTAVE;
        if (oct ? !show_octave : !show_tune)
            continue;
        float lo = z[i].lo, hi = z[i].hi;
        if (hi - lo < min_arc) {
            const float m = 0.5f * (lo + hi);
            lo = m - 0.5f * min_arc;
            hi = m + 0.5f * min_arc;
        }
        const float a0 = (2.0f * lo - 1.0f) * angle_range - (float)M_PI * 0.5f;
        const float a1 = (2.0f * hi - 1.0f) * angle_range - (float)M_PI * 0.5f;
        const int r = 40, g = oct ? 120 : 175, b = oct ? 230 : 70;

        vg->beginPath();
        vg->arc(cx, cy, r_out, a0, a1, DGL::NanoVG::CW);
        vg->arc(cx, cy, r_in, a1, a0, DGL::NanoVG::CCW);
        vg->closePath();
        vg->fillColor(DGL::Color(r, g, b, 0.22f));   // alpha is 0..1
        vg->fill();

        vg->beginPath();
        vg->arc(cx, cy, r_out, a0, a1, DGL::NanoVG::CW);
        vg->strokeColor(DGL::Color(r, g, b));
        vg->strokeWidth(0.8f);
        vg->lineCap(DGL::NanoVG::ROUND);
        vg->stroke();
        vg->lineCap(DGL::NanoVG::BUTT);

        if (z[i].label) {
            const float am = 0.5f * (a0 + a1);
            vg->fillColor(DGL::Color(r, g, b));
            vg->fontSize(3.6f);
            vg->textAlign(DGL::NanoVG::ALIGN_CENTER | DGL::NanoVG::ALIGN_MIDDLE);
            vg->text(cx + cosf(am) * (r_out + 5.0f), cy + sinf(am) * (r_out + 5.0f), z[i].label, NULL);
        }
    }
}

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
