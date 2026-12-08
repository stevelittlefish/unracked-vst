// Macro 2 panel.
//
// Laid out like the Plaits front panel: every control sits at the
// position of its hole in Mutable's panel drawing
// (plaits/hardware_design/panel/plaits_v50.ai), in points from the
// panel's top-left corner. The drawing is ours, made to look like the
// module; the model glyphs are little waveforms of our own, not the
// module's icons. None of Mutable's artwork or names are used.
//
// Everything is drawn in panel points and scaled to the window, so the
// panel can be resized freely.

#include "DistrhoUI.hpp"

#include "macro2_params.h"
#include "macro2_icons.h"
#include "fish_logo_png.h"
#include "font_bold_ttf.h"
#include "font_regular_ttf.h"
#include "mb_hint.h"
#include "mb_screw.h"
#include "mb_menu.h"
#include "mb_cog.h"
#include "mb_midi_mode.h"

#include <math.h>
#include <chrono>
#include <stdio.h>

START_NAMESPACE_DISTRHO

// ---------------------------------------------------------------------------
// Panel geometry (points), from the hardware panel drawing.

static const float M2_PANEL_W = 171.78f;
static const float M2_PANEL_H = 364.25f;
static const float M2_UI_SCALE = 2.3f;      // default pixels per point

enum m2_kind {
    M2_KNOB_LARGE,      // Frequency, Harmonics
    M2_KNOB_MEDIUM,     // Timbre, Morph
    M2_KNOB_SMALL,      // attenuverters
    M2_BUTTON,          // model buttons
    M2_LED,             // model LEDs
    M2_GLYPH,           // printed model glyphs beside the LEDs
    M2_JACK,
    M2_VALUE_BOX,       // plugin-only setting under the jacks, shows its value
    M2_LIT_LABEL,       // a word that lights up when its switch is on
};

enum m2_action {
    M2_ACT_NONE,
    M2_ACT_PARAM,       // knob, jack or value box for a parameter
    M2_ACT_LEFT,        // left model button
    M2_ACT_RIGHT,       // right model button
    M2_ACT_YELLOW,      // the third button (plugin-only): the yellow bank
    M2_ACT_ROW,         // an LED: that row in the current bank
    M2_ACT_MODEL,       // a glyph: that model
    M2_ACT_TOGGLE,      // flips a boolean parameter
};

struct m2_control {
    m2_kind kind;
    m2_action action;
    int param;          // the parameter; for LEDs the row, for glyphs the model
    float x, y;         // centre
    float r;            // drawn radius (half width for boxes and labels)
    const char* hint;
};

// LED rows and their glyphs.
static const float m2_row_y[8] = { 70.13f, 85.44f, 100.74f, 116.05f,
                                   131.36f, 146.67f, 161.98f, 177.28f };
static const float M2_LED_X = 85.92f;
static const float M2_GLYPH_L = 73.29f;     // green bank, under the left button
static const float M2_GLYPH_R = 98.52f;     // red bank, under the right button

// The strip of plugin-only settings, under the jacks.
static const float M2_STRIP_Y = 336.0f;
static const float M2_RULE_Y = 346.0f;
static const float M2_BOX_HALF = 12.5f;

static const m2_control m2_controls[] = {
    // Model buttons and LEDs
    { M2_BUTTON, M2_ACT_LEFT,  -1, 73.29f, 48.44f, 7.0f, NULL },
    { M2_BUTTON, M2_ACT_RIGHT, -1, 98.52f, 48.44f, 7.0f, NULL },
    // Not on the hardware (its yellow models need both buttons held):
    // a smaller third button, above and between, for the yellow bank.
    { M2_BUTTON, M2_ACT_YELLOW, -1, 85.92f, 37.5f, 5.0f, NULL },
#define M2_ROW(i) \
    { M2_LED,   M2_ACT_ROW,   i,      M2_LED_X,   m2_row_y[i], 4.4f, NULL }, \
    { M2_GLYPH, M2_ACT_MODEL, 8 + i,  M2_GLYPH_L, m2_row_y[i], 4.6f, NULL }, \
    { M2_GLYPH, M2_ACT_MODEL, 16 + i, M2_GLYPH_R, m2_row_y[i], 4.6f, NULL },
    M2_ROW(0) M2_ROW(1) M2_ROW(2) M2_ROW(3) M2_ROW(4) M2_ROW(5) M2_ROW(6) M2_ROW(7)
#undef M2_ROW

    // Knobs
    { M2_KNOB_LARGE,  M2_ACT_PARAM, M2_FREQUENCY,  34.67f,  82.74f, 20.0f, "Frequency" },
    { M2_KNOB_LARGE,  M2_ACT_PARAM, M2_HARMONICS, 137.22f,  82.74f, 20.0f, "Harmonics" },
    { M2_KNOB_MEDIUM, M2_ACT_PARAM, M2_TIMBRE,     31.10f, 160.13f, 15.5f, "Timbre" },
    { M2_KNOB_MEDIUM, M2_ACT_PARAM, M2_MORPH,     140.73f, 160.13f, 15.5f, "Morph" },
    { M2_KNOB_SMALL,  M2_ACT_PARAM, M2_TIMBRE_AMOUNT, 31.08f, 228.45f, 8.6f, "Timbre attenuverter: CV depth (with Trigger patched and no CV: the decay envelope)" },
    { M2_KNOB_SMALL,  M2_ACT_PARAM, M2_FM_AMOUNT,     85.90f, 228.45f, 8.6f, "FM attenuverter: FM depth (with Trigger patched and no CV: the decay envelope)" },
    { M2_KNOB_SMALL,  M2_ACT_PARAM, M2_MORPH_AMOUNT, 140.71f, 228.45f, 8.6f, "Morph attenuverter: CV depth (with Trigger patched and no CV: the decay envelope)" },

    // Jacks. Each input is a voltage, -5..+5 V, dragged like a knob;
    // 0 V is unplugged.
    { M2_JACK, M2_ACT_PARAM, M2_MODEL_CV,      21.03f, 273.52f, 9.6f, "Model CV: steps through all 24 models (sampled at each trigger when Trigger is patched)" },
    { M2_JACK, M2_ACT_PARAM, M2_TIMBRE_CV,     53.48f, 273.52f, 9.6f, "Timbre CV" },
    { M2_JACK, M2_ACT_PARAM, M2_FM_CV,         85.93f, 273.52f, 9.6f, "FM CV" },
    { M2_JACK, M2_ACT_PARAM, M2_MORPH_CV,     118.37f, 273.52f, 9.6f, "Morph CV" },
    { M2_JACK, M2_ACT_PARAM, M2_HARMONICS_CV, 150.82f, 273.52f, 9.6f, "Harmonics CV" },
    { M2_JACK, M2_ACT_PARAM, M2_TRIGGER_CV,    21.03f, 314.91f, 9.6f, "Trigger (high above 1 V): strikes the low-pass gate and the decay envelope" },
    { M2_JACK, M2_ACT_PARAM, M2_LEVEL_CV,      53.48f, 314.91f, 9.6f, "Level CV: opens the low-pass gate; also the accent" },
    { M2_JACK, M2_ACT_PARAM, M2_VOCT_CV,       85.93f, 314.91f, 9.6f, "V/Oct CV, 1 V/oct, added to the MIDI note" },
    // Output section, where the OUT and AUX jacks are (not on the hardware).
    { M2_KNOB_SMALL, M2_ACT_PARAM, M2_OUT_AUX,      118.37f, 314.91f, 8.6f, "Mix: crossfades from Out to Aux" },
    { M2_KNOB_SMALL, M2_ACT_PARAM, M2_OUTPUT_LEVEL, 150.82f, 314.91f, 8.6f, "Volume: the output level; full is the module's own level" },

    // MIDI switches under the jacks they drive (not on the hardware).
    { M2_LIT_LABEL, M2_ACT_TOGGLE, M2_MIDI_TRIGGER, 21.03f, 328.0f, 6.0f, "MIDI Trigger: notes fire the Trigger input (off: Trigger is only its jack)" },
    { M2_LIT_LABEL, M2_ACT_TOGGLE, M2_MIDI_LEVEL,   53.48f, 328.0f, 6.0f, "MIDI Level: velocity is the Level input while a note is held (off: the gate pings)" },
    { M2_LIT_LABEL, M2_ACT_TOGGLE, M2_MIDI_PITCH,   85.93f, 328.0f, 6.0f, "MIDI Pitch: notes and pitch bend set V/Oct (off: V/Oct is only its jack, as with no note)" },

    // Plugin-only settings, in the strip under the jacks.
    { M2_VALUE_BOX, M2_ACT_PARAM, M2_VOICES,      25.0f, M2_STRIP_Y, M2_BOX_HALF, "Voices: 1 is the module; more play chords, one Plaits voice each" },
    { M2_VALUE_BOX, M2_ACT_PARAM, M2_SPREAD,      65.0f, M2_STRIP_Y, M2_BOX_HALF, "Stereo: fades from the Mix on both channels to left Out, right Aux (full: the Mix knob does nothing)" },
    { M2_VALUE_BOX, M2_ACT_PARAM, M2_DECAY,      105.0f, M2_STRIP_Y, M2_BOX_HALF, "Decay of the low-pass gate and envelope (the hardware's left button + Morph)" },
    { M2_VALUE_BOX, M2_ACT_PARAM, M2_LPG_COLOUR, 145.0f, M2_STRIP_Y, M2_BOX_HALF, "LPG colour: VCA to low-pass filter (the hardware's left button + Timbre)" },
};

static const int M2_CONTROL_COUNT = (int)(sizeof(m2_controls) / sizeof(m2_controls[0]));

// What Harmonics, Timbre and Morph do, by model.
struct m2_model_help { const char* harmonics; const char* timbre; const char* morph; };
static const m2_model_help m2_help[M2_MODEL_COUNT] = {
    { "filter resonance and slope", "filter cutoff", "waveform and sub-oscillator" },
    { "distortion frequency", "distortion amount", "distortion asymmetry" },
    { "patch (bank 1)", "modulator level", "envelope and modulation stretch" },
    { "patch (bank 2)", "modulator level", "envelope and modulation stretch" },
    { "patch (bank 3)", "modulator level", "envelope and modulation stretch" },
    { "terrain", "path radius", "path offset" },
    { "chord", "chorus and filter", "waveform" },
    { "chord", "arpeggio and inversion", "pulse width and sync" },
    { "detuning between the two waves", "square: pulse width, then sync", "saw: shape, then sync" },
    { "waveshaper curve", "wavefolding amount", "waveform asymmetry" },
    { "frequency ratio", "modulation index", "feedback" },
    { "formant ratio", "formant frequency", "formant width and shape" },
    { "number of spectral bumps", "the most prominent harmonic", "bump shape, flat to peaked" },
    { "wavetable bank", "row", "column" },
    { "chord type", "inversion and transposition", "waveform" },
    { "synthesis type, then word bank", "species (formant shift)", "phoneme or word" },
    { "pitch randomization", "grain density", "grain duration and overlap" },
    { "filter: low-pass to band-pass to high-pass", "clock frequency", "filter resonance" },
    { "frequency randomization", "particle density", "filter: all-pass to band-pass" },
    { "inharmonicity (material)", "excitation brightness and dust density", "decay time" },
    { "inharmonicity (material)", "excitation brightness and dust density", "decay time" },
    { "attack sharpness and overdrive", "brightness", "decay time" },
    { "harmonic to noisy balance", "balance between drum modes", "decay time" },
    { "metallic to noisy balance", "high-pass cutoff", "decay time" },
};

// Bank colours: the bicolour LEDs' yellow, green and red, and the
// printed glyphs' teal and red.
static const unsigned char m2_bank_rgb[3][3] = {
    { 255, 196, 30 }, { 60, 220, 70 }, { 250, 40, 30 },
};
static const Color M2_TEAL(0, 152, 160);
static const Color M2_RED(222, 30, 72);

// Knob travel: 300 degrees, centred on 12 o'clock.
static const float M2_KNOB_ANGLE = 150.0f * (float)M_PI / 180.0f;

enum m2_menu_tag { M2_MENU_PARAM, M2_MENU_MODEL, M2_MENU_COG };

// The settings cog, under the title strip at the right edge, as on the
// other modules: plugin-only options (the MIDI modes).
static const float M2_COG_X = 163.6f;
static const float M2_COG_Y = 37.0f;
static const float M2_COG_R = 4.2f;
static const mb_midi_switches m2_midi = { M2_MIDI_PITCH, { M2_MIDI_TRIGGER, M2_MIDI_LEVEL, -1 }, -1, "Trigger" };

// Menu values that aren't parameter values.
static const float M2_MENU_NAV = 1000.0f;
static const float M2_MENU_MIDI = 1001.0f;

// The MIDI switch under a jack.
static int m2_midi_switch(int jack)
{
    return jack == M2_TRIGGER_CV ? M2_MIDI_TRIGGER : (jack == M2_VOCT_CV ? M2_MIDI_PITCH : M2_MIDI_LEVEL);
}

// ---------------------------------------------------------------------------

class Macro2UI : public UI {
public:
    Macro2UI()
        : UI((uint)(M2_PANEL_W * M2_UI_SCALE), (uint)(M2_PANEL_H * M2_UI_SCALE))
    {
        mb_screws_init(&screws);
        for (int i = 0; i < M2_PARAM_COUNT; ++i)
            values[i] = 0.0f;
        values[M2_VOICES] = 1.0f;
        values[M2_MODEL] = 8.0f;
        values[M2_RANGE] = M2_RANGE_DEFAULT;
        font_bold = createFontFromMemory("bold", m2_font_bold_ttf, m2_font_bold_ttf_size, false);
        font = createFontFromMemory("regular", m2_font_regular_ttf, m2_font_regular_ttf_size, false);
        logo = createImageFromMemory((const uchar*)m2_fish_logo_png,
                                     m2_fish_logo_png_size, IMAGE_GENERATE_MIPMAPS);

        const double scale = getScaleFactor();
        const uint w = (uint)(M2_PANEL_W * M2_UI_SCALE * scale);
        const uint h = (uint)(M2_PANEL_H * M2_UI_SCALE * scale);
        // Keep the aspect, but don't let DPF scale the drawing: we scale
        // it ourselves from the window width, and mouse positions match.
        setGeometryConstraints((uint)(M2_PANEL_W * 1.2f * scale),
                               (uint)(M2_PANEL_H * 1.2f * scale), true, false);
        if (scale != 1.0)
            setSize(w, h);
    }

protected:
    // -----------------------------------------------------------------------
    // Host -> panel

    void parameterChanged(uint32_t index, float value) override
    {
        if (index < M2_PARAM_COUNT) {
            values[index] = value;
            repaint();
        }
    }

    // -----------------------------------------------------------------------
    // Drawing

    void onNanoDisplay() override
    {
        const float s = getWidth() / M2_PANEL_W;
        save();
        scale(s, s);
        if (font >= 0)
            fontFaceId(font);

        draw_panel();
        mb_cog_draw(this, M2_COG_X, M2_COG_Y, M2_COG_R, cog_hover, Color(240, 240, 238));
        draw_markings();
        for (int i = 0; i < M2_CONTROL_COUNT; ++i)
            draw_control(&m2_controls[i]);
        draw_hint();
        restore();
        if (font >= 0)
            fontFaceId(font);
        mb_menu_draw(&menu, this, s);
    }

    void draw_panel()
    {
        // Brushed-aluminium white.
        beginPath();
        rect(0, 0, M2_PANEL_W, M2_PANEL_H);
        fillPaint(linearGradient(0, 0, 0, M2_PANEL_H, Color(240, 240, 238), Color(226, 226, 224)));
        fill();

        // Mounting screws.
        const float holes[4][2] = { { 21.36f, 8.47f }, { 150.85f, 8.47f },
                                    { 21.36f, 355.73f }, { 150.85f, 355.73f } };
        mb_screws_draw(&screws, this, holes);

        // Patterned band under the title, as on the module.
        beginPath();
        rect(0, 21.5f, M2_PANEL_W, 8.0f);
        fillColor(Color(214, 214, 212));
        fill();
        strokeColor(Color(244, 244, 242));
        strokeWidth(0.6f);
        beginPath();
        for (float x = -4.0f; x < M2_PANEL_W + 4.0f; x += 8.0f) {
            moveTo(x, 25.5f);
            lineTo(x + 4.0f, 22.5f);
            lineTo(x + 8.0f, 25.5f);
            lineTo(x + 4.0f, 28.5f);
            closePath();
        }
        stroke();

        // Title: the plugin's name where the module has its own.
        fillColor(Color(35, 31, 32));
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fontSize(13.0f);
        text(M2_PANEL_W * 0.5f, 12.5f, "Macro 2", NULL);

        // Footer rule and maker.
        beginPath();
        rect(8.0f, M2_RULE_Y, M2_PANEL_W - 16.0f, 1.2f);
        fillColor(Color(196, 196, 194));
        fill();
        draw_logo(46.0f, 350.0f, 14.0f);
        fillColor(Color(35, 31, 32));
        fontSize(8.0f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        text(63.0f, 355.0f, "Little Fish Audio", NULL);

        // The output block.
        beginPath();
        roundedRect(104.2f, 288.5f, 60.6f, 37.5f, 3.0f);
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

    // A dotted S-curve, for the attenuverter-to-jack runs.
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

    void draw_markings()
    {
        // Bank marks beside the buttons: teal for the left, red for the
        // right, yellow under the third (its models are the LEDs' alone).
        beginPath();
        circle(85.92f, 48.44f, 2.6f);
        fillColor(bank_color(0));
        fill();
        dotted(85.92f, 52.5f, 85.92f, 64.5f);
        beginPath();
        circle(59.5f, 48.44f, 2.6f);
        fillColor(M2_TEAL);
        fill();
        beginPath();
        circle(112.3f, 48.44f, 2.6f);
        fillColor(M2_RED);
        fill();
        dotted(73.29f, 56.5f, 73.29f, 64.5f);
        dotted(98.52f, 56.5f, 98.52f, 64.5f);
        dotted(115.5f, 48.44f, 137.22f, 48.44f);
        dotted(137.22f, 48.44f, 137.22f, 61.0f);

        label(34.67f, 119.0f, "FREQUENCY");
        label(137.22f, 119.0f, "HARMONICS");
        label(31.10f, 191.0f, "TIMBRE");
        label(140.73f, 191.0f, "MORPH");
        label(85.90f, 206.5f, "FM");
        const float att[3] = { 31.08f, 85.90f, 140.71f };
        for (int i = 0; i < 3; ++i) {
            label(att[i] - 8.5f, 213.0f, "\xe2\x88\x92", 6.5f);
            label(att[i] + 8.5f, 213.0f, "+", 6.5f);
        }
        dotted(31.08f, 197.0f, 31.08f, 219.0f);
        dotted(140.71f, 197.0f, 140.71f, 219.0f);
        dotted(85.90f, 211.0f, 85.90f, 219.0f);
        dotted_curve(31.08f, 238.0f, 53.48f, 263.0f);
        dotted(85.90f, 238.0f, 85.93f, 263.0f);
        dotted_curve(140.71f, 238.0f, 118.37f, 263.0f);

        label(21.03f, 255.0f, "MODEL", 7.0f);
        label(150.82f, 255.0f, "HARMO", 7.0f);
        label(21.03f, 297.0f, "TRIG", 7.0f);
        label(53.48f, 297.0f, "LEVEL", 7.0f);
        label(85.93f, 297.0f, "V/OCT", 7.0f);
        label(118.37f, 297.0f, "MIX", 7.0f, Color(240, 240, 240));
        label(150.82f, 297.0f, "VOLUME", 7.0f, Color(240, 240, 240));
        // The Mix knob's ends, as the attenuverters' - and +.
        label(108.6f, 304.5f, "OUT", 4.2f, Color(240, 240, 240));
        label(128.1f, 304.5f, "AUX", 4.2f, Color(240, 240, 240));
        dotted(31.0f, 314.91f, 43.5f, 314.91f);
    }

    void draw_control(const m2_control* c)
    {
        switch (c->kind) {
        case M2_KNOB_LARGE:
        case M2_KNOB_MEDIUM:
            draw_capped_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case M2_KNOB_SMALL:
            draw_small_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case M2_BUTTON:
            draw_black_button(c->x, c->y, c->r, pressed == c);
            break;
        case M2_LED:
            draw_model_led(c);
            break;
        case M2_GLYPH:
            draw_glyph(c);
            break;
        case M2_JACK:
            draw_jack(c->x, c->y, c->r);
            if (c->action == M2_ACT_PARAM)
                draw_voltage(c, values[c->param]);
            break;
        case M2_LIT_LABEL: {
            const bool on = values[c->param] > 0.5f;
            const Color lit(226, 118, 0);
            if (on) {
                beginPath();
                roundedRect(c->x - c->r - 2.0f, c->y - 3.0f, c->r * 2.0f + 4.0f, 6.0f, 3.0f);
                fillPaint(radialGradient(c->x, c->y, 1.5f, c->r + 2.0f,
                                         Color(255, 190, 60, 55), Color(255, 190, 60, 0)));
                fill();
            }
            label(c->x, c->y, c->param == M2_MIDI_LEVEL ? "MIDI VEL" : "MIDI", 4.2f,
                  on ? lit : Color(168, 168, 166));
            break;
        }
        case M2_VALUE_BOX:
            draw_value_box(c);
            break;
        }
    }

    void draw_value_box(const m2_control* c)
    {
        bool dim = false;
        char t[24];
        const float v = values[c->param];
        switch (c->param) {
        case M2_VOICES:
            snprintf(t, sizeof(t), "%d VOICE%s", (int)v, (int)v == 1 ? "" : "S");
            break;
        case M2_SPREAD:
            if (v < 0.005f) snprintf(t, sizeof(t), "MONO");
            else snprintf(t, sizeof(t), "STEREO %.0f%%", v * 100.0f);
            break;
        case M2_RANGE: {
            int r = (int)v;
            r = r < 0 ? 0 : (r >= M2_RANGE_COUNT ? M2_RANGE_COUNT - 1 : r);
            snprintf(t, sizeof(t), "RANGE %s", m2_range_short[r]);
            break;
        }
        case M2_FINE_TUNE:
            snprintf(t, sizeof(t), "FINE %+.1f", (v - 0.5f) * 14.0f);
            dim = (int)values[M2_RANGE] != M2_RANGE_QUANTIZED;
            break;
        case M2_DECAY:
            snprintf(t, sizeof(t), "DECAY %.0f%%", v * 100.0f);
            break;
        case M2_LPG_COLOUR:
            snprintf(t, sizeof(t), "COLOUR %.0f%%", v * 100.0f);
            break;
        default:
            t[0] = 0;
        }
        beginPath();
        roundedRect(c->x - c->r, c->y - 3.2f, c->r * 2.0f, 6.4f, 1.5f);
        fillColor(dragging == c ? Color(190, 190, 188) : Color(208, 208, 206));
        fill();
        if (c->param == M2_SPREAD && v > 0.0f) {
            // A slider: the box fills with the amount.
            beginPath();
            roundedRect(c->x - c->r, c->y - 3.2f, c->r * 2.0f * v, 6.4f, 1.5f);
            fillColor(Color(170, 196, 214));
            fill();
        }
        fontFaceId(font_bold);
        fontSize(4.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(dim ? Color(150, 150, 150) : Color(35, 31, 32));
        text(c->x, c->y + 0.2f, t, NULL);
        fontFaceId(font);
    }

    static float knob_angle(float v) { return (2.0f * v - 1.0f) * M2_KNOB_ANGLE; }

    // Black knurled skirt, white cap, white pointer tab.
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

    // A jack's voltage: an arc around it from 12 o'clock (orange
    // positive, blue negative, a full turn for 5 V) and, when patched, a
    // plug in the socket.
    void draw_voltage(const m2_control* c, float v)
    {
        if (v == 0.0f)
            return;
        const float a0 = -0.5f * (float)M_PI;
        const float a1 = a0 + v / M2_CV_MAX * 2.0f * (float)M_PI * 0.999f;
        const Color col = v > 0.0f ? Color(226, 118, 0) : Color(40, 120, 200);
        beginPath();
        arc(c->x, c->y, c->r + 1.6f, std::min(a0, a1), std::max(a0, a1), CW);
        strokeColor(col);
        strokeWidth(1.6f);
        lineCap(ROUND);
        stroke();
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

    void draw_led(float x, float y, float r, Color on, float level)
    {
        const Color off(186, 180, 170);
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

    static Color bank_color(int bank)
    {
        bank = bank < 0 ? 0 : (bank > 2 ? 2 : bank);
        return Color(m2_bank_rgb[bank][0], m2_bank_rgb[bank][1], m2_bank_rgb[bank][2]);
    }

    // The hardware's 512 ms triangle, 0..1 (ui.cc: pwm_counter_ >> 4).
    static float triangle()
    {
        const int t = (int)(now_ms() & 511);
        return (t < 256 ? t : 511 - t) / 255.0f;
    }

    int active_model() const
    {
        const m2_shared* sh = m2_shared_of(const_cast<Macro2UI*>(this)->getPluginInstancePointer());
        const int a = sh ? sh->active_model.load(std::memory_order_relaxed) : -1;
        return a < 0 ? selected_model() : a;
    }

    int selected_model() const
    {
        const int m = (int)values[M2_MODEL];
        return m < 0 ? 0 : (m >= M2_MODEL_COUNT ? M2_MODEL_COUNT - 1 : m);
    }

    // The LEDs as the hardware shows them: the model playing (with the
    // CV) solid, the one selected with the buttons pulsing. While a hidden
    // setting is dragged, they show its value instead, as the hardware
    // does while a button is held.
    void draw_model_led(const m2_control* c)
    {
        const int row = c->param;
        const int dp = dragging ? dragging->param : -1;
        const Color yellow = bank_color(0);
        if (dp == M2_DECAY || dp == M2_LPG_COLOUR) {
            // Colour on rows 3..0, decay on rows 7..4, filling upwards.
            const int p = row < 4 ? 0 : 1;
            const float v = values[p == 0 ? M2_LPG_COLOUR : M2_DECAY] - 0.001f;
            const int i = p * 4 + 3 - row;
            float level = (v - 0.25f * i) * 4.0f;
            level = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
            draw_led(c->x, c->y, c->r, yellow, level);
            return;
        }
        if (dp == M2_RANGE || dp == M2_FINE_TUNE) {
            const int octave = (int)values[M2_RANGE];
            const float tri = triangle();
            float level;
            if (octave == 0)
                level = row == (int)(tri * 7.99f) ? 0.0f : 1.0f;
            else if (octave == M2_RANGE_DEFAULT)
                level = 1.0f;
            else if (octave == M2_RANGE_QUANTIZED)
                level = (row & 1) == ((now_ms() >> 8) & 1) ? 1.0f : 0.0f;
            else
                level = 7 - row == octave - 1 ? 1.0f : 0.0f;
            draw_led(c->x, c->y, c->r, yellow, level);
            return;
        }
        const int active = active_model();
        const int selected = selected_model();
        if (active % 8 == row) {
            draw_led(c->x, c->y, c->r, bank_color(active / 8), 1.0f);
        } else if (selected % 8 == row) {
            draw_led(c->x, c->y, c->r, bank_color(selected / 8), triangle());
        } else {
            draw_led(c->x, c->y, c->r, yellow, 0.0f);
        }
    }

    // Our printed glyph for a model: a little waveform in a coloured disc.
    void draw_glyph(const m2_control* c)
    {
        const int model = c->param;
        const bool on = selected_model() == model;
        beginPath();
        circle(c->x, c->y, c->r);
        fillColor(model < 16 ? M2_TEAL : M2_RED);
        fill();
        if (on || hovered == c) {
            beginPath();
            circle(c->x, c->y, c->r + 0.9f);
            strokeColor(Color(35, 31, 32));
            strokeWidth(0.5f);
            stroke();
        }
        draw_icon(model, c->x, c->y, c->r);
    }

    // The model's icon from macro2_icons.h (drawn on a 24-unit grid, the
    // disc of radius 10 at 12,12), scaled to a disc of radius r at x, y.
    void draw_icon(int model, float x, float y, float r)
    {
        save();
        translate(x, y);
        scale(r / 10.0f, r / 10.0f);
        translate(-12.0f, -12.0f);
        lineCap(ROUND);
        lineJoin(ROUND);
        for (int i = 0; i < M2_ICON_LAYER_COUNT; ++i) {
            const m2_icon_layer* l = &m2_icon_layers[i];
            if (l->model != model)
                continue;
            beginPath();
            const float* o = m2_icon_ops + l->start;
            const float* end = m2_icon_ops + l->end;
            while (o < end) {
                switch ((int)o[0]) {
                case M2_OP_MOVE:   moveTo(o[1], o[2]); o += 3; break;
                case M2_OP_LINE:   lineTo(o[1], o[2]); o += 3; break;
                case M2_OP_BEZIER: bezierTo(o[1], o[2], o[3], o[4], o[5], o[6]); o += 7; break;
                default:           closePath(); o += 1; break;
                }
            }
            switch (l->paint) {
            case M2_ICON_STROKE:
            case M2_ICON_FAINT:
                strokeColor(Color(255, 255, 255, l->paint == M2_ICON_FAINT ? 128 : 255));
                strokeWidth(l->width);
                stroke();
                break;
            case M2_ICON_FILL:
            case M2_ICON_SOFT:
                fillColor(Color(255, 255, 255, l->paint == M2_ICON_SOFT ? 102 : 255));
                fill();
                break;
            }
        }
        restore();
    }

    // The control under the mouse (or being dragged) says what it is.
    void draw_hint()
    {
        const char* hint = NULL;
        char buf[200];
        const m2_control* c = dragging ? dragging : hovered;
        const int model = selected_model();
        const bool step_all = values[M2_NAVIGATION] > 0.5f;
        if (c) {
            hint = c->hint;
            switch (c->kind) {
            case M2_BUTTON:
                // Kept short: model names can be long.
                if (c->action == M2_ACT_YELLOW || !step_all)
                    snprintf(buf, sizeof(buf), "%s bank, now %s (right click: all)",
                             c->action == M2_ACT_YELLOW ? "Yellow" : (c->action == M2_ACT_LEFT ? "Green" : "Red"),
                             m2_model_names[model]);
                else
                    snprintf(buf, sizeof(buf), "%s model, now %s (right click: all)",
                             c->action == M2_ACT_LEFT ? "Previous" : "Next", m2_model_names[model]);
                hint = buf;
                break;
            case M2_LED: {
                const int m = (model / 8) * 8 + c->param;
                snprintf(buf, sizeof(buf), "%s (click to select; right click: every model)", m2_model_names[m]);
                hint = buf;
                break;
            }
            case M2_GLYPH:
                snprintf(buf, sizeof(buf), "%s (click to select)", m2_model_names[c->param]);
                hint = buf;
                break;
            default:
                break;
            }
            if (c->action != M2_ACT_PARAM) {
                // Buttons, LEDs, glyphs and switches: param is a row or
                // model number (or a toggle), not a knob to describe.
            } else if (m2_is_jack(c->param)) {
                const float v = values[c->param];
                if (v == 0.0f)
                    snprintf(buf, sizeof(buf), "%s: unplugged (drag for a voltage; right click for presets)", c->hint);
                else if (c->param == M2_TRIGGER_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, %s", c->hint, v, v > M2_GATE_THRESHOLD ? "high" : "low");
                else if (c->param == M2_VOCT_CV || c->param == M2_FM_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V (%+.1f st)", c->hint, v, v * 12.0f);
                else
                    snprintf(buf, sizeof(buf), "%s  %+.2f V", c->hint, v);
                hint = buf;
            } else if (c->param == M2_HARMONICS || c->param == M2_TIMBRE || c->param == M2_MORPH) {
                const char* what = c->param == M2_HARMONICS ? m2_help[model].harmonics
                    : (c->param == M2_TIMBRE ? m2_help[model].timbre : m2_help[model].morph);
                snprintf(buf, sizeof(buf), "%s: %s  %.0f%%", c->hint, what, values[c->param] * 100.0f);
                hint = buf;
            } else if (c->param == M2_FREQUENCY) {
                const int range = M2_RANGE_DEFAULT;     // the only range the plugin uses
                const float tr = values[M2_FREQUENCY] * 2.0f - 1.0f;
                if (range == M2_RANGE_DEFAULT)
                    snprintf(buf, sizeof(buf), "Frequency  %+.1f semitones from the MIDI note", tr * 48.0f);
                else if (range == 0)
                    snprintf(buf, sizeof(buf), "Frequency (LFO range)  %.0f%%", values[M2_FREQUENCY] * 100.0f);
                else if (range == M2_RANGE_QUANTIZED)
                    snprintf(buf, sizeof(buf), "Frequency: octave steps (range OCT)");
                else
                    snprintf(buf, sizeof(buf), "Frequency  C%d %+.1f semitones", range - 1, tr * 7.0f);
                hint = buf;
            } else if (c->param == M2_OUT_AUX) {
                const float v = values[M2_OUT_AUX];
                if (values[M2_SPREAD] >= 0.999f)
                    snprintf(buf, sizeof(buf), "Mix: no effect while Stereo is full (left Out, right Aux)");
                else
                    snprintf(buf, sizeof(buf), "Mix  Out %.0f%%, Aux %.0f%%", (1.0f - v) * 100.0f, v * 100.0f);
                hint = buf;
            } else if (c->param == M2_OUTPUT_LEVEL) {
                const float v = values[M2_OUTPUT_LEVEL];
                if (v < 0.001f)
                    snprintf(buf, sizeof(buf), "Volume  off");
                else
                    snprintf(buf, sizeof(buf), "Volume  %.1f dB", 40.0f * log10f(v));
                hint = buf;
            } else if (c->kind == M2_KNOB_SMALL) {
                snprintf(buf, sizeof(buf), "%s  %+.0f%%", c->hint, (values[c->param] * 2.0f - 1.0f) * 100.0f);
                hint = buf;
            } else if (c->param == M2_RANGE) {
                int r = (int)values[M2_RANGE];
                r = r < 0 ? 0 : (r >= M2_RANGE_COUNT ? M2_RANGE_COUNT - 1 : r);
                snprintf(buf, sizeof(buf), "Range: %s (drag, or right click)", m2_range_names[r]);
                hint = buf;
            }
        }
        if (!hint || menu.open)
            return;
        mb_draw_hint(*this, hint, M2_PANEL_W, M2_RULE_Y, 5.2f, false);
    }

    // -----------------------------------------------------------------------
    // Mouse

    const m2_control* hit(float px, float py)
    {
        for (int i = 0; i < M2_CONTROL_COUNT; ++i) {
            const m2_control* c = &m2_controls[i];
            if (c->kind == M2_VALUE_BOX || c->kind == M2_LIT_LABEL) {
                if (fabsf(px - c->x) <= c->r && fabsf(py - c->y) <= 3.3f)
                    return c;
            } else if (hypotf(px - c->x, py - c->y) <= c->r + 0.8f)
                return c;
        }
        return NULL;
    }

    static bool is_stepped(int param) { return param == M2_VOICES || param == M2_RANGE; }

    static void param_range(int param, float* lo, float* hi)
    {
        *lo = 0.0f;
        *hi = 1.0f;
        if (m2_is_jack(param)) { *lo = M2_CV_MIN; *hi = M2_CV_MAX; }
        else if (param == M2_VOICES) { *lo = 1.0f; *hi = M2_MAX_VOICES; }
        else if (param == M2_RANGE) { *hi = M2_RANGE_COUNT - 1; }
    }

    // Knobs draw and drag 0..1.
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
        if (is_stepped(param))
            x = floorf(x + 0.5f);
        // A jack crossing 0 V stays patched: only "Unplug" unplugs.
        if (m2_is_jack(param) && x == 0.0f)
            x = 0.001f;
        return x;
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

    void step_model(m2_action button)
    {
        const int m = selected_model();
        int next;
        if (button != M2_ACT_YELLOW && values[M2_NAVIGATION] > 0.5f) {
            next = (m + (button == M2_ACT_LEFT ? M2_MODEL_COUNT - 1 : 1)) % M2_MODEL_COUNT;
        } else {
            // ui.cc Navigate: a button picks its bank, then steps in it.
            // The yellow button always works this way.
            const int bank = button == M2_ACT_YELLOW ? 0 : (button == M2_ACT_LEFT ? 1 : 2);
            next = bank * 8 + (m % 8 + (m / 8 == bank ? 1 : 0)) % 8;
        }
        tap_param(M2_MODEL, (float)next);
    }

    bool onMouse(const MouseEvent& ev) override
    {
        mb_menu_note_event(&menu, ev.press, ev.time);
        const float s = getWidth() / M2_PANEL_W;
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
            && mb_cog_hit(M2_COG_X, M2_COG_Y, M2_COG_R, px, py)) {
            open_cog_menu(px, py);
            repaint();
            return true;
        }

        if (ev.button == kMouseButtonRight && ev.press) {
            const m2_control* c = hit(px, py);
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

        const m2_control* c = hit(px, py);
        if (!c)
            return false;
        pressed = c;

        switch (c->action) {
        case M2_ACT_PARAM: {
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
            break;
        }
        case M2_ACT_LEFT:
        case M2_ACT_RIGHT:
        case M2_ACT_YELLOW:
            step_model(c->action);
            break;
        case M2_ACT_ROW:
            tap_param(M2_MODEL, (float)((selected_model() / 8) * 8 + c->param));
            break;
        case M2_ACT_MODEL:
            tap_param(M2_MODEL, (float)c->param);
            break;
        case M2_ACT_TOGGLE:
            tap_param(c->param, values[c->param] > 0.5f ? 0.0f : 1.0f);
            break;
        default:
            break;
        }
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = getWidth() / M2_PANEL_W;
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

        const m2_control* h = hit(px, py);
        const bool cog = mb_cog_hit(M2_COG_X, M2_COG_Y, M2_COG_R, px, py);
        if (h != hovered || cog != cog_hover) {
            hovered = h;
            cog_hover = cog;
            repaint();
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = getWidth() / M2_PANEL_W;
        if (mb_screws_scroll(&screws, ev.pos.getX() / s, ev.pos.getY() / s, (float)ev.delta.getY())) {
            repaint();
            return true;
        }
        const m2_control* c = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (!c)
            return false;
        const int dir = ev.delta.getY() > 0 ? 1 : -1;
        if (c->kind == M2_BUTTON || c->kind == M2_LED) {
            // Scrolling over the model section steps through all 24.
            tap_param(M2_MODEL, (float)((selected_model() + M2_MODEL_COUNT - dir) % M2_MODEL_COUNT));
            repaint();
            return true;
        }
        if (c->action != M2_ACT_PARAM)
            return false;
        float x;
        if (is_stepped(c->param)) {
            float lo, hi;
            param_range(c->param, &lo, &hi);
            x = std::max(lo, std::min(hi, values[c->param] + dir));
        } else {
            const float step = (ev.mod & kModifierShift) ? 0.002f : 0.02f;
            float v = knob_value(c->param) + (float)ev.delta.getY() * step;
            v = std::max(0.0f, std::min(1.0f, v));
            x = knob_to_param(c->param, v);
        }
        tap_param(c->param, x);
        repaint();
        return true;
    }

    // -----------------------------------------------------------------------
    // Right-click menus

    bool open_menu(const m2_control* c, float px, float py)
    {
        float font_size = 6.5f;
        if (c->kind == M2_BUTTON || c->kind == M2_LED || c->kind == M2_GLYPH) {
            // Every model, by bank, as the LEDs colour them.
            mb_menu_clear(&menu, M2_MENU_MODEL);
            static const char* banks[3] = { "Yellow", "Green", "Red" };
            for (int b = 0; b < 3; ++b) {
                if (b)
                    mb_menu_add(&menu, NULL, 0.0f);
                for (int i = 0; i < 8; ++i) {
                    const int m = b * 8 + i;
                    snprintf(menu_labels[m], sizeof(menu_labels[m]), "%s %d: %s", banks[b], i + 1, m2_model_names[m]);
                    mb_menu_add(&menu, menu_labels[m], (float)m);
                    if (m == selected_model())
                        menu.checked = menu.count - 1;
                }
            }
            mb_menu_add(&menu, NULL, 0.0f);
            mb_menu_add(&menu, values[M2_NAVIGATION] > 0.5f
                ? "Buttons: step through all 24 (click for banks)"
                : "Buttons: green and red banks (click to step all 24)", M2_MENU_NAV);
            font_size = 5.2f;
        } else if (c->action == M2_ACT_PARAM) {
            mb_menu_clear(&menu, M2_MENU_PARAM);
            menu_param = c->param;
            if (c->param == M2_VOCT_CV) {
                // 1 V/oct: the presets are octave offsets.
                static const char* names[] = { "+4 octaves", "+3 octaves", "+2 octaves", "+1 octave",
                                               "Patched, no offset", "-1 octave", "-2 octaves",
                                               "-3 octaves", "-4 octaves" };
                static const float volts[] = { 4.0f, 3.0f, 2.0f, 1.0f, 0.001f, -1.0f, -2.0f, -3.0f, -4.0f };
                for (int i = 0; i < 9; ++i) {
                    mb_menu_add(&menu, names[i], volts[i]);
                    if (fabsf(values[c->param] - volts[i]) < 0.0005f)
                        menu.checked = i;
                }
                mb_menu_add(&menu, NULL, 0.0f);
                mb_menu_add(&menu, "Unplug", 0.0f);
                if (values[c->param] == 0.0f)
                    menu.checked = menu.count - 1;
            } else if (m2_is_jack(c->param)) {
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
                if (c->param == M2_TRIGGER_CV || c->param == M2_LEVEL_CV || c->param == M2_VOCT_CV) {
                    const bool on = values[m2_midi_switch(c->param)] > 0.5f;
                    mb_menu_add(&menu, NULL, 0.0f);
                    if (c->param == M2_TRIGGER_CV)
                        mb_menu_add(&menu, on ? "MIDI notes fire it: on (click for off)"
                                              : "MIDI notes fire it: off (click for on)", M2_MENU_MIDI);
                    else if (c->param == M2_VOCT_CV)
                        mb_menu_add(&menu, on ? "MIDI notes set it: on (click for off)"
                                              : "MIDI notes set it: off (click for on)", M2_MENU_MIDI);
                    else
                        mb_menu_add(&menu, on ? "MIDI velocity drives it: on (click for off)"
                                              : "MIDI velocity drives it: off (click for on)", M2_MENU_MIDI);
                }
            } else if (c->param == M2_RANGE) {
                for (int i = M2_RANGE_COUNT - 1; i >= 0; --i) {
                    mb_menu_add(&menu, m2_range_names[i], (float)i);
                    if ((int)values[M2_RANGE] == i)
                        menu.checked = menu.count - 1;
                }
            } else if (c->param == M2_VOICES) {
                static const char* names[M2_MAX_VOICES] = { "1 voice (the module)", "2 voices", "3 voices",
                    "4 voices", "5 voices", "6 voices", "7 voices", "8 voices" };
                for (int i = 0; i < M2_MAX_VOICES; ++i) {
                    mb_menu_add(&menu, names[i], (float)(i + 1));
                    if ((int)values[M2_VOICES] == i + 1)
                        menu.checked = i;
                }
            } else {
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
        mb_menu_open(&menu, this, px, py, M2_PANEL_W, M2_PANEL_H, font_size);
        hovered = NULL;
        return true;
    }

    // The positions where a knob does something special.
    void add_special_positions(int param)
    {
        switch (param) {
        case M2_TIMBRE_AMOUNT:
        case M2_FM_AMOUNT:
        case M2_MORPH_AMOUNT:
            mb_menu_add(&menu, "Full, positive (fully right)", 1.0f);
            mb_menu_add(&menu, "Off (noon)", 0.5f);
            mb_menu_add(&menu, "Full, inverted (fully left)", 0.0f);
            break;
        case M2_OUT_AUX:
            mb_menu_add(&menu, "Aux only", 1.0f);
            mb_menu_add(&menu, "Even blend", 0.5f);
            mb_menu_add(&menu, "Out only", 0.0f);
            break;
        case M2_SPREAD:
            mb_menu_add(&menu, "Stereo: left Out, right Aux", 1.0f);
            mb_menu_add(&menu, "Half way", 0.5f);
            mb_menu_add(&menu, "Mono: the Mix on both channels", 0.0f);
            break;
        case M2_OUTPUT_LEVEL:
            mb_menu_add(&menu, "0 dB (the module)", 1.0f);
            mb_menu_add(&menu, "-6 dB", 0.70795f);
            mb_menu_add(&menu, "-12 dB", 0.50119f);
            mb_menu_add(&menu, "-24 dB", 0.25119f);
            break;
        case M2_FREQUENCY:
            {
                static const char* names[] = { "+4 octaves", "+2 octaves", "+1 octave", "The MIDI note (noon)",
                                               "-1 octave", "-2 octaves", "-4 octaves" };
                static const float st[] = { 48, 24, 12, 0, -12, -24, -48 };
                for (int i = 0; i < 7; ++i)
                    mb_menu_add(&menu, names[i], 0.5f + st[i] / 96.0f);
                mb_menu_add(&menu, NULL, 0.0f);
            }
            return;
        default:
            return;
        }
        mb_menu_add(&menu, NULL, 0.0f);
    }

    void open_cog_menu(float px, float py)
    {
        mb_menu_clear(&menu, M2_MENU_COG);
        mb_midi_mode_add(&menu, &m2_midi, values, midi_labels);
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, M2_PANEL_W, M2_PANEL_H, 6.5f);
        hovered = NULL;
        cog_hover = false;
    }

    // A MIDI mode from the cog menu: sets the switches.
    void set_midi_mode(int mode)
    {
        int p[5];
        float pv[5];
        const int n = mb_midi_mode_values(&m2_midi, mode, p, pv);
        for (int k = 0; k < n; ++k)
            tap_param(p[k], pv[k]);
    }

    void menu_chosen(int i)
    {
        const float v = menu.values[i];
        if (menu.tag == M2_MENU_COG && mb_midi_mode_item(v) >= 0) {
            set_midi_mode(mb_midi_mode_item(v));
        } else if (v == M2_MENU_NAV) {
            tap_param(M2_NAVIGATION, values[M2_NAVIGATION] > 0.5f ? 0.0f : 1.0f);
        } else if (v == M2_MENU_MIDI) {
            const int p = m2_midi_switch(menu_param);
            tap_param(p, values[p] > 0.5f ? 0.0f : 1.0f);
        } else if (menu.tag == M2_MENU_MODEL) {
            tap_param(M2_MODEL, v);
        } else {
            tap_param(menu_param, v);
        }
    }

    static long long now_ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Redraw for the LEDs that move on their own, only when they change.
    void uiIdle() override
    {
        const float state[2] = { triangle(), (float)active_model() };
        bool changed = false;
        for (int i = 0; i < 2; ++i) {
            if (fabsf(state[i] - idle_state[i]) > 0.02f) {
                idle_state[i] = state[i];
                changed = true;
            }
        }
        if (changed)
            repaint();
    }
    float idle_state[2] = { -1.0f, -1.0f };

private:
    static float default_value(int param)
    {
        if (m2_is_jack(param))
            return 0.0f;    // unplugged
        switch (param) {
        case M2_LPG_COLOUR:
        case M2_OUT_AUX:
        case M2_SPREAD: return 0.0f;
        case M2_OUTPUT_LEVEL: return 1.0f;
        case M2_VOICES: return 1.0f;
        case M2_RANGE: return (float)M2_RANGE_DEFAULT;
        default: return 0.5f;
        }
    }

    float values[M2_PARAM_COUNT];
    FontId font = -1;
    FontId font_bold = -1;
    NanoImage logo;

    const m2_control* hovered = NULL;
    const m2_control* pressed = NULL;
    const m2_control* dragging = NULL;
    float drag_y = 0.0f;
    float drag_value = 0.0f;
    const m2_control* last_click = NULL;
    uint32_t last_click_ms = 0;

    mb_menu menu = {};
    mb_screws screws;
    char menu_labels[M2_MODEL_COUNT][56];
    int menu_param = 0;
    bool menu_swallow_release = false;
    bool cog_hover = false;
    char midi_labels[MB_MIDI_MODE_COUNT][48];

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Macro2UI)
};

UI* createUI() { return new Macro2UI(); }

END_NAMESPACE_DISTRHO
