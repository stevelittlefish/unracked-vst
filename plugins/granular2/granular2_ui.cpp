// Granular 2 panel.
//
// Laid out like the Beads front panel: every control sits at the position
// of its hole in Mutable's panel drawing (beads/hardware_design/panel),
// in points from the panel's top-left corner. The drawing is ours, made
// to look like the module (black-skirted knobs with white caps, lit white
// buttons, silver jacks); none of Mutable's artwork or names are used.
//
// Everything is drawn in panel points and scaled to the window, so the
// panel can be resized freely.

#include "DistrhoUI.hpp"

#include "granular2_params.h"
#include "fish_logo_png.h"
#include "font_bold_ttf.h"
#include "font_regular_ttf.h"
#include "mb_hint.h"
#include "mb_screw.h"
#include "mb_menu.h"
#include "mb_cog.h"
#include "mb_midi_mode.h"
#include "stmlib/dsp/dsp.h"          // SmoothStep, which grain_envelope.h uses
#include "beads/dsp/grain_envelope.h"

#include <math.h>
#include <chrono>
#include <stdio.h>

START_NAMESPACE_DISTRHO

// ---------------------------------------------------------------------------
// Panel geometry (points), from the hardware panel drawing.

static const float G2_PANEL_W = 200.69f;
static const float G2_PANEL_H = 364.25f;
static const float G2_UI_SCALE = 2.3f;      // default pixels per point

enum g2_kind {
    G2_KNOB_LARGE,      // Density, Time, Pitch
    G2_KNOB_MEDIUM,     // Size, Shape
    G2_KNOB_SMALL,      // attenurandomizers and the mix knobs
    G2_BUTTON_LIT,      // Freeze, Seed: white, lit from inside
    G2_BUTTON_BLACK,    // quality, assign
    G2_JACK,
    G2_LED,
    G2_VALUE_BOX,       // plugin-only setting under the jacks, shows its value
    G2_LIT_LABEL,       // a word that lights up when its switch is on
};

enum g2_action {
    G2_ACT_NONE,
    G2_ACT_PARAM,       // knob for a parameter
    G2_ACT_FREEZE,      // toggles Freeze
    G2_ACT_SEED,        // press = grain(s); right click = latch
    G2_ACT_QUALITY,     // steps through the quality modes
    G2_ACT_TOGGLE,      // flips a boolean parameter
    G2_ACT_ASSIGN,      // steps the assignable CV's destination
};

struct g2_control {
    g2_kind kind;
    g2_action action;
    int param;          // for G2_ACT_PARAM
    float x, y;         // centre
    float r;            // drawn radius
    const char* hint;
    const char* hint_osc;   // in oscillator mode, when different (else NULL)
};

// The assign LEDs' "param": this plus the destination they show.
static const int G2_ASSIGN_LED = 1000;

static const g2_control g2_controls[] = {
    // Buttons
    { G2_BUTTON_LIT,   G2_ACT_FREEZE,  G2_FREEZE, 24.74f,  50.21f, 11.4f, "Freeze: stop recording, grains play the frozen buffer", "Freeze: hold the sounding grains; no new ones start" },
    { G2_BUTTON_LIT,   G2_ACT_SEED,    G2_SEED,  175.65f,  50.21f, 11.4f, "Seed: press for grains; right click to latch (grains flow at the Density rate)", NULL },
    { G2_BUTTON_BLACK, G2_ACT_QUALITY, G2_QUALITY,100.18f, 127.44f, 7.2f, "Quality: digital, vintage digital, clean tape, dirty tape", "Quality: the oscillator's bit depth" },
    { G2_BUTTON_BLACK, G2_ACT_ASSIGN,  G2_ASSIGN, 19.22f, 217.25f,  7.2f, "Assign: what the assignable CV drives", NULL },

    // Big knobs
    { G2_KNOB_LARGE,  G2_ACT_PARAM, G2_DENSITY, 100.18f,  68.17f, 26.0f, "Density: left of noon, regular grains; right, random; noon, none", "Density: left of noon, regular grains; right, random; noon, no grains (only the plain oscillator)" },
    { G2_KNOB_LARGE,  G2_ACT_PARAM, G2_TIME,     32.80f, 108.62f, 24.5f, "Time: how far back in the recording grains start", "Time: position in the wavetable" },
    { G2_KNOB_LARGE,  G2_ACT_PARAM, G2_PITCH,   167.59f, 108.62f, 24.5f, "Pitch: transposition of the grains, -24 to +24 semitones", "Pitch: oscillator pitch, -24 to +24 semitones, added to the MIDI note" },
    { G2_KNOB_MEDIUM, G2_ACT_PARAM, G2_SIZE,     68.72f, 171.43f, 19.5f, "Size: grain length; fully right is the delay mode", "Size: grain length" },
    { G2_KNOB_MEDIUM, G2_ACT_PARAM, G2_SHAPE,   131.67f, 171.43f, 19.5f, "Shape: grain envelope", NULL },

    // Attenurandomizers: right adds CV, left adds random modulation
    { G2_KNOB_SMALL, G2_ACT_PARAM, G2_TIME_AMOUNT,   51.61f, 228.00f, 9.6f, "Time amount: left, random; right, CV depth (random walk if the jack is unplugged)", "Time amount: left, random wavetable position; right, CV depth (random walk if the jack is unplugged)" },
    { G2_KNOB_SMALL, G2_ACT_PARAM, G2_SIZE_AMOUNT,   84.00f, 228.00f, 9.6f, "Size amount: left, random; right, CV depth (random walk if the jack is unplugged)", NULL },
    { G2_KNOB_SMALL, G2_ACT_PARAM, G2_SHAPE_AMOUNT, 116.39f, 228.00f, 9.6f, "Shape amount: left, random; right, CV depth (random walk if the jack is unplugged)", NULL },
    { G2_KNOB_SMALL, G2_ACT_PARAM, G2_PITCH_AMOUNT, 148.78f, 228.00f, 9.6f, "Pitch amount: left, random; right, CV depth (random walk if the jack is unplugged)", NULL },

    // Mix knobs, in their coloured pills
    { G2_KNOB_SMALL, G2_ACT_PARAM, G2_FEEDBACK,  19.22f, 171.43f, 9.6f, "Feedback", "Wavetable bank (12 banks)" },
    { G2_KNOB_SMALL, G2_ACT_PARAM, G2_REVERB,   181.17f, 171.43f, 9.6f, "Reverb", NULL },
    { G2_KNOB_SMALL, G2_ACT_PARAM, G2_DRY_WET,  181.17f, 217.25f, 9.6f, "Dry/wet", "Dry/wet: plain oscillator to grains of it" },

    // LEDs
    { G2_LED, G2_ACT_NONE, -1,  82.16f, 127.44f, 3.6f, "Quality", NULL },
    { G2_LED, G2_ACT_NONE, G2_ASSIGN_LED + 0,  19.22f, 197.45f, 3.6f, "Assigned to feedback", NULL },
    { G2_LED, G2_ACT_NONE, G2_ASSIGN_LED + 2, 181.17f, 197.45f, 3.6f, "Assigned to reverb", NULL },
    { G2_LED, G2_ACT_NONE, G2_ASSIGN_LED + 1, 181.17f, 243.28f, 3.6f, "Assigned to dry/wet", NULL },
    { G2_LED, G2_ACT_NONE, -1, 35.49f, 296.32f, 3.6f, "Input level", "Input level: not used by the oscillator" },

    // Time Sync, beside the TIME label (not on the hardware).
    { G2_LIT_LABEL, G2_ACT_TOGGLE, G2_TIME_SYNC, 13.0f, 144.5f, 8.0f, "Sync: Time steps through note values at the host's tempo; in the delay mode, the host clocks the delay (Density picks note values)", "Sync: not used by the oscillator" },

    // Plugin-only settings, in the strip under the jacks.
    { G2_VALUE_BOX, G2_ACT_PARAM, G2_INPUT_GAIN, 57.0f, 333.5f, 9.0f, "Input gain: drag, scroll or right click", "Input gain: not used by the oscillator" },

    // Jacks. Each input (but audio) is a voltage, -5..+5 V, dragged like
    // a knob; 0 V is unplugged. The audio jacks show the track's I/O.
    { G2_JACK, G2_ACT_PARAM, G2_ASSIGN_CV,   19.22f, 272.98f, 10.6f, "Assignable CV", NULL },
    { G2_JACK, G2_ACT_PARAM, G2_TIME_CV,     51.61f, 272.98f, 10.6f, "Time CV", NULL },
    { G2_JACK, G2_ACT_PARAM, G2_SIZE_CV,     84.00f, 272.98f, 10.6f, "Size CV", NULL },
    { G2_JACK, G2_ACT_PARAM, G2_SHAPE_CV,   116.39f, 272.98f, 10.6f, "Shape CV", NULL },
    { G2_JACK, G2_ACT_PARAM, G2_PITCH_CV,   148.78f, 272.98f, 10.6f, "Pitch CV, 1 V/oct", "Pitch CV, 1 V/oct, added to the MIDI note" },
    { G2_JACK, G2_ACT_PARAM, G2_DENSITY_CV, 181.17f, 272.98f, 10.6f, "Density CV", NULL },
    // Plugin-only MIDI switches, under the jacks they stand in for.
    { G2_LIT_LABEL, G2_ACT_TOGGLE, G2_MIDI_PITCH, 148.78f, 287.6f, 6.0f, "MIDI Pitch: notes transpose the grains (C4 = none, held after release); off, only the knob and jack do", "MIDI Pitch: notes set the oscillator's pitch (C4 = 0 V, added to the Pitch jack); off, only the knob and jack do" },
    { G2_JACK, G2_ACT_NONE, -1,  19.22f, 314.28f, 10.6f, "Left input: the track's audio", "Left input: not used by the oscillator" },
    { G2_JACK, G2_ACT_NONE, -1,  51.61f, 314.28f, 10.6f, "Right input: the track's audio", "Right input: not used by the oscillator" },
    { G2_JACK, G2_ACT_PARAM, G2_FREEZE_GATE, 84.00f, 314.28f, 10.6f, "Freeze gate (high above 1 V)", NULL },
    { G2_JACK, G2_ACT_PARAM, G2_SEED_GATE,  116.39f, 314.28f, 10.6f, "Seed gate (high above 1 V; patched, Density divides it)", NULL },
    { G2_LIT_LABEL, G2_ACT_TOGGLE, G2_MIDI_SEED, 116.39f, 328.9f, 6.0f, "MIDI Seed: held notes are the Seed gate, as a sequencer patched in (Density then divides them); off, only the jack does", NULL },
    { G2_JACK, G2_ACT_NONE, -1, 148.78f, 314.28f, 10.6f, "Left output", NULL },
    { G2_JACK, G2_ACT_NONE, -1, 181.17f, 314.28f, 10.6f, "Right output", NULL },
};

static const int G2_CONTROL_COUNT = (int)(sizeof(g2_controls) / sizeof(g2_controls[0]));

// Plugin-only settings live in a strip between the jacks and the footer
// rule, so the hardware layout above stays as it is (user, 2026-12-05).
// The source selector: the track's audio or the built-in oscillator.
// (The hardware switches by itself when nothing is patched in; a plugin
// always has an input, so it gets a switch.)
static const float G2_STRIP_Y = 333.5f;     // centre line of the strip
static const float G2_RULE_Y = 345.0f;      // footer rule, below the strip
static const float G2_MODE_X = 10.0f, G2_MODE_Y = G2_STRIP_Y, G2_MODE_W = 36.0f, G2_MODE_H = 6.4f;

// Pitch knob plateaus: the hardware's detune law (cv_reader.h) holds
// these intervals over the first third of each sixth of a half-turn.
static const float g2_intervals[7] = { 0, 1, 3, 4, 7, 12, 24 };

static float g2_pitch_knob(int k, float sign)
{
    if (k == 0) return 0.5f;
    if (k == 6) return sign > 0 ? 1.0f : 0.0f;
    return 0.5f + sign * (k + 1.0f / 6.0f) / 12.0f;
}

// The interval the knob is resting on, or -100 between plateaus.
static float g2_pitch_plateau(float v)
{
    const float d = fabsf(2.0f * v - 1.0f) * 6.0f;
    const int k = std::min((int)d, 6);
    if (k < 6 && d - k > 0.3333f)
        return -100.0f;
    return v < 0.5f ? -g2_intervals[k] : g2_intervals[k];
}

enum g2_menu_tag { G2_MENU_PARAM, G2_MENU_QUALITY, G2_MENU_COG };

// The settings cog, under the title strip at the right edge, as on the
// other modules: plugin-only options (the MIDI modes).
static const float G2_COG_X = 192.5f;
static const float G2_COG_Y = 37.0f;
static const float G2_COG_R = 4.2f;
static const mb_midi_switches g2_midi = { G2_MIDI_PITCH, { G2_MIDI_SEED, -1, -1 }, -1, "Seed" };

// Quality colours, from the hardware's media LED palette (ui.cc), by
// quality index (dirty tape, clean tape, vintage digital, digital).
static const unsigned char g2_quality_rgb[4][3] = {
    { 219, 40, 93 }, { 230, 160, 18 }, { 63, 158, 193 }, { 200, 200, 212 },
};

// Knob travel: 300 degrees, centred on 12 o'clock.
static const float G2_KNOB_ANGLE = 150.0f * (float)M_PI / 180.0f;


// ---------------------------------------------------------------------------

class Granular2UI : public UI {
public:
    Granular2UI()
        : UI((uint)(G2_PANEL_W * G2_UI_SCALE), (uint)(G2_PANEL_H * G2_UI_SCALE))
    {
        mb_screws_init(&screws);
        for (int i = 0; i < G2_PARAM_COUNT; ++i)
            values[i] = 0.0f;
        // Bold condensed for the panel's labels (the module uses a bold
        // DIN-like face), regular for the title and hints.
        font_bold = createFontFromMemory("bold", g2_font_bold_ttf, g2_font_bold_ttf_size, false);
        font = createFontFromMemory("regular", g2_font_regular_ttf, g2_font_regular_ttf_size, false);
        logo = createImageFromMemory((const uchar*)g2_fish_logo_png,
                                     g2_fish_logo_png_size, IMAGE_GENERATE_MIPMAPS);

        const double scale = getScaleFactor();
        const uint w = (uint)(G2_PANEL_W * G2_UI_SCALE * scale);
        const uint h = (uint)(G2_PANEL_H * G2_UI_SCALE * scale);
        // Keep the aspect, but don't let DPF scale the drawing: we scale
        // it ourselves from the window width, and mouse positions match.
        setGeometryConstraints((uint)(G2_PANEL_W * 1.2f * scale),
                               (uint)(G2_PANEL_H * 1.2f * scale), true, false);
        if (scale != 1.0)
            setSize(w, h);
    }

protected:
    // -----------------------------------------------------------------------
    // Host -> panel

    void parameterChanged(uint32_t index, float value) override
    {
        if (index < G2_PARAM_COUNT) {
            values[index] = value;
            repaint();
        }
    }

    // -----------------------------------------------------------------------
    // Drawing

    void onNanoDisplay() override
    {
        const float s = getWidth() / G2_PANEL_W;
        save();
        scale(s, s);
        if (font >= 0)
            fontFaceId(font);

        draw_panel();
        mb_cog_draw(this, G2_COG_X, G2_COG_Y, G2_COG_R, cog_hover, Color(240, 240, 238));
        draw_source_switch();
        draw_markings();
        for (int i = 0; i < G2_CONTROL_COUNT; ++i)
            draw_control(&g2_controls[i]);
        draw_hint();
        if (dragging && dragging->param == G2_SHAPE)
            draw_envelope(dragging, values[G2_SHAPE]);
        restore();
        if (font >= 0)
            fontFaceId(font);
        mb_menu_draw(&menu, this, s);
    }

    void draw_panel()
    {
        // Brushed-aluminium white.
        beginPath();
        rect(0, 0, G2_PANEL_W, G2_PANEL_H);
        fillPaint(linearGradient(0, 0, 0, G2_PANEL_H, Color(240, 240, 238), Color(226, 226, 224)));
        fill();

        // Mounting screws.
        const float holes[4][2] = { { 21.27f, 8.48f }, { 179.35f, 8.48f },
                                    { 21.27f, 355.02f }, { 179.35f, 355.02f } };
        mb_screws_draw(&screws, this, holes);

        // Patterned band under the title, as on the module.
        beginPath();
        rect(0, 23.0f, G2_PANEL_W, 7.0f);
        fillColor(Color(214, 214, 212));
        fill();
        strokeColor(Color(244, 244, 242));
        strokeWidth(0.6f);
        beginPath();
        for (float x = -3.5f; x < G2_PANEL_W + 3.5f; x += 7.0f) {
            moveTo(x, 26.5f);
            lineTo(x + 3.5f, 23.8f);
            lineTo(x + 7.0f, 26.5f);
            lineTo(x + 3.5f, 29.2f);
            closePath();
        }
        stroke();

        // Title: the plugin's name where the module has its own.
        fillColor(Color(35, 31, 32));
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fontSize(13.5f);
        text(G2_PANEL_W * 0.5f, 13.0f, "Granular 2", NULL);

        // Footer rule and maker.
        beginPath();
        rect(8.0f, G2_RULE_Y, G2_PANEL_W - 16.0f, 1.2f);
        fillColor(Color(196, 196, 194));
        fill();
        draw_logo(60.0f, 348.5f, 17.0f);
        fillColor(Color(35, 31, 32));
        fontSize(9.5f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        text(80.0f, 355.0f, "Little Fish Audio", NULL);

        // The output block.
        beginPath();
        roundedRect(134.5f, 291.5f, 60.0f, 38.0f, 3.0f);
        fillColor(Color(100, 98, 99));
        fill();
    }

    void draw_logo(float x, float y, float w)
    {
        if (!logo.isValid())
            return;
        const float h = w * 168.0f / 256.0f;
        beginPath();
        rect(x, y, w, h);
        fillPaint(imagePattern(x, y, w, h, 0.0f, logo, 1.0f));
        fill();
    }

    void label(float x, float y, const char* t, float size = 7.6f, Color c = Color(35, 31, 32))
    {
        fontFaceId(font_bold);
        fontSize(size);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(c);
        text(x, y, t, NULL);
        fontFaceId(font);
    }

    void dotted(float x0, float y0, float x1, float y1)
    {
        const float len = hypotf(x1 - x0, y1 - y0);
        const int n = (int)(len / 2.6f);
        fillColor(Color(35, 31, 32));
        for (int i = 0; i <= n; ++i) {
            const float t = n ? (float)i / n : 0.0f;
            beginPath();
            circle(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 0.45f);
            fill();
        }
    }

    void pill(float x, float top, float bottom, Color c)
    {
        beginPath();
        roundedRect(x - 8.2f, top, 16.4f, bottom - top, 8.2f);
        fillColor(c);
        fill();
    }

    // Lacy ring behind Time and Pitch: our own ornament in the spirit of
    // the module's.
    void lace(float cx, float cy, float r)
    {
        strokeColor(Color(205, 205, 203));
        strokeWidth(0.5f);
        for (int ring = 0; ring < 2; ++ring) {
            const float rr = r - ring * 3.0f;
            const int bumps = 28 - ring * 4;
            beginPath();
            for (int i = 0; i <= bumps * 8; ++i) {
                const float a = (float)i / (bumps * 8) * 2.0f * (float)M_PI;
                const float wob = 1.3f * fabsf(sinf(a * bumps * 0.5f));
                const float x = cx + (rr + wob) * sinf(a);
                const float y = cy - (rr + wob) * cosf(a);
                if (i == 0) moveTo(x, y); else lineTo(x, y);
            }
            stroke();
        }
    }

    void draw_markings()
    {
        // Density's arc and its tick groups.
        beginPath();
        arc(100.18f, 68.17f, 32.0f, (float)M_PI * 0.75f, (float)M_PI * 0.25f, CW);
        strokeColor(Color(190, 190, 188));
        strokeWidth(2.6f);
        lineCap(ROUND);
        stroke();
        for (int i = 0; i < 5; ++i) {
            beginPath();
            rect(70.0f + i * 1.7f, 97.0f, 0.6f, 3.5f);
            rect(122.0f + i * 1.7f, 97.0f, 0.6f, 3.5f);
            fillColor(Color(70, 70, 70));
            fill();
        }

        lace(32.80f, 108.62f, 31.0f);
        lace(167.59f, 108.62f, 31.0f);

        // Size's arc, ending at the delay mode (infinity).
        beginPath();
        arc(68.72f, 171.43f, 24.0f, (float)M_PI * 1.2f, (float)M_PI * 0.2f, CW);
        strokeColor(Color(190, 190, 188));
        strokeWidth(1.6f);
        stroke();

        // Labels.
        label(24.74f, 67.5f, "FREEZE");
        label(175.65f, 67.5f, "SEED");
        label(100.18f, 104.5f, "DENSITY");
        label(32.80f, 144.5f, "TIME");
        label(167.59f, 144.5f, "PITCH");
        label(68.72f, 200.0f, "SIZE");
        label(131.67f, 200.0f, "SHAPE");
        label(91.0f, 204.0f, "\xe2\x88\x9e", 7.0f, Color(90, 90, 90));        // infinity
        label(181.17f, 255.0f, "DENSITY", 7.0f);
        label(19.22f, 295.5f, "IN L", 7.0f);
        label(51.61f, 295.5f, "IN R", 7.0f);
        label(84.00f, 295.5f, "FREEZE", 7.0f);
        label(116.39f, 295.5f, "SEED", 7.0f);
        label(148.78f, 297.0f, "L", 7.0f, Color(240, 240, 240));
        label(181.17f, 297.0f, "R", 7.0f, Color(240, 240, 240));

        // Quality bars, one per mode, coloured as the LED.
        for (int q = 0; q < 4; ++q) {
            const int i = 3 - q;   // digital (grey) on top, as on the panel
            beginPath();
            rect(111.0f, 121.5f + q * 2.6f, 4.0f + q * 6.0f, 1.9f);
            fillColor(Color(g2_quality_rgb[i][0], g2_quality_rgb[i][1], g2_quality_rgb[i][2]));
            fill();
        }

        // Mix pills.
        pill(19.22f, 176.0f, 205.0f, Color(3, 163, 172));
        pill(181.17f, 176.0f, 205.0f, Color(230, 160, 18));
        pill(181.17f, 221.0f, 248.5f, Color(219, 40, 93));
        // ...and the assign destinations under the assign button.
        dotted(19.22f, 226.0f, 19.22f, 244.0f);
        label(12.5f, 250.0f, "\xe2\x86\xba", 7.0f, Color(3, 163, 172));       // feedback
        label(19.22f, 250.0f, "\xe2\x98\x81", 7.0f, Color(230, 160, 18));     // reverb
        label(26.0f, 250.0f, "\xe2\x97\x86", 6.0f, Color(219, 40, 93));       // dry/wet

        // Dotted lines: knobs to their CV inputs.
        dotted(32.80f, 151.0f, 51.61f, 218.0f);
        dotted(167.59f, 151.0f, 148.78f, 218.0f);
        for (int i = 0; i < 4; ++i)
            dotted(51.61f + i * 32.39f, 238.0f, 51.61f + i * 32.39f, 262.0f);
        dotted(26.0f, 314.28f, 45.0f, 314.28f);
        dotted(155.5f, 314.28f, 174.5f, 314.28f);
    }

    void draw_control(const g2_control* c)
    {
        switch (c->kind) {
        case G2_KNOB_LARGE:
        case G2_KNOB_MEDIUM:
            draw_capped_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case G2_KNOB_SMALL:
            draw_small_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case G2_BUTTON_LIT: {
            float glow = 0.0f;
            if (c->action == G2_ACT_FREEZE)
                glow = values[G2_FREEZE] > 0.5f ? 1.0f : 0.0f;
            else if (values[G2_SEED] > 0.5f)
                glow = 1.0f;
            else if (values[G2_SEED_LOCK] > 0.5f)
                glow = seed_pulse();   // locked: a slow pulse, as the hardware

            draw_lit_button(c->x, c->y, c->r, glow);
            break;
        }
        case G2_BUTTON_BLACK:
            draw_black_button(c->x, c->y, c->r, pressed == c);
            break;
        case G2_JACK:
            draw_jack(c->x, c->y, c->r);
            if (c->action == G2_ACT_PARAM)
                draw_voltage(c, values[c->param]);
            break;
        case G2_LIT_LABEL: {
            const bool on = values[c->param] > 0.5f;
            const Color lit(226, 118, 0);
            // SYNC is a big label by its knob; the MIDI switches small,
            // under their jacks.
            const bool small = c->param != G2_TIME_SYNC;
            const float h = small ? 6.0f : 10.0f;
            if (on) {
                beginPath();
                roundedRect(c->x - c->r - 2.0f, c->y - h * 0.5f, c->r * 2.0f + 4.0f, h, h * 0.5f);
                fillPaint(radialGradient(c->x, c->y, small ? 1.5f : 2.0f, c->r + 2.0f,
                                         Color(255, 190, 60, 55), Color(255, 190, 60, 0)));
                fill();
            }
            label(c->x, c->y, small ? "MIDI" : "SYNC", small ? 4.2f : 5.0f, on ? lit : Color(168, 168, 166));
            break;
        }
        case G2_VALUE_BOX: {
            const bool osc = values[G2_MODE] > 0.5f;
            beginPath();
            roundedRect(c->x - c->r, c->y - 3.2f, c->r * 2.0f, 6.4f, 1.5f);
            fillColor(Color(208, 208, 206));
            fill();
            char t[16];
            snprintf(t, sizeof(t), "%+.1f dB", values[c->param]);
            fontFaceId(font_bold);
            fontSize(4.8f);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            fillColor(osc ? Color(140, 140, 140) : Color(35, 31, 32));
            text(c->x, c->y + 0.2f, t, NULL);
            fontFaceId(font);
            break;
        }
        case G2_LED: {
            Color on(255, 230, 60);
            Color off(186, 180, 170);
            float level = 0.0f;
            const g2_shared* sh = g2_shared_of(getPluginInstancePointer());
            if (c->param >= G2_ASSIGN_LED) {
                // Assign destination.
                level = (int)values[G2_ASSIGN] == c->param - G2_ASSIGN_LED ? 1.0f : 0.0f;
            } else if (c->x < 90.0f && c->y < 130.0f) {
                // Quality colour, dimmed as Beads' overwrite reserve runs out.
                const int q = (int)values[G2_QUALITY] & 3;
                on = Color(g2_quality_rgb[q][0], g2_quality_rgb[q][1], g2_quality_rgb[q][2]);
                level = sh ? sh->reserve.load(std::memory_order_relaxed) : 1.0f;
            } else if (c->y > 290.0f) {
                // Input VU, more sensitive than the hardware's: lit from
                // -40 dBFS at a quarter, rising evenly in dB to full at
                // 0 dBFS. Dark when off; green, red for half a second
                // after a clip.
                off = Color(78, 76, 74);
                const float p = sh ? sh->input_peak.load(std::memory_order_relaxed) : 0.0f;
                const float db = p > 1e-5f ? 20.0f * log10f(p) : -100.0f;
                level = db < -40.0f ? 0.0f : std::min(1.0f, 0.25f + 0.75f * (db + 40.0f) / 40.0f);
                if (p >= 1.0f)
                    clip_ms = now_ms();
                const bool red = clip_ms > 0 && now_ms() - clip_ms < 500;
                on = red ? Color(255, 40, 30) : Color(60, 230, 70);
                if (red)
                    level = 1.0f;
            }
            draw_led(c->x, c->y, c->r, on, level, off);
            break;
        }
        }
    }

    static float knob_angle(float v) { return (2.0f * v - 1.0f) * G2_KNOB_ANGLE; }

    // Black knurled skirt, white cap, white pointer tab.
    void draw_capped_knob(float x, float y, float r, float v)
    {
        // Shadow
        beginPath();
        circle(x + 0.6f, y + 1.2f, r);
        fillColor(Color(0, 0, 0, 60));
        fill();
        // Skirt
        beginPath();
        circle(x, y, r);
        fillPaint(radialGradient(x, y - r * 0.3f, r * 0.2f, r, Color(60, 60, 62), Color(18, 18, 20)));
        fill();
        // Knurling ring
        strokeColor(Color(70, 70, 72));
        strokeWidth(r * 0.05f);
        for (int i = 0; i < 24; ++i) {
            const float a = i * 2.0f * (float)M_PI / 24.0f;
            beginPath();
            moveTo(x + sinf(a) * r * 0.80f, y - cosf(a) * r * 0.80f);
            lineTo(x + sinf(a) * r * 0.92f, y - cosf(a) * r * 0.92f);
            stroke();
        }
        // Cap
        const float cr = r * 0.62f;
        beginPath();
        circle(x, y, cr);
        fillPaint(radialGradient(x - cr * 0.2f, y - cr * 0.3f, cr * 0.1f, cr,
                                 Color(255, 255, 255), Color(222, 222, 220)));
        fill();
        // Pointer tab from cap to skirt edge
        save();
        translate(x, y);
        rotate(knob_angle(v));
        beginPath();
        roundedRect(-r * 0.11f, -r * 0.98f, r * 0.22f, r * 0.45f, r * 0.08f);
        fillColor(Color(246, 246, 244));
        fill();
        restore();
    }

    // Small black knob with a white line.
    void draw_small_knob(float x, float y, float r, float v)
    {
        beginPath();
        circle(x + 0.4f, y + 0.8f, r);
        fillColor(Color(0, 0, 0, 60));
        fill();
        beginPath();
        circle(x, y, r);
        fillPaint(radialGradient(x, y - r * 0.4f, r * 0.1f, r, Color(66, 66, 68), Color(16, 16, 18)));
        fill();
        save();
        translate(x, y);
        rotate(knob_angle(v));
        beginPath();
        roundedRect(-r * 0.09f, -r * 0.95f, r * 0.18f, r * 0.5f, r * 0.05f);
        fillColor(Color(245, 245, 245));
        fill();
        restore();
    }

    void draw_lit_button(float x, float y, float r, float glow)
    {
        if (glow > 0.0f) {
            beginPath();
            circle(x, y, r * 1.6f);
            fillPaint(radialGradient(x, y, r * 0.8f, r * 1.6f,
                                     Color(255, 250, 225, (int)(120 * glow)), Color(255, 250, 225, 0)));
            fill();
        }
        beginPath();
        circle(x + 0.5f, y + 1.0f, r);
        fillColor(Color(0, 0, 0, 50));
        fill();
        beginPath();
        circle(x, y, r);
        const Color inner = glow > 0.0f ? Color(255, 252, 235) : Color(244, 242, 236);
        const Color outer = glow > 0.0f ? Color(240, 232, 200) : Color(214, 212, 206);
        fillPaint(radialGradient(x - r * 0.2f, y - r * 0.3f, r * 0.1f, r, inner, outer));
        fill();
    }

    void draw_black_button(float x, float y, float r, bool down)
    {
        beginPath();
        circle(x + 0.4f, y + 0.8f, r);
        fillColor(Color(0, 0, 0, 60));
        fill();
        beginPath();
        circle(x, y, down ? r * 0.94f : r);
        fillPaint(radialGradient(x, y - r * 0.4f, r * 0.1f, r, Color(62, 62, 64), Color(14, 14, 16)));
        fill();
    }

    void draw_jack(float x, float y, float r)
    {
        // Knurled silver nut
        beginPath();
        circle(x, y, r);
        fillPaint(radialGradient(x - r * 0.3f, y - r * 0.4f, r * 0.2f, r,
                                 Color(236, 232, 222), Color(150, 144, 132)));
        fill();
        strokeColor(Color(120, 116, 106));
        strokeWidth(0.5f);
        stroke();
        beginPath();
        circle(x, y, r * 0.7f);
        strokeColor(Color(180, 174, 160));
        strokeWidth(0.8f);
        stroke();
        // Socket
        beginPath();
        circle(x, y, r * 0.48f);
        fillColor(Color(12, 12, 12));
        fill();
    }

    // A jack's voltage: an arc around it from 12 o'clock (orange
    // positive, blue negative, a full turn for 5 V) and, when patched, a
    // plug in the socket.
    void draw_voltage(const g2_control* c, float v)
    {
        if (v == 0.0f)
            return;
        const float a0 = -0.5f * (float)M_PI;
        const float a1 = a0 + v / G2_CV_MAX * 2.0f * (float)M_PI * 0.999f;
        const Color col = v > 0.0f ? Color(226, 118, 0) : Color(40, 120, 200);
        beginPath();
        arc(c->x, c->y, c->r + 1.6f, std::min(a0, a1), std::max(a0, a1), CW);
        strokeColor(col);
        strokeWidth(1.6f);
        lineCap(ROUND);
        stroke();
        // Plug
        beginPath();
        circle(c->x, c->y, c->r * 0.62f);
        fillPaint(radialGradient(c->x - 1.0f, c->y - 1.2f, 0.5f, c->r * 0.62f,
                                 Color(90, 90, 92), Color(20, 20, 22)));
        fill();
        beginPath();
        circle(c->x, c->y, c->r * 0.3f);
        fillColor(col);
        fill();
    }

    void draw_led(float x, float y, float r, Color on, float level,
                  Color off = Color(186, 180, 170))
    {
        if (level > 0.02f) {
            beginPath();
            circle(x, y, r * 2.4f);
            Color halo = on;
            halo.alpha = 0.45f * level;
            Color clear = on;
            clear.alpha = 0.0f;
            fillPaint(radialGradient(x, y, r * 0.6f, r * 2.4f, halo, clear));
            fill();
        }
        beginPath();
        circle(x, y, r);
        fillColor(Color(off, on, level));
        fill();
        strokeColor(Color(150, 146, 138));
        strokeWidth(0.4f);
        stroke();
    }

    void draw_source_switch()
    {
        const bool osc = values[G2_MODE] > 0.5f;
        beginPath();
        roundedRect(G2_MODE_X, G2_MODE_Y - G2_MODE_H * 0.5f, G2_MODE_W, G2_MODE_H, G2_MODE_H * 0.5f);
        fillColor(Color(208, 208, 206));
        fill();
        beginPath();
        const float half = G2_MODE_W * 0.5f;
        roundedRect(G2_MODE_X + (osc ? half : 0.0f), G2_MODE_Y - G2_MODE_H * 0.5f,
                    half, G2_MODE_H, G2_MODE_H * 0.5f);
        fillColor(Color(35, 31, 32));
        fill();
        fontFaceId(font_bold);
        fontSize(4.8f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(osc ? Color(110, 110, 110) : Color(240, 240, 240));
        text(G2_MODE_X + half * 0.5f, G2_MODE_Y + 0.2f, "INPUT", NULL);
        fillColor(osc ? Color(240, 240, 240) : Color(110, 110, 110));
        text(G2_MODE_X + half * 1.5f, G2_MODE_Y + 0.2f, "OSC", NULL);
        fontFaceId(font);
    }

    // While Shape is dragged, a window above the knob shows the grain
    // envelope, rendered by Beads' own GrainEnvelope (a 100 ms grain at
    // 48 kHz, so the minimum attack and release are as heard).
    void draw_envelope(const g2_control* c, float shape)
    {
        enum { N = 4800, POINTS = 96 };
        beads::GrainEnvelope env;
        env.Init(48000.0f);
        env.Start((float)N, shape);
        float y[POINTS];
        int n = 0, next = 0;
        // Render to the end (the minimum stages can outlast N), keeping
        // the peak of each slice so the square's edges stay sharp.
        static float buf[N * 2];
        while (!env.done() && n < N * 2)
            buf[n++] = env.Render();
        for (int i = 0; i < POINTS; ++i) {
            const int end = (int)((long)(i + 1) * n / POINTS);
            float peak = 0.0f;
            for (; next < end; ++next)
                peak = std::max(peak, buf[next]);
            y[i] = peak;
        }

        const float w = 46.0f, h = 26.0f;
        const float x0 = c->x - w * 0.5f, y0 = c->y - c->r - h - 3.0f;
        beginPath();
        roundedRect(x0, y0, w, h, 2.0f);
        fillColor(Color(35, 31, 32, 235));
        fill();
        const float px = x0 + 3.0f, pw = w - 6.0f;
        const float py = y0 + 3.0f, ph = h - 6.0f;
        beginPath();
        moveTo(px, py + ph);
        for (int i = 0; i < POINTS; ++i)
            lineTo(px + pw * (i + 0.5f) / POINTS, py + ph * (1.0f - y[i]));
        lineTo(px + pw, py + ph);
        closePath();
        fillColor(Color(245, 245, 245, 60));
        fill();
        strokeColor(Color(245, 245, 245));
        strokeWidth(0.7f);
        stroke();
    }

    // The control under the mouse (or being dragged) says what it is.
    void draw_hint()
    {
        const char* hint = NULL;
        char buf[160];
        const g2_control* c = dragging ? dragging : hovered;
        const bool osc = values[G2_MODE] > 0.5f;
        if (c) {
            hint = osc && c->hint_osc ? c->hint_osc : c->hint;
            if (g2_is_jack(c->param)) {
                const float v = values[c->param];
                if (v == 0.0f)
                    snprintf(buf, sizeof(buf), "%s: unplugged (drag for a voltage; right click for presets)", hint);
                else if (c->param == G2_FREEZE_GATE || c->param == G2_SEED_GATE)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, %s", hint, v, v > G2_GATE_THRESHOLD ? "high" : "low");
                else if (c->param == G2_PITCH_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V (%+.1f st)", hint, v, v * 12.0f);
                else if (c->param == G2_ASSIGN_CV) {
                    static const char* dest[3] = { "feedback", "dry/wet", "reverb" };
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, to %s", hint, v, dest[(int)values[G2_ASSIGN] % 3]);
                } else
                    snprintf(buf, sizeof(buf), "%s  %+.2f V", hint, v);
                hint = buf;
            } else if (c->action == G2_ACT_ASSIGN) {
                static const char* dest[3] = { "feedback", "dry/wet", "reverb" };
                snprintf(buf, sizeof(buf), "%s: %s (click for the next)", hint, dest[(int)values[G2_ASSIGN] % 3]);
                hint = buf;
            } else if (c->param == G2_INPUT_GAIN) {
                // The box shows the value already.
            } else if (c->param == G2_PITCH) {
                const float st = g2_pitch_plateau(values[G2_PITCH]);
                if (st > -50.0f)
                    snprintf(buf, sizeof(buf), "%s  %+.0f st (right click for intervals)", hint, st);
                else
                    snprintf(buf, sizeof(buf), "%s  (right click for intervals)", hint);
                hint = buf;
            } else if (c->param == G2_TIME && delay_mode()) {
                const int n = g2_delay_multiple_at(values[G2_TIME]);
                if (n == 0)
                    hint = "Time: between two multiples, two echoes (right click for whole ones)";
                else if (synced()) {
                    char note[32];
                    const float beats = delay_base_beats() * n;
                    snprintf(buf, sizeof(buf), "Time: %d x Density = echoes every %s (%.0f ms); right click for others",
                             n, g2_note_name(beats, note, sizeof(note)), beats * 60000.0f / host_bpm());
                    hint = buf;
                } else {
                    snprintf(buf, sizeof(buf), "Time: %d x the delay time Density sets (right click for others)", n);
                    hint = buf;
                }
            } else if (c->param == G2_DENSITY && delay_mode() && synced()) {
                char base[32], note[32];
                const int n = g2_delay_multiple_at(values[G2_TIME]);
                const float beats = delay_base_beats();
                g2_note_name(beats, base, sizeof(base));
                if (n == 1)
                    snprintf(buf, sizeof(buf), "Density (sync): echoes every %s (%.0f ms); right click for note values",
                             base, beats * 60000.0f / host_bpm());
                else if (n > 1)
                    snprintf(buf, sizeof(buf), "Density (sync): %s, x %d on Time = %s (%.0f ms); right click for note values",
                             base, n, g2_note_name(beats * n, note, sizeof(note)), beats * n * 60000.0f / host_bpm());
                else
                    snprintf(buf, sizeof(buf), "Density (sync): %s, times Time's multiple (right click for note values)", base);
                hint = buf;
            } else if (c->param == G2_DENSITY && delay_mode()) {
                hint = "Density: the delay time, longest at noon (Sync locks it to the host's tempo)";
            } else if (c->param == G2_TIME && time_is_buffer_position() && synced()) {
                const int d = g2_division_index(values[G2_TIME]);
                const float sec = g2_divisions[d].beats * 60.0f / host_bpm();
                const float max = g2_time_seconds((int)values[G2_QUALITY], 1.0f);
                if (sec > max)
                    snprintf(buf, sizeof(buf), "Time (sync): %s, longer than the recording (%.1f s); the oldest audio",
                             g2_divisions[d].name, max);
                else
                    snprintf(buf, sizeof(buf), "Time (sync): grains start %s back (%.0f ms at %.0f BPM)",
                             g2_divisions[d].name, sec * 1000.0f, host_bpm());
                hint = buf;
            } else if (c->param == G2_TIME && time_is_buffer_position()) {
                snprintf(buf, sizeof(buf), "Time: grains start %.2f s back (right click for note values)",
                         g2_time_seconds((int)values[G2_QUALITY], values[G2_TIME]));
                hint = buf;
            } else if (c->action == G2_ACT_PARAM) {
                snprintf(buf, sizeof(buf), "%s  %.0f%%", hint, values[c->param] * 100.0f);
                hint = buf;
            } else if (c->action == G2_ACT_QUALITY) {
                static const char* names[4] = { "dirty tape", "clean tape", "vintage digital", "digital" };
                static const char* bits[4] = { "4-bit", "6-bit", "7-bit", "16-bit" };
                const int q = (int)values[G2_QUALITY] & 3;
                if (osc)
                    snprintf(buf, sizeof(buf), "Quality: %s oscillator (click for the next)", bits[q]);
                else
                    snprintf(buf, sizeof(buf), "Quality: %s (click for the next)", names[q]);
                hint = buf;
            }
        } else if (hover_mode) {
            hint = "Source: the track's audio, or the oscillator (MIDI sets its pitch)";
        }
        if (!hint || menu.open)
            return;
        mb_draw_hint(*this, hint, G2_PANEL_W, G2_RULE_Y, 5.6f, false);
    }

    // -----------------------------------------------------------------------
    // Mouse

    const g2_control* hit(float px, float py)
    {
        for (int i = 0; i < G2_CONTROL_COUNT; ++i) {
            const g2_control* c = &g2_controls[i];
            if (c->kind == G2_VALUE_BOX || c->kind == G2_LIT_LABEL) {
                if (fabsf(px - c->x) <= c->r && fabsf(py - c->y) <= 3.5f)
                    return c;
            } else if (hypotf(px - c->x, py - c->y) <= c->r)
                return c;
        }
        return NULL;
    }

    bool in_mode_switch(float px, float py)
    {
        return px >= G2_MODE_X && px <= G2_MODE_X + G2_MODE_W &&
               fabsf(py - G2_MODE_Y) <= G2_MODE_H * 0.5f;
    }

    // Knobs draw and drag 0..1; Input Gain is stored in dB.
    float knob_value(int param) const
    {
        if (param == G2_INPUT_GAIN)
            return (values[param] - G2_INPUT_GAIN_MIN) / (G2_INPUT_GAIN_MAX - G2_INPUT_GAIN_MIN);
        if (g2_is_jack(param))
            return (values[param] - G2_CV_MIN) / (G2_CV_MAX - G2_CV_MIN);
        return values[param];
    }

    static float knob_to_param(int param, float v)
    {
        if (param == G2_INPUT_GAIN)
            return G2_INPUT_GAIN_MIN + v * (G2_INPUT_GAIN_MAX - G2_INPUT_GAIN_MIN);
        if (g2_is_jack(param)) {
            // A detent at 0 V when crossing it, so a drag can't land on
            // "unplugged" by accident, but stays patched near 0 V.
            const float volts = G2_CV_MIN + v * (G2_CV_MAX - G2_CV_MIN);
            return volts == 0.0f ? 0.001f : volts;
        }
        return v;
    }

    void set_param(int index, float value)
    {
        values[index] = value;
        setParameterValue(index, value);
    }

    // A whole edit (press .. release) as one undo step in the host.
    void tap_param(int index, float value)
    {
        editParameter(index, true);
        set_param(index, value);
        editParameter(index, false);
    }

    bool onMouse(const MouseEvent& ev) override
    {
        mb_menu_note_event(&menu, ev.press, ev.time);
        const float s = getWidth() / G2_PANEL_W;
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        if (!menu.open && mb_screws_mouse(&screws, ev.press, ev.button == kMouseButtonLeft, px, py)) {
            repaint();
            return true;
        }

        // An open menu takes every click: an item, or anywhere to close.
        if (menu.open) {
            if (ev.press && mb_menu_too_soon(&menu, ev.time))
                return true;
            if (ev.press) {
                const int i = mb_menu_item_at(&menu, px, py);
                if (i >= 0)
                    menu_chosen(i);
                menu.open = false;
                menu_swallow_release = true;
                repaint();
            } else if (menu_swallow_release) {
                menu_swallow_release = false;
            }
            return true;
        }
        if (!ev.press && menu_swallow_release) {
            menu_swallow_release = false;
            return true;
        }

        // The settings cog: either button opens its menu.
        if (ev.press && (ev.button == kMouseButtonLeft || ev.button == kMouseButtonRight)
            && mb_cog_hit(G2_COG_X, G2_COG_Y, G2_COG_R, px, py)) {
            open_cog_menu(px, py);
            repaint();
            return true;
        }

        if (ev.button == kMouseButtonRight && ev.press) {
            const g2_control* c = hit(px, py);
            // Right click on Seed toggles the latch (the hardware uses a
            // long press; the user chose right click, 2026-12-05).
            if (c && c->action == G2_ACT_SEED) {
                tap_param(G2_SEED_LOCK, values[G2_SEED_LOCK] > 0.5f ? 0.0f : 1.0f);
                repaint();
                return true;
            }
            if (c && open_menu(c, px, py)) {
                repaint();
                return true;
            }
            return false;
        }
        if (ev.button != kMouseButtonLeft)
            return false;

        if (!ev.press) {
            if (dragging) {
                editParameter(dragging->param, false);
                dragging = NULL;
            }
            if (seed_down) {
                seed_down = false;
                editParameter(G2_SEED, true);
                set_param(G2_SEED, 0.0f);
                editParameter(G2_SEED, false);
            }
            pressed = NULL;
            repaint();
            return true;
        }

        if (in_mode_switch(px, py)) {
            tap_param(G2_MODE, values[G2_MODE] > 0.5f ? 0.0f : 1.0f);
            repaint();
            return true;
        }

        const g2_control* c = hit(px, py);
        if (!c)
            return false;
        pressed = c;

        switch (c->action) {
        case G2_ACT_PARAM: {
            const uint32_t t = ev.time;
            const bool double_click = c == last_click && t - last_click_ms < 350;
            last_click = c;
            last_click_ms = t;
            if (double_click) {
                // Back to the default, as most DAWs do.
                tap_param(c->param, default_value(c->param));
            } else {
                dragging = c;
                drag_y = py;
                drag_value = knob_value(c->param);
                editParameter(c->param, true);
            }
            break;
        }
        case G2_ACT_TOGGLE:
            tap_param(c->param, values[c->param] > 0.5f ? 0.0f : 1.0f);
            break;
        case G2_ACT_FREEZE:
            tap_param(G2_FREEZE, values[G2_FREEZE] > 0.5f ? 0.0f : 1.0f);
            break;
        case G2_ACT_SEED:
            // As the hardware: pressing unlatches and fires grains while
            // held. Right click latches (above).
            if (values[G2_SEED_LOCK] > 0.5f)
                tap_param(G2_SEED_LOCK, 0.0f);
            editParameter(G2_SEED, true);
            set_param(G2_SEED, 1.0f);
            editParameter(G2_SEED, false);
            seed_down = true;
            break;
        case G2_ACT_ASSIGN:
            tap_param(G2_ASSIGN, (float)(((int)values[G2_ASSIGN] + 1) % 3));
            break;
        case G2_ACT_QUALITY:
            // The hardware steps down: digital, vintage, clean tape, dirty tape.
            tap_param(G2_QUALITY, (float)(((int)values[G2_QUALITY] + 3) % 4));
            break;
        default:
            break;
        }
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = getWidth() / G2_PANEL_W;
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        if (mb_screws_motion(&screws, py)) {
            repaint();
            return true;
        }

        if (dragging) {
            // 150 points of travel for the full range; Shift for fine.
            const float range = (ev.mod & kModifierShift) ? 1500.0f : 150.0f;
            float v = drag_value + (drag_y - py) / range;
            v = std::max(0.0f, std::min(1.0f, v));
            if (synced() && delay_mode()) {
                // Snap to whole multiples and to single clock ratios.
                if (dragging->param == G2_TIME)
                    v = g2_delay_multiple_knob(nearest_multiple(v));
                else if (dragging->param == G2_DENSITY)
                    v = g2_delay_notches[g2_delay_notch_index(v)];
            } else if (dragging->param == G2_TIME && synced()) {
                v = g2_division_knob(g2_division_index(v));   // snap to note values
            }
            set_param(dragging->param, knob_to_param(dragging->param, v));
            repaint();
            return true;
        }

        if (menu.open) {
            const int i = mb_menu_item_at(&menu, px, py);
            if (i != menu.hover) {
                menu.hover = i;
                repaint();
            }
            return true;
        }

        const g2_control* h = hit(px, py);
        const bool m = in_mode_switch(px, py);
        const bool cog = mb_cog_hit(G2_COG_X, G2_COG_Y, G2_COG_R, px, py);
        if (h != hovered || m != hover_mode || cog != cog_hover) {
            hovered = h;
            hover_mode = m;
            cog_hover = cog;
            repaint();
        }
        return false;
    }

    static int nearest_multiple(float time)
    {
        const int n = (int)lroundf(time * 15.0f * 1.005f) + 1;
        return std::max(1, std::min(16, n));
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = getWidth() / G2_PANEL_W;
        if (mb_screws_scroll(&screws, ev.pos.getX() / s, ev.pos.getY() / s, (float)ev.delta.getY())) {
            repaint();
            return true;
        }
        const g2_control* c = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (!c || c->action != G2_ACT_PARAM)
            return false;
        const float step = (ev.mod & kModifierShift) ? 0.002f : 0.02f;
        float v = knob_value(c->param) + (float)ev.delta.getY() * step;
        const int dir = ev.delta.getY() > 0 ? 1 : -1;
        if (synced() && delay_mode() && c->param == G2_TIME) {
            // One multiple per notch.
            v = g2_delay_multiple_knob(std::max(1, std::min(16, nearest_multiple(knob_value(c->param)) + dir)));
        } else if (synced() && delay_mode() && c->param == G2_DENSITY) {
            const int i = g2_delay_notch_index(knob_value(c->param)) + dir;
            v = g2_delay_notches[std::max(0, std::min(G2_DELAY_NOTCH_COUNT - 1, i))];
        } else if (c->param == G2_TIME && synced()) {
            // One note value per notch.
            const int d = g2_division_index(knob_value(c->param)) + (ev.delta.getY() > 0 ? 1 : -1);
            v = g2_division_knob(std::max(0, std::min(G2_DIVISION_COUNT - 1, d)));
        }
        v = std::max(0.0f, std::min(1.0f, v));
        tap_param(c->param, knob_to_param(c->param, v));
        repaint();
        return true;
    }

    // -----------------------------------------------------------------------
    // Right-click menus

    bool open_menu(const g2_control* c, float px, float py)
    {
        if (c->action == G2_ACT_QUALITY) {
            mb_menu_clear(&menu, G2_MENU_QUALITY);
            // Best first, as the hardware steps.
            mb_menu_add(&menu, "Digital (48 kHz, 16-bit)", 3.0f);
            mb_menu_add(&menu, "Vintage digital (32 kHz, 12-bit)", 2.0f);
            mb_menu_add(&menu, "Clean tape (24 kHz, 12-bit)", 1.0f);
            mb_menu_add(&menu, "Dirty tape (24 kHz, 8-bit)", 0.0f);
            menu.checked = 3 - ((int)values[G2_QUALITY] & 3);
        } else if (c->action == G2_ACT_PARAM) {
            mb_menu_clear(&menu, G2_MENU_PARAM);
            menu_param = c->param;
            if (c->param == G2_PITCH) {
                static const char* up[7] = { "Unison", "+1 semitone", "+3 minor third",
                    "+4 major third", "+7 fifth", "+12 octave", "+24 two octaves" };
                static const char* down[7] = { "", "-1 semitone", "-3 minor third",
                    "-4 major third", "-7 fifth", "-12 octave", "-24 two octaves" };
                for (int k = 6; k >= 1; --k)
                    mb_menu_add(&menu, up[k], g2_pitch_knob(k, 1.0f));
                mb_menu_add(&menu, up[0], 0.5f);
                for (int k = 1; k <= 6; ++k)
                    mb_menu_add(&menu, down[k], g2_pitch_knob(k, -1.0f));
                const float st = g2_pitch_plateau(values[G2_PITCH]);
                for (int i = 0; i < menu.count; ++i)
                    if (g2_pitch_plateau(menu.values[i]) == st)
                        menu.checked = i;
            } else if (g2_is_jack(c->param)) {
                static const char* names[] = { "+5 V", "+2.5 V", "+1 V", "Patched, 0 V",
                                               "-1 V", "-2.5 V", "-5 V" };
                static const float volts[] = { 5.0f, 2.5f, 1.0f, 0.001f, -1.0f, -2.5f, -5.0f };
                for (int i = 0; i < 7; ++i) {
                    mb_menu_add(&menu, names[i], volts[i]);
                    if (fabsf(values[c->param] - volts[i]) < 0.0005f)
                        menu.checked = i;
                }
                mb_menu_add(&menu, NULL, 0.0f);
                mb_menu_add(&menu, "Unplug", 0.0f);
                if (values[c->param] == 0.0f)
                    menu.checked = menu.count - 1;
            } else if (c->param == G2_INPUT_GAIN) {
                static const char* names[] = { "+12 dB", "+6 dB", "0 dB", "-6 dB",
                                               "-12 dB", "-18 dB", "-24 dB" };
                static const float db[] = { 12, 6, 0, -6, -12, -18, -24 };
                for (int i = 0; i < 7; ++i) {
                    mb_menu_add(&menu, names[i], db[i]);
                    if (fabsf(values[G2_INPUT_GAIN] - db[i]) < 0.05f)
                        menu.checked = i;
                }
            } else {
                if (c->param == G2_TIME && time_is_buffer_position())
                    add_time_divisions();
                else if (c->param == G2_TIME && delay_mode())
                    add_delay_multiples();
                add_special_positions(c->param);
                mb_menu_add(&menu, "Reset to default", default_value(c->param));
                for (int i = 0; i < menu.count; ++i)
                    if (menu.items[i] && fabsf(menu.values[i] - values[c->param]) < 0.0005f) {
                        menu.checked = i;
                        break;
                    }
            }
        } else {
            return false;
        }
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, G2_PANEL_W, G2_PANEL_H, 6.5f);
        hovered = NULL;
        return true;
    }

    // In granular mode (not the delay mode, not the oscillator), Time is
    // how far back in the recording grains start.
    bool time_is_buffer_position() const
    {
        return values[G2_MODE] < 0.5f && values[G2_SIZE] <= G2_SIZE_DELAY;
    }

    // Size fully right: Beads' delay, where Density sets the delay time
    // and Time the echo pattern.
    bool delay_mode() const
    {
        return values[G2_MODE] < 0.5f && values[G2_SIZE] > G2_SIZE_DELAY;
    }

    // The synced delay's time from Density alone, in beats.
    float delay_base_beats() const
    {
        return g2_delay_clock_beats(host_bpm()) * g2_delay_ratio_at(values[G2_DENSITY]);
    }

    // Time's whole multiples in the delay mode, with what they give
    // when synced.
    void add_delay_multiples()
    {
        const float base = delay_base_beats();
        for (int n = 1; n <= 16 && n <= G2_MENU_LABELS; ++n) {
            if (synced()) {
                char note[32];
                const float beats = base * n;
                snprintf(menu_labels[n - 1], sizeof(menu_labels[n - 1]), "x%d  %s  (%.0f ms)",
                         n, g2_note_name(beats, note, sizeof(note)), beats * 60000.0f / host_bpm());
            } else {
                snprintf(menu_labels[n - 1], sizeof(menu_labels[n - 1]), "x%d the delay time", n);
            }
            mb_menu_add(&menu, menu_labels[n - 1], g2_delay_multiple_knob(n));
        }
        mb_menu_add(&menu, NULL, 0.0f);
    }

    float host_bpm() const
    {
        const g2_shared* sh = g2_shared_of(getPluginInstancePointer());
        const float bpm = sh ? sh->bpm.load(std::memory_order_relaxed) : 0.0f;
        return bpm > 0.0f ? bpm : 120.0f;
    }

    // Note values at the host's tempo, as far back as the recording goes.
    static long long now_ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    long long clip_ms = 0;

    // The hardware's locked-Seed LED: a 2 s triangle between 1/4 and full.
    float seed_pulse() const
    {
        const int ms = (int)(now_ms() & 2047) >> 2;
        const int tri = ms >= 256 ? 511 - ms : ms;
        return ((tri * 3 >> 2) + 64) / 255.0f;
    }

    // Redraw for the LEDs that move on their own, only when they change.
    void uiIdle() override
    {
        const g2_shared* sh = g2_shared_of(getPluginInstancePointer());
        if (sh && sh->input_peak.load(std::memory_order_relaxed) >= 1.0f)
            clip_ms = now_ms();
        const float red = clip_ms > 0 && now_ms() - clip_ms < 500 ? 1.0f : 0.0f;
        float state[4] = {
            // Input level in dB / 40, so quiet changes redraw too.
            sh ? log10f(std::max(sh->input_peak.load(std::memory_order_relaxed), 1e-5f)) * 0.5f : 0.0f,
            sh ? sh->reserve.load(std::memory_order_relaxed) : 1.0f,
            values[G2_SEED_LOCK] > 0.5f && values[G2_SEED] <= 0.5f ? seed_pulse() : 0.0f,
            red,
        };
        bool changed = false;
        for (int i = 0; i < 4; ++i) {
            if (fabsf(state[i] - idle_state[i]) > 0.004f) {
                idle_state[i] = state[i];
                changed = true;
            }
        }
        if (changed)
            repaint();
    }
    float idle_state[4] = { -1.0f, -1.0f, -1.0f, -1.0f };

    bool synced() const { return values[G2_TIME_SYNC] > 0.5f; }

    // Note values at the host's tempo. Unsynced, they set the knob for
    // today's tempo, as far back as the recording goes; synced, they
    // pick the note value, which follows the tempo.
    void add_time_divisions()
    {
        const int q = (int)values[G2_QUALITY];
        const float beat = 60.0f / host_bpm();
        const float max = g2_time_seconds(q, 1.0f);
        int n = 0;
        for (int i = 0; i < G2_DIVISION_COUNT && n < G2_MENU_LABELS; ++i) {
            const float sec = g2_divisions[i].beats * beat;
            const float k = synced() ? g2_division_knob(i) : g2_time_knob(q, sec);
            if (k < 0.0f || (synced() && sec > max))
                continue;
            if (sec < 1.0f)
                snprintf(menu_labels[n], sizeof(menu_labels[n]), "%s back  (%.0f ms)", g2_divisions[i].name, sec * 1000.0f);
            else
                snprintf(menu_labels[n], sizeof(menu_labels[n]), "%s back  (%.2f s)", g2_divisions[i].name, sec);
            mb_menu_add(&menu, menu_labels[n++], k);
        }
        mb_menu_add(&menu, NULL, 0.0f);
    }

    // The positions where a knob does something special.
    void add_special_positions(int param)
    {
        switch (param) {
        case G2_TIME:
            if ((synced() && time_is_buffer_position()) || delay_mode()) {
                return;
            } else if (values[G2_MODE] < 0.5f) {
                mb_menu_add(&menu, "Newest audio (fully left)", 0.0f);
                mb_menu_add(&menu, "Oldest audio (fully right)", 1.0f);
            } else {
                mb_menu_add(&menu, "First wave (fully left)", 0.0f);
                mb_menu_add(&menu, "Last wave (fully right)", 1.0f);
            }
            break;
        case G2_SIZE:
            if (values[G2_MODE] < 0.5f)
                mb_menu_add(&menu, "Delay mode (fully right)", 1.0f);
            mb_menu_add(&menu, "Longest grains, forward", 0.975f);
            mb_menu_add(&menu, "Shortest grains (one third)", 1.0f / 3.0f + 0.0005f);
            mb_menu_add(&menu, "Longest grains, reversed (fully left)", 0.0f);
            break;
        case G2_DENSITY:
            if (delay_mode() && synced()) {
                // The clocked delay: noon and the notches right of it,
                // each note value once (left of noon repeats them).
                const float bpm = host_bpm();
                const float clock = g2_delay_clock_beats(bpm);
                const int n = std::max(1, g2_delay_multiple_at(values[G2_TIME]));
                int count = 0;
                for (int i = 4; i < G2_DELAY_NOTCH_COUNT && count < G2_MENU_LABELS; ++i, ++count) {
                    const float base = clock * g2_delay_ratio_at(g2_delay_notches[i]);
                    char a[32], b[32];
                    g2_note_name(base, a, sizeof(a));
                    if (n == 1)
                        snprintf(menu_labels[count], sizeof(menu_labels[count]), "%s  (%.0f ms)",
                                 a, base * 60000.0f / bpm);
                    else
                        snprintf(menu_labels[count], sizeof(menu_labels[count]), "%s  x%d = %s  (%.0f ms)",
                                 a, n, g2_note_name(base * n, b, sizeof(b)), base * n * 60000.0f / bpm);
                    mb_menu_add(&menu, menu_labels[count], g2_delay_notches[i]);
                }
                break;
            } else if (delay_mode()) {
                mb_menu_add(&menu, "Longest delay (noon)", 0.5f);
                break;
            }
            mb_menu_add(&menu, "Fastest random grains (fully right)", 1.0f);
            mb_menu_add(&menu, "No grains (noon)", 0.5f);
            mb_menu_add(&menu, "Fastest regular grains (fully left)", 0.0f);
            break;
        case G2_TIME_AMOUNT:
        case G2_SIZE_AMOUNT:
        case G2_SHAPE_AMOUNT:
        case G2_PITCH_AMOUNT:
            mb_menu_add(&menu, "Full CV (fully right)", 1.0f);
            mb_menu_add(&menu, "Off (noon)", 0.5f);
            mb_menu_add(&menu, "Most random (fully left)", 0.0f);
            break;
        case G2_DRY_WET:
            mb_menu_add(&menu, "Wet only (fully right)", 1.0f);
            mb_menu_add(&menu, "Even mix (noon)", 0.5f);
            mb_menu_add(&menu, "Dry only (fully left)", 0.0f);
            break;
        case G2_FEEDBACK:
        case G2_REVERB:
            mb_menu_add(&menu, "Full (fully right)", 1.0f);
            mb_menu_add(&menu, "Off (fully left)", 0.0f);
            break;
        default:
            return;
        }
        mb_menu_add(&menu, NULL, 0.0f);
    }

    void open_cog_menu(float px, float py)
    {
        mb_menu_clear(&menu, G2_MENU_COG);
        mb_midi_mode_add(&menu, &g2_midi, values, midi_labels);
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, G2_PANEL_W, G2_PANEL_H, 6.5f);
        hovered = NULL;
        cog_hover = false;
    }

    // A MIDI mode from the cog menu: sets the switches.
    void set_midi_mode(int mode)
    {
        int p[5];
        float pv[5];
        const int n = mb_midi_mode_values(&g2_midi, mode, p, pv);
        for (int k = 0; k < n; ++k)
            tap_param(p[k], pv[k]);
    }

    void menu_chosen(int i)
    {
        if (menu.tag == G2_MENU_COG && mb_midi_mode_item(menu.values[i]) >= 0)
            set_midi_mode(mb_midi_mode_item(menu.values[i]));
        else if (menu.tag == G2_MENU_QUALITY)
            tap_param(G2_QUALITY, menu.values[i]);
        else
            tap_param(menu_param, menu.values[i]);
    }

private:
    static float default_value(int param)
    {
        switch (param) {
        case G2_DENSITY: return 0.75f;
        case G2_FEEDBACK:
        case G2_REVERB: return 0.0f;
        case G2_INPUT_GAIN: return 0.0f;
        case G2_MIDI_PITCH: case G2_MIDI_SEED: case G2_TIME_SYNC: return 0.0f;
        case G2_ASSIGN_CV: case G2_TIME_CV: case G2_SIZE_CV: case G2_SHAPE_CV:
        case G2_PITCH_CV: case G2_DENSITY_CV: case G2_FREEZE_GATE: case G2_SEED_GATE:
            return 0.0f;    // unplugged
        default: return 0.5f;
        }
    }

    float values[G2_PARAM_COUNT];
    FontId font = -1;
    FontId font_bold = -1;
    NanoImage logo;

    const g2_control* hovered = NULL;
    const g2_control* pressed = NULL;
    const g2_control* dragging = NULL;
    bool hover_mode = false;
    float drag_y = 0.0f;
    float drag_value = 0.0f;
    const g2_control* last_click = NULL;
    uint32_t last_click_ms = 0;

    bool seed_down = false;

    mb_menu menu = {};
    mb_screws screws;
    enum { G2_MENU_LABELS = 16 };
    char menu_labels[G2_MENU_LABELS][48];
    int menu_param = 0;
    bool menu_swallow_release = false;
    bool cog_hover = false;
    char midi_labels[MB_MIDI_MODE_COUNT][48];

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Granular2UI)
};

UI* createUI() { return new Granular2UI(); }

END_NAMESPACE_DISTRHO
