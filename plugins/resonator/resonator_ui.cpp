// Resonator panel.
//
// Laid out like the Rings front panel: every control sits at the
// position of its hole in Mutable's panel drawing
// (rings/hardware_design/panel/rings.ai), in points from the panel's
// top-left corner. The drawing is ours, made to look like the module
// (the rosettes and the legend icons are our own); none of Mutable's
// artwork or names are used.
//
// Everything is drawn in panel points and scaled to the window, so the
// panel can be resized freely.

#include "DistrhoUI.hpp"

#include "resonator_params.h"
#include "fish_logo_png.h"
#include "font_bold_ttf.h"
#include "font_regular_ttf.h"
#include "mb_hint.h"
#include "mb_menu.h"

#include <math.h>
#include <chrono>
#include <stdio.h>

START_NAMESPACE_DISTRHO

static const float RS_PANEL_W = 200.69f;
static const float RS_PANEL_H = 364.25f;
static const float RS_UI_SCALE = 2.3f;

enum rs_kind {
    RS_KNOB_LARGE,
    RS_KNOB_MEDIUM,
    RS_KNOB_SMALL,
    RS_BUTTON,          // Polyphony or Model
    RS_LED,             // 0 polyphony, 1 model
    RS_JACK,
    RS_INPUT_JACK,      // IN: steps Auto, Patched, Unplugged
    RS_VALUE_BOX,
    RS_LIT_LABEL,
};

struct rs_control {
    rs_kind kind;
    int param;
    float x, y;
    float r;
    const char* hint;
};

static const float RS_STRIP_Y = 336.0f;
static const float RS_RULE_Y = 346.0f;
static const float RS_BOX_HALF = 18.0f;

static const float RS_ATT_Y = 228.09f;
static const float RS_CV_Y = 272.93f;
static const float RS_JACK_Y = 314.24f;
static const float RS_X[5] = { 26.67f, 63.46f, 100.25f, 137.04f, 173.83f };

static const float RS_R_MED = 12.5f;
static const float RS_R_BIG = 17.0f;
static const float RS_R_SMALL = 7.6f;
static const float RS_R_JACK = 8.2f;

static const rs_control rs_controls[] = {
    { RS_BUTTON, RS_POLYPHONY, 21.20f, 45.61f, 6.6f, NULL },
    { RS_LED,    0,            39.12f, 45.61f, 3.8f, NULL },
    { RS_LED,    1,           161.36f, 45.61f, 3.8f, NULL },
    { RS_BUTTON, RS_MODEL,    179.32f, 45.61f, 6.6f, NULL },

    { RS_KNOB_LARGE,  RS_FREQUENCY,   53.58f,  94.55f, RS_R_BIG, "Frequency" },
    { RS_KNOB_LARGE,  RS_STRUCTURE,  146.95f,  94.55f, RS_R_BIG, "Structure" },
    { RS_KNOB_MEDIUM, RS_BRIGHTNESS,  32.89f, 171.51f, RS_R_MED, "Brightness" },
    { RS_KNOB_MEDIUM, RS_DAMPING,    100.24f, 171.51f, RS_R_MED, "Damping" },
    { RS_KNOB_MEDIUM, RS_POSITION,   167.59f, 171.51f, RS_R_MED, "Position" },

    { RS_KNOB_SMALL, RS_BRIGHTNESS_AMT, 26.67f,  RS_ATT_Y, RS_R_SMALL, "Brightness attenuverter" },
    { RS_KNOB_SMALL, RS_FREQUENCY_AMT,  63.46f,  RS_ATT_Y, RS_R_SMALL, "FM attenuverter (quartic: fine near noon)" },
    { RS_KNOB_SMALL, RS_DAMPING_AMT,    100.25f, RS_ATT_Y, RS_R_SMALL, "Damping attenuverter" },
    { RS_KNOB_SMALL, RS_STRUCTURE_AMT,  137.04f, RS_ATT_Y, RS_R_SMALL, "Structure attenuverter" },
    { RS_KNOB_SMALL, RS_POSITION_AMT,   173.83f, RS_ATT_Y, RS_R_SMALL, "Position attenuverter" },

    { RS_JACK, RS_BRIGHTNESS_CV, 26.67f,  RS_CV_Y, RS_R_JACK, "Brightness CV" },
    { RS_JACK, RS_FREQUENCY_CV,  63.46f,  RS_CV_Y, RS_R_JACK, "FM CV (through the FM attenuverter)" },
    { RS_JACK, RS_DAMPING_CV,    100.25f, RS_CV_Y, RS_R_JACK, "Damping CV" },
    { RS_JACK, RS_STRUCTURE_CV,  137.04f, RS_CV_Y, RS_R_JACK, "Structure CV" },
    { RS_JACK, RS_POSITION_CV,   173.83f, RS_CV_Y, RS_R_JACK, "Position CV" },

    { RS_JACK, RS_STRUM_CV,   26.66f, RS_JACK_Y, RS_R_JACK, "Strum (rising edge above 1 V); unplugged, Rings strums on input onsets or note changes" },
    { RS_JACK, RS_VOCT_CV,    63.45f, RS_JACK_Y, RS_R_JACK, "V/Oct CV, 1 V/oct, added to the MIDI note" },
    { RS_INPUT_JACK, RS_INPUT_MODE, 100.24f, RS_JACK_Y, RS_R_JACK, NULL },
    // Output section, where the ODD and EVEN jacks are.
    { RS_KNOB_SMALL, RS_STEREO, 137.03f, RS_JACK_Y, RS_R_SMALL, "Stereo" },
    { RS_KNOB_SMALL, RS_VOLUME, 173.81f, RS_JACK_Y, RS_R_SMALL, "Volume" },

    { RS_LIT_LABEL, RS_MIDI_STRUM, 26.66f, 327.6f, 7.0f, "MIDI notes strum (off: Strum is only its jack; a new note still strums when Strum is unplugged)" },

    { RS_VALUE_BOX, RS_INPUT_GAIN,   45.0f, RS_STRIP_Y, RS_BOX_HALF, "Input gain, for the IN jack (the audio input, summed to mono)" },
    { RS_VALUE_BOX, RS_STRING_SYNTH, 155.0f, RS_STRIP_Y, RS_BOX_HALF, "String synth: the hardware's easter egg, a polyphonic string synth with effects (the Model button picks the effect)" },
};

static const int RS_CONTROL_COUNT = (int)(sizeof(rs_controls) / sizeof(rs_controls[0]));

static const Color RS_INK(35, 31, 32);
static const Color RS_GREEN(60, 220, 70);
static const Color RS_YELLOW(255, 196, 30);
static const Color RS_RED(250, 40, 30);

static const float RS_KNOB_ANGLE = 150.0f * (float)M_PI / 180.0f;

// Where Structure sounds in tune, by model, as Structure ranges (knob
// positions). First guesses from the firmware's tables and renders: see
// docs/resonator.md. RS_ZONE_TUNE: the note is in tune (a harmonic
// spectrum on the note). RS_ZONE_OCTAVE: in tune, but heard octaves
// away (the label says where).
enum { RS_ZONE_TUNE, RS_ZONE_OCTAVE };

struct rs_zone {
    float lo, hi;
    int kind;
    const char* label;
};

// Modal: no stiffness at 0.25..0.30 (within 5 cents 0.245..0.32);
// partial islands where the stretched partials land on harmonics again.
static const rs_zone rs_zones_modal[] = {
    { 0.245f, 0.32f, RS_ZONE_TUNE, NULL },
    { 0.809f, 0.814f, RS_ZONE_TUNE, NULL },    // partials 1, 3, 6, 10
    { 0.900f, 0.928f, RS_ZONE_OCTAVE, "+2 oct" },  // 1, 4, 9, 16: the 4th is loudest when bright
    { 0.969f, 0.973f, RS_ZONE_TUNE, NULL },    // 1, 5, 12, 22
};
// Strings: no dispersion at 0.24..0.26; the curved bridge drifts slowly
// below, the allpass sharpens quickly above.
static const rs_zone rs_zones_string[] = {
    { 0.18f, 0.27f, RS_ZONE_TUNE, NULL },
};
// Sympathetic strings: every string within 5 cents of an octave or fifth
// of the note (Squash's plateaus), by polyphony.
static const rs_zone rs_zones_symp1[] = {
    { 0.095f, 0.176f, RS_ZONE_TUNE, NULL }, { 0.245f, 0.273f, RS_ZONE_TUNE, NULL },
    { 0.333f, 0.341f, RS_ZONE_TUNE, NULL }, { 0.396f, 0.418f, RS_ZONE_TUNE, NULL },
    { 0.467f, 0.483f, RS_ZONE_TUNE, NULL }, { 0.517f, 0.534f, RS_ZONE_TUNE, NULL },
    { 0.615f, 0.628f, RS_ZONE_TUNE, NULL }, { 0.692f, 0.712f, RS_ZONE_TUNE, NULL },
    { 0.753f, 0.769f, RS_ZONE_TUNE, NULL }, { 0.802f, 0.831f, RS_ZONE_TUNE, NULL },
    { 0.945f, 1.0f, RS_ZONE_TUNE, NULL },
};
static const rs_zone rs_zones_symp2[] = {
    { 0.095f, 0.176f, RS_ZONE_TUNE, NULL }, { 0.230f, 0.341f, RS_ZONE_TUNE, NULL },
    { 0.396f, 0.483f, RS_ZONE_TUNE, NULL }, { 0.517f, 0.534f, RS_ZONE_TUNE, NULL },
    { 0.573f, 0.628f, RS_ZONE_TUNE, NULL }, { 0.658f, 0.712f, RS_ZONE_TUNE, NULL },
    { 0.753f, 0.769f, RS_ZONE_TUNE, NULL }, { 0.802f, 0.892f, RS_ZONE_TUNE, NULL },
    { 0.945f, 1.0f, RS_ZONE_TUNE, NULL },
};
static const rs_zone rs_zones_symp4[] = {   // 3 and 4 voices
    { 0.095f, 0.199f, RS_ZONE_TUNE, NULL }, { 0.230f, 0.341f, RS_ZONE_TUNE, NULL },
    { 0.374f, 0.483f, RS_ZONE_TUNE, NULL }, { 0.517f, 0.628f, RS_ZONE_TUNE, NULL },
    { 0.658f, 0.769f, RS_ZONE_TUNE, NULL }, { 0.802f, 0.913f, RS_ZONE_TUNE, NULL },
    { 0.945f, 1.0f, RS_ZONE_TUNE, NULL },
};
// FM: the ratio quantizer's flat steps at whole-number ratios
// (lut_fm_frequency_quantizer, 128 steps), and the 0.5 and 2.25 steps,
// harmonic an octave and two octaves down.
static const rs_zone rs_zones_fm[] = {
    { 0.0f, 0.016f, RS_ZONE_OCTAVE, "-1 oct" },
    { 0.227f, 0.242f, RS_ZONE_TUNE, NULL },    // 1:1
    { 0.461f, 0.477f, RS_ZONE_TUNE, NULL },    // 2:1
    { 0.531f, 0.547f, RS_ZONE_OCTAVE, "-2 oct" },  // 9:4
    { 0.641f, 0.656f, RS_ZONE_TUNE, NULL },    // 3:1
    { 0.742f, 0.758f, RS_ZONE_TUNE, NULL },    // 4:1
    { 0.844f, 0.859f, RS_ZONE_TUNE, NULL },    // 5:1
    { 0.969f, 1.0f, RS_ZONE_TUNE, NULL },      // 8:1
};
// Quantized chords: always in tune.
static const rs_zone rs_zones_all[] = {
    { 0.0f, 1.0f, RS_ZONE_TUNE, NULL },
};

// What the knobs do, by model (and for the string synth).
struct rs_model_help { const char* structure; const char* brightness; const char* damping; const char* position; };
static const rs_model_help rs_help[RS_MODEL_COUNT + 1] = {
    { "inharmonicity: harmonic, to bells and metal", "brightness: dark wood to glass", "decay time", "excitation point" },
    { "the intervals the sympathetic strings are tuned to", "brightness", "decay time", "excitation point" },
    { "the string's stiffness: noon is pure, around it inharmonic", "brightness", "decay time", "excitation point" },
    { "frequency ratio", "FM index", "decay time", "feedback" },
    { "chord", "brightness", "decay time", "excitation point" },
    { "the string's stiffness", "brightness", "decay time and reverb", "excitation point" },
    { "chord", "registration (which organ stops)", "envelope: percussive to slow (fully right: a drone)", "effect amount" },
};

class ResonatorUI : public UI {
public:
    ResonatorUI()
        : UI((uint)(RS_PANEL_W * RS_UI_SCALE), (uint)(RS_PANEL_H * RS_UI_SCALE))
    {
        for (int i = 0; i < RS_PARAM_COUNT; ++i)
            values[i] = default_value(i);
        font_bold = createFontFromMemory("bold", rs_font_bold_ttf, rs_font_bold_ttf_size, false);
        font = createFontFromMemory("regular", rs_font_regular_ttf, rs_font_regular_ttf_size, false);
        logo = createImageFromMemory((const uchar*)rs_fish_logo_png,
                                     rs_fish_logo_png_size, IMAGE_GENERATE_MIPMAPS);

        const double scale = getScaleFactor();
        const uint w = (uint)(RS_PANEL_W * RS_UI_SCALE * scale);
        const uint h = (uint)(RS_PANEL_H * RS_UI_SCALE * scale);
        setGeometryConstraints((uint)(RS_PANEL_W * 1.2f * scale),
                               (uint)(RS_PANEL_H * 1.2f * scale), true, false);
        if (scale != 1.0)
            setSize(w, h);
    }

protected:
    void parameterChanged(uint32_t index, float value) override
    {
        if (index < RS_PARAM_COUNT) {
            values[index] = value;
            repaint();
        }
    }

    void onNanoDisplay() override
    {
        const float s = getWidth() / RS_PANEL_W;
        save();
        scale(s, s);
        if (font >= 0)
            fontFaceId(font);
        draw_panel();
        draw_markings();
        draw_tuning_marks();
        draw_settings_button();
        for (int i = 0; i < RS_CONTROL_COUNT; ++i)
            draw_control(&rs_controls[i]);
        draw_hint();
        restore();
        if (font >= 0)
            fontFaceId(font);
        mb_menu_draw(&menu, this, s);
    }

    void draw_panel()
    {
        beginPath();
        rect(0, 0, RS_PANEL_W, RS_PANEL_H);
        fillPaint(linearGradient(0, 0, 0, RS_PANEL_H, Color(240, 240, 238), Color(226, 226, 224)));
        fill();

        const float holes[4][2] = { { 21.30f, 8.41f }, { 179.46f, 8.41f },
                                    { 21.30f, 354.98f }, { 179.46f, 354.98f } };
        for (int i = 0; i < 4; ++i) {
            beginPath();
            circle(holes[i][0], holes[i][1], 3.4f);
            fillColor(Color(20, 20, 20));
            fill();
        }

        beginPath();
        rect(0, 21.5f, RS_PANEL_W, 8.0f);
        fillColor(Color(214, 214, 212));
        fill();
        strokeColor(Color(244, 244, 242));
        strokeWidth(0.6f);
        beginPath();
        for (float x = -4.0f; x < RS_PANEL_W + 4.0f; x += 8.0f) {
            moveTo(x, 25.5f);
            lineTo(x + 4.0f, 22.5f);
            lineTo(x + 8.0f, 25.5f);
            lineTo(x + 4.0f, 28.5f);
            closePath();
        }
        stroke();

        fillColor(RS_INK);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fontSize(13.0f);
        text(RS_PANEL_W * 0.5f, 12.5f, "Resonator", NULL);

        beginPath();
        rect(8.0f, RS_RULE_Y, RS_PANEL_W - 16.0f, 1.2f);
        fillColor(Color(196, 196, 194));
        fill();
        draw_logo(60.0f, 350.0f, 14.0f);
        fillColor(RS_INK);
        fontSize(8.0f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        text(77.0f, 355.0f, "Little Fish Audio", NULL);

        // The output block.
        beginPath();
        roundedRect(122.4f, 289.5f, 72.6f, 39.0f, 3.0f);
        fillColor(Color(100, 98, 99));
        fill();

        draw_rosette(53.58f, 94.55f);
        draw_rosette(146.95f, 94.55f);
    }

    void draw_rosette(float x, float y)
    {
        const Color line(206, 206, 204);
        strokeColor(line);
        strokeWidth(0.5f);
        for (int ring = 0; ring < 2; ++ring) {
            const int n = ring ? 20 : 14;
            const float r0 = ring ? 24.0f : 20.0f;
            const float len = ring ? 5.0f : 4.0f;
            for (int i = 0; i < n; ++i) {
                const float a = (i + 0.5f * ring) * 2.0f * (float)M_PI / n;
                save();
                translate(x + sinf(a) * (r0 + len * 0.5f), y - cosf(a) * (r0 + len * 0.5f));
                rotate(a);
                beginPath();
                ellipse(0.0f, 0.0f, len * 0.22f, len * 0.5f);
                stroke();
                restore();
            }
        }
        beginPath();
        circle(x, y, 30.5f);
        stroke();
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

    void label(float x, float y, const char* t, float size = 7.6f, Color c = RS_INK)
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
        fillColor(RS_INK);
        for (int i = 0; i <= n; ++i) {
            const float t = n ? (float)i / n : 0.0f;
            beginPath();
            circle(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 0.45f);
            fill();
        }
    }

    void dotted_curve(float x0, float y0, float x1, float y1)
    {
        const int n = 12;
        float px = x0, py = y0;
        for (int i = 1; i <= n; ++i) {
            const float t = (float)i / n;
            const float ease = t * t * (3.0f - 2.0f * t);
            const float x = x0 + (x1 - x0) * ease, y = y0 + (y1 - y0) * t;
            dotted(px, py, x, y);
            px = x;
            py = y;
        }
    }

    // The legend beside the LEDs: our own little icons in the LED's
    // colours. Polyphony: one, two, four dots. Model: rings (modal),
    // bars (sympathetic strings), a plucked string.
    void legend_disc(float x, float y, Color c)
    {
        beginPath();
        circle(x, y, 3.6f);
        fillColor(c);
        fill();
    }

    void draw_legend()
    {
        const float y = 45.61f;
        const Color w(255, 255, 255);
        legend_disc(51.8f, y, RS_GREEN);
        beginPath(); circle(51.8f, y, 0.9f); fillColor(w); fill();
        legend_disc(62.6f, y, RS_YELLOW);
        beginPath(); circle(61.5f, y, 0.8f); circle(63.7f, y, 0.8f); fillColor(w); fill();
        legend_disc(74.9f, y, RS_RED);
        beginPath();
        circle(73.8f, y - 1.1f, 0.7f); circle(76.0f, y - 1.1f, 0.7f);
        circle(73.8f, y + 1.1f, 0.7f); circle(76.0f, y + 1.1f, 0.7f);
        fillColor(w); fill();

        legend_disc(126.0f, y, RS_GREEN);
        strokeColor(w);
        strokeWidth(0.5f);
        beginPath(); circle(126.0f, y, 1.0f); circle(126.0f, y, 2.2f); stroke();
        legend_disc(136.8f, y, RS_YELLOW);
        beginPath();
        for (int i = -1; i <= 1; ++i) {
            moveTo(136.8f + i * 1.2f, y - 2.0f);
            lineTo(136.8f + i * 1.2f, y + 2.0f);
        }
        stroke();
        legend_disc(147.6f, y, RS_RED);
        beginPath();
        moveTo(147.6f, y - 2.4f);
        bezierTo(149.0f, y - 0.8f, 149.0f, y + 0.8f, 147.6f, y + 2.4f);
        moveTo(147.6f, y - 2.4f);
        bezierTo(146.2f, y - 0.8f, 146.2f, y + 0.8f, 147.6f, y + 2.4f);
        stroke();

        dotted(28.5f, y, 34.5f, y);
        dotted(166.0f, y, 172.0f, y);
    }

    // The settings button, right of the title.
    static constexpr float RS_GEAR_X = 191.0f;
    static constexpr float RS_GEAR_Y = 12.5f;
    static constexpr float RS_GEAR_R = 4.2f;

    void draw_settings_button()
    {
        const Color c = settings_hover ? RS_INK : Color(120, 120, 118);
        save();
        translate(RS_GEAR_X, RS_GEAR_Y);
        beginPath();
        for (int i = 0; i < 8; ++i) {
            save();
            rotate(i * (float)M_PI / 4.0f);
            rect(-0.9f, -RS_GEAR_R, 1.8f, 1.6f);
            restore();
        }
        circle(0, 0, RS_GEAR_R - 1.0f);
        fillColor(c);
        fill();
        beginPath();
        circle(0, 0, 1.3f);
        fillColor(Color(240, 240, 238));
        fill();
        restore();
    }

    bool over_settings(float px, float py) const
    {
        const float dx = px - RS_GEAR_X, dy = py - RS_GEAR_Y;
        return dx * dx + dy * dy <= (RS_GEAR_R + 1.5f) * (RS_GEAR_R + 1.5f);
    }

    void open_settings(float px, float py)
    {
        mb_menu_clear(&menu, 1);
        const bool tune = values[RS_MARKS_TUNE] > 0.5f;
        const bool oct = values[RS_MARKS_OCTAVE] > 0.5f;
        mb_menu_add(&menu, tune ? "Hide in-tune marks (Structure)" : "Show in-tune marks (Structure)",
                    (float)RS_MARKS_TUNE);
        mb_menu_add(&menu, oct ? "Hide octave marks (Structure)" : "Show octave marks (Structure)",
                    (float)RS_MARKS_OCTAVE);
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, RS_PANEL_W, RS_PANEL_H, 5.6f);
        hovered = NULL;
    }

    // Arcs outside Structure's rosette where it sounds in tune for the
    // current model (and polyphony): green in tune, blue octaves away.
    void draw_tuning_marks()
    {
        const bool tune = values[RS_MARKS_TUNE] > 0.5f;
        const bool oct = values[RS_MARKS_OCTAVE] > 0.5f;
        if ((!tune && !oct) || values[RS_STRING_SYNTH] > 0.5f)
            return;
        const rs_zone* z = NULL;
        int n = 0;
        const int poly = (int)values[RS_POLYPHONY];
        switch ((int)values[RS_MODEL]) {
        case 0: z = rs_zones_modal; n = (int)(sizeof(rs_zones_modal) / sizeof(rs_zone)); break;
        case 1:
            if (poly <= 1) { z = rs_zones_symp1; n = (int)(sizeof(rs_zones_symp1) / sizeof(rs_zone)); }
            else if (poly == 2) { z = rs_zones_symp2; n = (int)(sizeof(rs_zones_symp2) / sizeof(rs_zone)); }
            else { z = rs_zones_symp4; n = (int)(sizeof(rs_zones_symp4) / sizeof(rs_zone)); }
            break;
        case 2:
        case 5: z = rs_zones_string; n = (int)(sizeof(rs_zones_string) / sizeof(rs_zone)); break;
        case 3: z = rs_zones_fm; n = (int)(sizeof(rs_zones_fm) / sizeof(rs_zone)); break;
        case 4: z = rs_zones_all; n = 1; break;
        }
        const float cx = 146.95f, cy = 94.55f, r = 31.0f;
        const float min_arc = 0.012f;   // keep narrow zones visible
        for (int i = 0; i < n; ++i) {
            const bool is_oct = z[i].kind == RS_ZONE_OCTAVE;
            if (is_oct ? !oct : !tune)
                continue;
            float lo = z[i].lo, hi = z[i].hi;
            if (hi - lo < min_arc) {
                const float m = 0.5f * (lo + hi);
                lo = m - 0.5f * min_arc;
                hi = m + 0.5f * min_arc;
            }
            const float a0 = knob_angle(lo) - (float)M_PI * 0.5f;
            const float a1 = knob_angle(hi) - (float)M_PI * 0.5f;
            const Color col = is_oct ? Color(40, 120, 230) : Color(40, 175, 70);
            // A faint wedge from the knob out to the arc, to line up with.
            beginPath();
            arc(cx, cy, r, a0, a1, CW);
            arc(cx, cy, 17.0f, a1, a0, CCW);
            closePath();
            fillColor(is_oct ? Color(40, 120, 230, 0.16f) : Color(40, 175, 70, 0.16f));
            fill();
            beginPath();
            arc(cx, cy, r, a0, a1, CW);
            strokeColor(col);
            strokeWidth(1.6f);
            lineCap(ROUND);
            stroke();
            if (z[i].label) {
                const float am = 0.5f * (a0 + a1);
                label(cx + cosf(am) * (r + 5.0f), cy + sinf(am) * (r + 5.0f), z[i].label, 3.6f, col);
            }
        }
        lineCap(BUTT);
    }

    void draw_markings()
    {
        draw_legend();
        label(53.58f, 131.0f, "FREQUENCY");
        label(146.95f, 131.0f, "STRUCTURE");
        label(32.89f, 201.5f, "BRIGHTNESS");
        label(100.24f, 201.5f, "DAMPING");
        label(167.59f, 201.5f, "POSITION");
        for (int i = 0; i < 5; ++i) {
            label(RS_X[i] - 8.0f, 215.0f, "\xe2\x88\x92", 6.0f);
            label(RS_X[i] + 8.0f, 215.0f, "+", 6.0f);
            beginPath();
            rect(RS_X[i] - 0.5f, 211.5f, 1.0f, 6.0f);
            fillColor(RS_INK);
            fill();
            dotted(RS_X[i], 238.5f, RS_X[i], 262.0f);
        }
        dotted_curve(53.58f, 137.0f, 63.46f, 217.0f);
        dotted_curve(146.95f, 137.0f, 137.04f, 217.0f);

        label(26.66f, 297.0f, "STRUM", 7.0f);
        label(63.45f, 297.0f, "V/OCT", 7.0f);
        label(100.24f, 297.0f, "IN", 7.0f);
        label(137.03f, 297.0f, "STEREO", 6.4f, Color(240, 240, 240));
        label(173.81f, 297.0f, "VOLUME", 6.4f, Color(240, 240, 240));
    }

    void draw_control(const rs_control* c)
    {
        switch (c->kind) {
        case RS_KNOB_LARGE:
            draw_big_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case RS_KNOB_MEDIUM:
            draw_capped_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case RS_KNOB_SMALL:
            draw_small_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case RS_BUTTON:
            draw_black_button(c->x, c->y, c->r, pressed == c);
            break;
        case RS_LED:
            draw_status_led(c);
            break;
        case RS_JACK:
            draw_jack(c->x, c->y, c->r);
            draw_voltage(c, values[c->param]);
            break;
        case RS_INPUT_JACK: {
            draw_jack(c->x, c->y, c->r);
            const int mode = input_mode();
            const rs_shared* sh = shared();
            const bool live = mode == RS_INPUT_PATCHED
                || (mode == RS_INPUT_AUTO && sh && sh->input_patched.load(std::memory_order_relaxed));
            if (live)
                draw_plug(c, Color(226, 118, 0), mode == RS_INPUT_AUTO ? 0.6f : 1.0f);
            static const char* names[RS_INPUT_MODE_COUNT] = { "AUTO", "IN", "EXCITER" };
            label(c->x, 327.6f, names[mode], 4.2f, Color(226, 118, 0));
            break;
        }
        case RS_LIT_LABEL: {
            const bool on = values[c->param] > 0.5f;
            const Color lit(226, 118, 0);
            if (on) {
                beginPath();
                roundedRect(c->x - c->r - 2.0f, c->y - 3.0f, c->r * 2.0f + 4.0f, 6.0f, 3.0f);
                fillPaint(radialGradient(c->x, c->y, 1.5f, c->r + 2.0f,
                                         Color(255, 190, 60, 55), Color(255, 190, 60, 0)));
                fill();
            }
            label(c->x, c->y, "MIDI", 4.2f, on ? lit : Color(168, 168, 166));
            break;
        }
        case RS_VALUE_BOX:
            draw_value_box(c);
            break;
        }
    }

    void draw_value_box(const rs_control* c)
    {
        char t[32];
        const float v = values[c->param];
        bool lit = false;
        if (c->param == RS_INPUT_GAIN) {
            snprintf(t, sizeof(t), "INPUT %+.1f dB", v);
        } else {
            snprintf(t, sizeof(t), "STRING SYNTH");
            lit = v > 0.5f;
        }
        beginPath();
        roundedRect(c->x - c->r, c->y - 3.2f, c->r * 2.0f, 6.4f, 1.5f);
        if (lit)
            fillColor(Color(60, 40, 70));
        else
            fillColor(dragging == c ? Color(190, 190, 188) : Color(208, 208, 206));
        fill();
        fontFaceId(font_bold);
        fontSize(4.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(lit ? Color(255, 120, 90) : RS_INK);
        text(c->x, c->y + 0.2f, t, NULL);
        fontFaceId(font);
    }

    static float knob_angle(float v) { return (2.0f * v - 1.0f) * RS_KNOB_ANGLE; }

    void draw_capped_knob(float x, float y, float r, float v)
    {
        beginPath();
        circle(x + 0.6f, y + 1.2f, r);
        fillColor(Color(0, 0, 0, 60));
        fill();
        beginPath();
        circle(x, y, r);
        fillPaint(radialGradient(x, y - r * 0.3f, r * 0.2f, r, Color(60, 60, 62), Color(18, 18, 20)));
        fill();
        strokeColor(Color(70, 70, 72));
        strokeWidth(r * 0.05f);
        for (int i = 0; i < 24; ++i) {
            const float a = i * 2.0f * (float)M_PI / 24.0f;
            beginPath();
            moveTo(x + sinf(a) * r * 0.80f, y - cosf(a) * r * 0.80f);
            lineTo(x + sinf(a) * r * 0.92f, y - cosf(a) * r * 0.92f);
            stroke();
        }
        const float cr = r * 0.62f;
        beginPath();
        circle(x, y, cr);
        fillPaint(radialGradient(x - cr * 0.2f, y - cr * 0.3f, cr * 0.1f, cr,
                                 Color(255, 255, 255), Color(222, 222, 220)));
        fill();
        save();
        translate(x, y);
        rotate(knob_angle(v));
        beginPath();
        roundedRect(-r * 0.11f, -r * 0.98f, r * 0.22f, r * 0.45f, r * 0.08f);
        fillColor(Color(246, 246, 244));
        fill();
        restore();
    }

    void draw_big_knob(float x, float y, float r, float v)
    {
        beginPath();
        circle(x + 0.8f, y + 1.6f, r);
        fillColor(Color(0, 0, 0, 60));
        fill();
        beginPath();
        circle(x, y, r);
        fillPaint(radialGradient(x, y - r * 0.4f, r * 0.15f, r, Color(70, 70, 72), Color(14, 14, 16)));
        fill();
        beginPath();
        circle(x, y, r * 0.72f);
        strokeColor(Color(48, 48, 50));
        strokeWidth(0.8f);
        stroke();
        save();
        translate(x, y);
        rotate(knob_angle(v));
        beginPath();
        roundedRect(-r * 0.06f, -r * 0.96f, r * 0.12f, r * 0.55f, r * 0.04f);
        fillColor(Color(246, 246, 244));
        fill();
        restore();
    }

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
        beginPath();
        circle(x, y, r * 0.48f);
        fillColor(Color(12, 12, 12));
        fill();
    }

    void draw_plug(const rs_control* c, Color col, float alpha = 1.0f)
    {
        globalAlpha(alpha);
        beginPath();
        circle(c->x, c->y, c->r * 0.62f);
        fillPaint(radialGradient(c->x - 1.0f, c->y - 1.2f, 0.5f, c->r * 0.62f,
                                 Color(90, 90, 92), Color(20, 20, 22)));
        fill();
        beginPath();
        circle(c->x, c->y, c->r * 0.3f);
        fillColor(col);
        fill();
        globalAlpha(1.0f);
    }

    void draw_voltage(const rs_control* c, float v)
    {
        if (v == 0.0f)
            return;
        const float a0 = -0.5f * (float)M_PI;
        const float a1 = a0 + v / RS_CV_MAX * 2.0f * (float)M_PI * 0.999f;
        const Color col = v > 0.0f ? Color(226, 118, 0) : Color(40, 120, 200);
        beginPath();
        arc(c->x, c->y, c->r + 1.6f, std::min(a0, a1), std::max(a0, a1), CW);
        strokeColor(col);
        strokeWidth(1.6f);
        lineCap(ROUND);
        stroke();
        draw_plug(c, col);
    }

    void draw_led(float x, float y, float r, float red, float green)
    {
        const Color off(186, 180, 170);
        // A bicolour LED: red and green mix to yellow.
        const float level = std::max(red, green);
        Color on = RS_GREEN;
        if (red > 0.0f)
            on = Color(RS_RED, RS_YELLOW, std::min(1.0f, green / red));
        else if (green <= 0.0f)
            on = RS_RED;
        if (level > 0.02f) {
            beginPath();
            circle(x, y, r * 2.2f);
            Color halo = on;
            halo.alpha = 0.45f * level;
            Color clear = on;
            clear.alpha = 0.0f;
            fillPaint(radialGradient(x, y, r * 0.6f, r * 2.2f, halo, clear));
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

    // ui.cc's triangle: 1024 ms, 0..1.
    static float triangle()
    {
        const int t = (int)((now_ms() >> 5) & 31);
        return (t < 16 ? t : 31 - t) / 15.0f;
    }

    // The LEDs as the hardware (not colour-blind mode): polyphony green
    // (1), yellow (2), red (4), red with a pulsing green (3); model green,
    // yellow, red, the bonus models pulsing. A strum blinks the
    // polyphony LED off.
    void draw_status_led(const rs_control* c)
    {
        float red, green;
        if (c->param == 0) {
            const int poly = polyphony();
            red = poly >= 2 ? 1.0f : 0.0f;
            green = poly <= 2 ? 1.0f : 0.0f;
            if (poly == 3) {
                red = 1.0f;
                green = triangle();
            }
            if (now_ms() - strum_ms < 50)
                red = green = 0.0f;
        } else {
            const int m = model();
            red = m >= 1 ? 1.0f : 0.0f;
            green = m <= 1 ? 1.0f : 0.0f;
            if (m >= 3) {
                const float t = triangle();
                red = m >= 4 ? t : 0.0f;
                green = m <= 4 ? t : 0.0f;
            }
        }
        draw_led(c->x, c->y, c->r, red, green);
    }

    const rs_shared* shared() const
    {
        return rs_shared_of(const_cast<ResonatorUI*>(this)->getPluginInstancePointer());
    }

    int model() const
    {
        const int m = (int)values[RS_MODEL];
        return m < 0 ? 0 : (m >= RS_MODEL_COUNT ? RS_MODEL_COUNT - 1 : m);
    }

    int polyphony() const
    {
        const int p = (int)values[RS_POLYPHONY];
        return p < 1 ? 1 : (p > 4 ? 4 : p);
    }

    int input_mode() const
    {
        const int m = (int)values[RS_INPUT_MODE];
        return m < 0 ? 0 : (m >= RS_INPUT_MODE_COUNT ? RS_INPUT_MODE_COUNT - 1 : m);
    }

    void draw_hint()
    {
        const char* hint = NULL;
        char buf[240];
        const rs_control* c = dragging ? dragging : hovered;
        const bool synth = values[RS_STRING_SYNTH] > 0.5f;
        if (c) {
            hint = c->hint;
            const int p = c->param;
            const float v = values[p];
            const rs_model_help& h = rs_help[synth ? RS_MODEL_COUNT : model()];
            if (c->kind == RS_BUTTON && p == RS_POLYPHONY) {
                snprintf(buf, sizeof(buf), "Polyphony: %d (click: 1, 2, 4; right click for 3, the long press)", polyphony());
                hint = buf;
            } else if (c->kind == RS_BUTTON || (c->kind == RS_LED && p == 1)) {
                snprintf(buf, sizeof(buf), "%s: %s (click to step; right click for the bonus ones)",
                         synth ? "Effect" : "Model", synth ? rs_fx_names[model()] : rs_model_names[model()]);
                hint = buf;
            } else if (c->kind == RS_LED) {
                snprintf(buf, sizeof(buf), "Polyphony: %d (blinks off on each strum)", polyphony());
                hint = buf;
            } else if (c->kind == RS_INPUT_JACK) {
                snprintf(buf, sizeof(buf), "IN: %s (click to step)", rs_input_mode_names[input_mode()]);
                hint = buf;
            } else if (rs_is_jack(p)) {
                if (v == 0.0f)
                    snprintf(buf, sizeof(buf), "%s: unplugged (drag for a voltage; right click for presets)", c->hint);
                else if (p == RS_STRUM_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, %s", c->hint, v, v > RS_GATE_THRESHOLD ? "high" : "low");
                else if (p == RS_VOCT_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V (%+.1f st)", c->hint, v, v * 12.0f);
                else
                    snprintf(buf, sizeof(buf), "%s  %+.2f V", c->hint, v);
                hint = buf;
            } else if (p == RS_FREQUENCY) {
                snprintf(buf, sizeof(buf), "Frequency  %+d semitones from the MIDI note", (int)floorf(v * 60.0f + 0.5f) - 30);
                hint = buf;
            } else if (p == RS_STRUCTURE || p == RS_BRIGHTNESS || p == RS_DAMPING || p == RS_POSITION) {
                const char* what = p == RS_STRUCTURE ? h.structure : p == RS_BRIGHTNESS ? h.brightness
                                 : p == RS_DAMPING ? h.damping : h.position;
                snprintf(buf, sizeof(buf), "%s: %s  %.0f%%", c->hint, what, v * 100.0f);
                hint = buf;
            } else if (p == RS_STEREO) {
                if (v < 0.005f)
                    snprintf(buf, sizeof(buf), "Stereo: mono, Odd and Even on both channels");
                else
                    snprintf(buf, sizeof(buf), "Stereo  %.0f%% (full: left Odd, right Even)", v * 100.0f);
                hint = buf;
            } else if (p == RS_VOLUME) {
                if (v < 0.001f)
                    snprintf(buf, sizeof(buf), "Volume  off");
                else
                    snprintf(buf, sizeof(buf), "Volume  %.1f dB (full: the module's own level)", 40.0f * log10f(v));
                hint = buf;
            } else if (p == RS_STRING_SYNTH) {
                snprintf(buf, sizeof(buf), "%s: %s (click)", c->hint, v > 0.5f ? "on" : "off");
                hint = buf;
            } else if (c->kind == RS_KNOB_SMALL) {
                snprintf(buf, sizeof(buf), "%s  %+.0f%%", c->hint, (v * 2.0f - 1.0f) * 100.0f);
                hint = buf;
            }
        }
        if (!hint || menu.open)
            return;
        mb_draw_hint(*this, hint, RS_PANEL_W, RS_RULE_Y, 5.2f, false);
    }

    // -----------------------------------------------------------------------
    // Mouse

    const rs_control* hit(float px, float py)
    {
        for (int i = 0; i < RS_CONTROL_COUNT; ++i) {
            const rs_control* c = &rs_controls[i];
            if (c->kind == RS_VALUE_BOX || c->kind == RS_LIT_LABEL) {
                if (fabsf(px - c->x) <= c->r && fabsf(py - c->y) <= 3.3f)
                    return c;
            } else if (hypotf(px - c->x, py - c->y) <= c->r + 0.8f)
                return c;
        }
        return NULL;
    }

    static void param_range(int param, float* lo, float* hi)
    {
        *lo = 0.0f;
        *hi = 1.0f;
        if (rs_is_jack(param)) { *lo = RS_CV_MIN; *hi = RS_CV_MAX; }
        else if (param == RS_INPUT_GAIN) { *lo = RS_INPUT_GAIN_MIN; *hi = RS_INPUT_GAIN_MAX; }
    }

    float knob_value(int param) const
    {
        float lo, hi;
        param_range(param, &lo, &hi);
        return (values[param] - lo) / (hi - lo);
    }

    static float knob_to_param(int param, float v)
    {
        float lo, hi;
        param_range(param, &lo, &hi);
        float x = lo + v * (hi - lo);
        if (param == RS_INPUT_GAIN)
            x = floorf(x * 2.0f + 0.5f) * 0.5f;
        if (rs_is_jack(param) && x == 0.0f)
            x = 0.001f;
        return x;
    }

    void set_param(int index, float value)
    {
        values[index] = value;
        setParameterValue(index, value);
    }

    void tap_param(int index, float value)
    {
        editParameter(index, true);
        set_param(index, value);
        editParameter(index, false);
    }

    // ui.cc: the buttons' short presses.
    void press_button(int param)
    {
        if (param == RS_POLYPHONY) {
            int p = polyphony();
            if (p == 3)
                p = 2;
            p <<= 1;
            if (p > 4)
                p = 1;
            tap_param(RS_POLYPHONY, (float)p);
        } else {
            const int m = model();
            tap_param(RS_MODEL, (float)(m >= 3 ? m - 3 : (m + 1) % 3));
        }
    }

    bool onMouse(const MouseEvent& ev) override
    {
        const float s = getWidth() / RS_PANEL_W;
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;

        if (menu.open) {
            if (ev.press) {
                const int i = mb_menu_item_at(&menu, px, py);
                if (i >= 0 && menu.tag == 1) {
                    const int p = (int)menu.values[i];
                    tap_param(p, values[p] > 0.5f ? 0.0f : 1.0f);
                } else if (i >= 0) {
                    tap_param(menu_param, menu.values[i]);
                }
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

        if (ev.press && (ev.button == kMouseButtonLeft || ev.button == kMouseButtonRight)
            && over_settings(px, py)) {
            open_settings(px, py);
            repaint();
            return true;
        }
        if (ev.button == kMouseButtonRight && ev.press) {
            const rs_control* c = hit(px, py);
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
            pressed = NULL;
            repaint();
            return true;
        }

        const rs_control* c = hit(px, py);
        if (!c)
            return false;
        pressed = c;

        if (c->kind == RS_BUTTON) {
            press_button(c->param);
        } else if (c->kind == RS_LED) {
            press_button(c->param == 0 ? RS_POLYPHONY : RS_MODEL);
        } else if (c->kind == RS_INPUT_JACK) {
            tap_param(RS_INPUT_MODE, (float)((input_mode() + 1) % RS_INPUT_MODE_COUNT));
        } else if (c->param == RS_MIDI_STRUM || c->param == RS_STRING_SYNTH) {
            tap_param(c->param, values[c->param] > 0.5f ? 0.0f : 1.0f);
        } else {
            const uint32_t t = ev.time;
            const bool double_click = c == last_click && t - last_click_ms < 350;
            last_click = c;
            last_click_ms = t;
            if (double_click) {
                tap_param(c->param, default_value(c->param));
            } else {
                dragging = c;
                drag_y = py;
                drag_value = knob_value(c->param);
                editParameter(c->param, true);
            }
        }
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = getWidth() / RS_PANEL_W;
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;

        if (dragging) {
            const float range = (ev.mod & kModifierShift) ? 1500.0f : 150.0f;
            float v = drag_value + (drag_y - py) / range;
            v = std::max(0.0f, std::min(1.0f, v));
            const float x = knob_to_param(dragging->param, v);
            if (x != values[dragging->param])
                set_param(dragging->param, x);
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

        const rs_control* h = hit(px, py);
        const bool gear = over_settings(px, py);
        if (h != hovered || gear != settings_hover) {
            hovered = h;
            settings_hover = gear;
            repaint();
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = getWidth() / RS_PANEL_W;
        const rs_control* c = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (!c || c->kind == RS_BUTTON || c->kind == RS_LED || c->kind == RS_INPUT_JACK
            || c->kind == RS_LIT_LABEL || c->param == RS_STRING_SYNTH)
            return false;
        const float step = (ev.mod & kModifierShift) ? 0.002f : 0.02f;
        float v = knob_value(c->param) + (float)ev.delta.getY() * step;
        v = std::max(0.0f, std::min(1.0f, v));
        tap_param(c->param, knob_to_param(c->param, v));
        repaint();
        return true;
    }

    bool open_menu(const rs_control* c, float px, float py)
    {
        int p = c->param;
        if (c->kind == RS_LED)
            p = c->param == 0 ? RS_POLYPHONY : RS_MODEL;
        if (c->kind == RS_LIT_LABEL)
            return false;
        mb_menu_clear(&menu, 0);
        menu_param = p;
        const float cur = values[p];
        if (p == RS_POLYPHONY) {
            static const char* names[] = { "1 voice", "2 voices", "3 voices (the long press)", "4 voices" };
            for (int i = 0; i < 4; ++i)
                mb_menu_add(&menu, names[i], (float)(i + 1));
        } else if (p == RS_MODEL) {
            const bool synth = values[RS_STRING_SYNTH] > 0.5f;
            for (int i = 0; i < RS_MODEL_COUNT; ++i) {
                if (i == 3)
                    mb_menu_add(&menu, NULL, 0.0f);
                mb_menu_add(&menu, synth ? rs_fx_names[i] : rs_model_names[i], (float)i);
            }
        } else if (p == RS_INPUT_MODE) {
            for (int i = 0; i < RS_INPUT_MODE_COUNT; ++i)
                mb_menu_add(&menu, rs_input_mode_names[i], (float)i);
        } else if (p == RS_STRING_SYNTH) {
            mb_menu_add(&menu, "String synth (the easter egg)", 1.0f);
            mb_menu_add(&menu, "Resonator (normal)", 0.0f);
        } else if (p == RS_VOCT_CV) {
            static const char* names[] = { "+4 octaves", "+3 octaves", "+2 octaves", "+1 octave",
                                           "Patched, no offset", "-1 octave", "-2 octaves",
                                           "-3 octaves", "-4 octaves" };
            static const float volts[] = { 4.0f, 3.0f, 2.0f, 1.0f, 0.001f, -1.0f, -2.0f, -3.0f, -4.0f };
            for (int i = 0; i < 9; ++i)
                mb_menu_add(&menu, names[i], volts[i]);
            mb_menu_add(&menu, NULL, 0.0f);
            mb_menu_add(&menu, "Unplug", 0.0f);
        } else if (rs_is_jack(p)) {
            static const char* names[] = { "+5 V", "+2.5 V", "+1 V", "Patched, 0 V",
                                           "-1 V", "-2.5 V", "-5 V" };
            static const float volts[] = { 5.0f, 2.5f, 1.0f, 0.001f, -1.0f, -2.5f, -5.0f };
            for (int i = 0; i < 7; ++i)
                mb_menu_add(&menu, names[i], volts[i]);
            mb_menu_add(&menu, NULL, 0.0f);
            mb_menu_add(&menu, "Unplug", 0.0f);
        } else if (p == RS_INPUT_GAIN) {
            static const float db[] = { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -24.0f };
            static const char* names[] = { "+12 dB", "+6 dB", "0 dB", "-6 dB", "-12 dB", "-24 dB" };
            for (int i = 0; i < 6; ++i)
                mb_menu_add(&menu, names[i], db[i]);
        } else {
            if (rs_is_attenuverter(p)) {
                mb_menu_add(&menu, "Full, positive (fully right)", 1.0f);
                mb_menu_add(&menu, "Off (noon)", 0.5f);
                mb_menu_add(&menu, "Full, inverted (fully left)", 0.0f);
                mb_menu_add(&menu, NULL, 0.0f);
            } else if (p == RS_FREQUENCY) {
                static const char* names[] = { "+2 octaves", "+1 octave", "+7 semitones", "The MIDI note (noon)",
                                               "-1 octave", "-2 octaves" };
                static const float st[] = { 24, 12, 7, 0, -12, -24 };
                for (int i = 0; i < 6; ++i)
                    mb_menu_add(&menu, names[i], (30.0f + st[i]) / 60.0f);
                mb_menu_add(&menu, NULL, 0.0f);
            } else if (p == RS_VOLUME) {
                mb_menu_add(&menu, "0 dB (the module)", 1.0f);
                mb_menu_add(&menu, "-6 dB", 0.70795f);
                mb_menu_add(&menu, "-12 dB", 0.50119f);
                mb_menu_add(&menu, "-24 dB", 0.25119f);
                mb_menu_add(&menu, NULL, 0.0f);
            } else if (p == RS_STEREO) {
                mb_menu_add(&menu, "Stereo: left Odd, right Even", 1.0f);
                mb_menu_add(&menu, "Half way", 0.5f);
                mb_menu_add(&menu, "Mono: Odd and Even on both", 0.0f);
                mb_menu_add(&menu, NULL, 0.0f);
            }
            mb_menu_add(&menu, "Reset to default", default_value(p));
        }
        for (int i = 0; i < menu.count; ++i)
            if (menu.items[i] && fabsf(menu.values[i] - cur) < 0.0005f) {
                menu.checked = i;
                break;
            }
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, RS_PANEL_W, RS_PANEL_H, 5.6f);
        hovered = NULL;
        return true;
    }

    static long long now_ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Redraw for the LEDs that move on their own, only when they change.
    void uiIdle() override
    {
        const rs_shared* sh = shared();
        bool changed = false;
        if (sh) {
            const unsigned s = sh->strums.load(std::memory_order_relaxed);
            if (s != last_strums) {
                last_strums = s;
                strum_ms = now_ms();
                changed = true;
            }
            const bool in = sh->input_patched.load(std::memory_order_relaxed);
            if (in != last_input) {
                last_input = in;
                changed = true;
            }
        }
        const bool flashing = now_ms() - strum_ms < 80;
        const bool pulsing = polyphony() == 3 || model() >= 3;
        if (flashing || pulsing || flashing != was_flashing)
            changed = true;
        was_flashing = flashing;
        if (changed)
            repaint();
    }

private:
    static float default_value(int param)
    {
        if (rs_is_jack(param))
            return 0.0f;
        switch (param) {
        case RS_POLYPHONY:
        case RS_MIDI_STRUM:
        case RS_STEREO:
        case RS_VOLUME:
        case RS_MARKS_TUNE:
        case RS_MARKS_OCTAVE: return 1.0f;
        case RS_MODEL:
        case RS_STRING_SYNTH:
        case RS_INPUT_MODE:
        case RS_INPUT_GAIN: return 0.0f;
        default: return 0.5f;
        }
    }

    float values[RS_PARAM_COUNT];
    bool settings_hover = false;
    FontId font = -1;
    FontId font_bold = -1;
    NanoImage logo;

    const rs_control* hovered = NULL;
    const rs_control* pressed = NULL;
    const rs_control* dragging = NULL;
    float drag_y = 0.0f;
    float drag_value = 0.0f;
    const rs_control* last_click = NULL;
    uint32_t last_click_ms = 0;

    mb_menu menu = {};
    int menu_param = 0;
    bool menu_swallow_release = false;

    unsigned last_strums = 0;
    long long strum_ms = 0;
    bool last_input = false;
    bool was_flashing = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResonatorUI)
};

UI* createUI() { return new ResonatorUI(); }

END_NAMESPACE_DISTRHO
