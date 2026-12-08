// Granular 1 panel.
//
// Laid out like the Clouds front panel: every control sits at the
// position of its hole in Mutable's panel drawing
// (clouds/hardware_design/panel), in points from the panel's top-left
// corner. The drawing is ours, in the style of Granular 2's; none of
// Mutable's artwork or names are used.
//
// The four LEDs and the Blend button work as on the hardware (ui.cc):
// the LEDs are a VU meter; turning Blend shows the four blend values;
// a click on the Blend button shows which one the knob sets, and the
// next clicks step through them; held for a second it shows the
// quality, held for four the playback mode, and clicks then step
// through those. Right click on the button reaches all three at once.
//
// Everything is drawn in panel points and scaled to the window, so the
// panel can be resized freely.

#include "DistrhoUI.hpp"

#include "clouds/resources.h"       // lut_window, for the grain window
#include "stmlib/dsp/dsp.h"

#include "granular1_params.h"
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
#include <stdarg.h>
#include <string.h>
#include <strings.h>

START_NAMESPACE_DISTRHO

// ---------------------------------------------------------------------------
// Panel geometry (points), from the hardware panel drawing.

static const float G1_PANEL_W = 258.80f;
static const float G1_PANEL_H = 364.25f;
static const float G1_UI_SCALE = 2.3f;      // default pixels per point

enum g1_kind {
    G1_KNOB_LARGE,      // Position, Size, Pitch
    G1_KNOB_MEDIUM,     // In Gain, Density, Texture, Blend
    G1_BUTTON_LIT,      // Freeze
    G1_BUTTON_BLACK,    // Blend, Load/Save
    G1_JACK,
    G1_LED,             // the four bicolour LEDs; r is the index
    G1_LIT_LABEL,       // a word that lights up when its switch is on
};

enum g1_action {
    G1_ACT_NONE,
    G1_ACT_PARAM,       // knob for a parameter
    G1_ACT_BLEND,       // the Blend knob: whichever parameter is selected
    G1_ACT_FREEZE,      // toggles Freeze
    G1_ACT_BLEND_BUTTON,
    G1_ACT_LOAD,        // load a WAV into the buffer
    G1_ACT_SAVE,        // save the buffer as a WAV
    G1_ACT_TOGGLE,      // flips a boolean parameter
};

struct g1_control {
    g1_kind kind;
    g1_action action;
    int param;          // for G1_ACT_PARAM; the LED index for G1_LED
    float x, y;         // centre
    float r;            // drawn radius
    const char* hint;
};

static const float G1_LED_Y = 55.62f;
static const float g1_led_x[4] = { 83.94f, 114.01f, 144.11f, 174.18f };

static const g1_control g1_controls[] = {
    // Buttons
    { G1_BUTTON_LIT,   G1_ACT_FREEZE, G1_FREEZE, 26.01f, 55.62f, 10.5f, "Freeze: stop recording; the grains play what is in the buffer" },
    { G1_BUTTON_BLACK, G1_ACT_BLEND_BUTTON, -1, 209.23f, 55.61f, 6.6f, "Blend button: click picks what Blend sets; hold 1 s for quality, 4 s for mode; right click for all" },
    // The hardware's one Load/Save button is two here, side by side.
    { G1_BUTTON_BLACK, G1_ACT_LOAD, -1, 229.6f, 55.61f, 5.8f, "Load: an audio file into the buffer (WAV, FLAC, MP3, Ogg; its start; Freeze turns on)" },
    { G1_BUTTON_BLACK, G1_ACT_SAVE, -1, 248.4f, 55.61f, 5.8f, "Save: the buffer as a WAV file" },

    // LEDs
    { G1_LED, G1_ACT_NONE, 0, 83.94f, G1_LED_Y, 4.6f, NULL },
    { G1_LED, G1_ACT_NONE, 1, 114.01f, G1_LED_Y, 4.6f, NULL },
    { G1_LED, G1_ACT_NONE, 2, 144.11f, G1_LED_Y, 4.6f, NULL },
    { G1_LED, G1_ACT_NONE, 3, 174.18f, G1_LED_Y, 4.6f, NULL },

    // Big knobs
    { G1_KNOB_LARGE, G1_ACT_PARAM, G1_POSITION,  51.15f, 114.91f, 23.0f, NULL },
    { G1_KNOB_LARGE, G1_ACT_PARAM, G1_SIZE,     129.29f, 114.91f, 23.0f, NULL },
    { G1_KNOB_LARGE, G1_ACT_PARAM, G1_PITCH,    207.42f, 114.91f, 23.0f, NULL },

    // Small knobs
    { G1_KNOB_MEDIUM, G1_ACT_PARAM, G1_INPUT_GAIN, 34.97f, 193.95f, 15.0f, "In gain" },
    { G1_KNOB_MEDIUM, G1_ACT_PARAM, G1_DENSITY,    97.86f, 193.95f, 15.0f, NULL },
    { G1_KNOB_MEDIUM, G1_ACT_PARAM, G1_TEXTURE,   160.72f, 193.95f, 15.0f, NULL },
    { G1_KNOB_MEDIUM, G1_ACT_BLEND, -1,           223.60f, 193.95f, 15.0f, NULL },

    // Jacks. Each input (but audio) is a voltage, -5..+5 V, dragged like
    // a knob; 0 V is unplugged. Beside TRIG and V/OCT, plugin-only MIDI
    // switches let notes fire the trigger and set V/oct. The audio jacks
    // show the track's I/O.
    { G1_JACK, G1_ACT_PARAM, G1_FREEZE_GATE,   26.01f, 272.97f, 9.0f, "Freeze gate (high above 1 V; freezes while high)" },
    { G1_JACK, G1_ACT_PARAM, G1_TRIGGER_GATE,  67.32f, 272.97f, 9.0f, "Trigger gate (rising edge above 1 V; MIDI notes too, with MIDI under it on)" },
    { G1_LIT_LABEL, G1_ACT_TOGGLE, G1_MIDI_TRIGGER,  86.6f, 272.97f, 6.0f, "MIDI Trigger: notes fire the trigger (a grain, or restart the loop); off, only the jack does" },
    { G1_JACK, G1_ACT_PARAM, G1_POSITION_CV,  108.64f, 272.97f, 9.0f, "Position CV" },
    { G1_JACK, G1_ACT_PARAM, G1_SIZE_CV,      149.96f, 272.97f, 9.0f, "Size CV" },
    { G1_JACK, G1_ACT_PARAM, G1_VOCT_CV,      191.27f, 272.97f, 9.0f, "V/oct CV, added to the MIDI note (C4 = 0)" },
    { G1_LIT_LABEL, G1_ACT_TOGGLE, G1_MIDI_PITCH,   210.55f, 272.97f, 6.0f, "MIDI Pitch: notes transpose (V/oct, C4 = none, held after release); off, only the jack does" },
    { G1_JACK, G1_ACT_PARAM, G1_BLEND_CV,     232.58f, 272.97f, 9.0f, "Blend CV" },
    { G1_JACK, G1_ACT_NONE, -1,                26.01f, 314.28f, 9.0f, "Left input: the track's audio" },
    { G1_JACK, G1_ACT_NONE, -1,                67.32f, 314.28f, 9.0f, "Right input: the track's audio" },
    { G1_JACK, G1_ACT_PARAM, G1_DENSITY_CV,   108.64f, 314.28f, 9.0f, "Density CV" },
    { G1_JACK, G1_ACT_PARAM, G1_TEXTURE_CV,   149.96f, 314.28f, 9.0f, "Texture CV" },
    { G1_JACK, G1_ACT_NONE, -1,               191.27f, 314.28f, 9.0f, "Left output" },
    { G1_JACK, G1_ACT_NONE, -1,               232.58f, 314.28f, 9.0f, "Right output" },
    // Plugin-only: small jacks for each Blend setting, under the outputs.
    { G1_JACK, G1_ACT_PARAM, G1_DRY_WET_CV,  183.9f, 337.9f, 4.3f, "Dry/wet CV (plugin only)" },
    { G1_JACK, G1_ACT_PARAM, G1_SPREAD_CV,   202.6f, 337.9f, 4.3f, "Stereo spread CV (plugin only)" },
    { G1_JACK, G1_ACT_PARAM, G1_FEEDBACK_CV, 221.4f, 337.9f, 4.3f, "Feedback CV (plugin only)" },
    { G1_JACK, G1_ACT_PARAM, G1_REVERB_CV,   240.1f, 337.9f, 4.3f, "Reverb CV (plugin only)" },
};

static const int G1_CONTROL_COUNT = (int)(sizeof(g1_controls) / sizeof(g1_controls[0]));

// Plugin-only settings live in a strip between the jacks and the footer
// rule: the playback mode, hidden behind a long press on the hardware.
static const float G1_STRIP_Y = 336.0f;
static const float G1_RULE_Y = 345.0f;
static const float G1_MODE_X = 9.0f, G1_MODE_W = 150.0f, G1_MODE_H = 6.4f;
static const char* const g1_mode_short[4] = { "GRANULAR", "STRETCH", "LOOPING", "SPECTRAL" };

// The module's two label colours.
static const Color G1_RED(219, 40, 93);
static const Color G1_TEAL(3, 163, 172);

// What the four LEDs show (ui.h's modes).
enum g1_ui_mode {
    G1_UI_VU_METER,
    G1_UI_BLEND_METER,
    G1_UI_QUALITY,
    G1_UI_BLENDING,
    G1_UI_PLAYBACK_MODE,
};

static const int G1_LONG_PRESS_MS = 1000;
static const int G1_VERY_LONG_PRESS_MS = 4000;
static const int G1_UI_TIMEOUT_MS = 3000;

enum g1_menu_tag { G1_MENU_PARAM, G1_MENU_BUTTON, G1_MENU_COG };

// The settings cog, under the title strip at the right edge, as on the
// other modules: plugin-only options (the MIDI modes).
static const float G1_COG_X = 250.6f;
static const float G1_COG_Y = 37.0f;
static const float G1_COG_R = 4.2f;
static const mb_midi_switches g1_midi = { G1_MIDI_PITCH, { G1_MIDI_TRIGGER, -1, -1 }, -1, "Trigger" };

// Knob travel: 300 degrees, centred on 12 o'clock.
static const float G1_KNOB_ANGLE = 150.0f * (float)M_PI / 180.0f;

static long long g1_now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------------------

class Granular1UI : public UI {
public:
    Granular1UI()
        : UI((uint)(G1_PANEL_W * G1_UI_SCALE), (uint)(G1_PANEL_H * G1_UI_SCALE))
    {
        mb_screws_init(&screws);
        for (int i = 0; i < G1_PARAM_COUNT; ++i)
            values[i] = 0.0f;
        font_bold = createFontFromMemory("bold", g1_font_bold_ttf, g1_font_bold_ttf_size, false);
        font = createFontFromMemory("regular", g1_font_regular_ttf, g1_font_regular_ttf_size, false);
        logo = createImageFromMemory((const uchar*)g1_fish_logo_png,
                                     g1_fish_logo_png_size, IMAGE_GENERATE_MIPMAPS);

        const double scale = getScaleFactor();
        const uint w = (uint)(G1_PANEL_W * G1_UI_SCALE * scale);
        const uint h = (uint)(G1_PANEL_H * G1_UI_SCALE * scale);
        setGeometryConstraints((uint)(G1_PANEL_W * 1.2f * scale),
                               (uint)(G1_PANEL_H * 1.2f * scale), true, false);
        if (scale != 1.0)
            setSize(w, h);
    }

protected:
    // -----------------------------------------------------------------------
    // Host -> panel

    void parameterChanged(uint32_t index, float value) override
    {
        if (index < G1_PARAM_COUNT) {
            values[index] = value;
            repaint();
        }
    }

    // -----------------------------------------------------------------------
    // Drawing

    void onNanoDisplay() override
    {
        const float s = getWidth() / G1_PANEL_W;
        save();
        scale(s, s);
        if (font >= 0)
            fontFaceId(font);

        draw_panel();
        mb_cog_draw(this, G1_COG_X, G1_COG_Y, G1_COG_R, cog_hover, Color(240, 240, 238));
        draw_markings();
        draw_mode_switch();
        for (int i = 0; i < G1_CONTROL_COUNT; ++i)
            draw_control(&g1_controls[i]);
        draw_hint();
        if (dragging && dragging->param == G1_TEXTURE &&
            ((int)values[G1_MODE] & 3) == G1_MODE_GRANULAR)
            draw_grain_window(dragging);
        restore();
        if (font >= 0)
            fontFaceId(font);
        mb_menu_draw(&menu, this, s);
    }

    void draw_panel()
    {
        beginPath();
        rect(0, 0, G1_PANEL_W, G1_PANEL_H);
        fillPaint(linearGradient(0, 0, 0, G1_PANEL_H, Color(240, 240, 238), Color(226, 226, 224)));
        fill();

        // Mounting screws.
        const float holes[4][2] = { { 21.38f, 8.49f }, { 236.94f, 8.49f },
                                    { 21.38f, 355.02f }, { 236.94f, 355.02f } };
        mb_screws_draw(&screws, this, holes);

        // Patterned band under the title.
        beginPath();
        rect(0, 23.0f, G1_PANEL_W, 7.0f);
        fillColor(Color(214, 214, 212));
        fill();
        strokeColor(Color(244, 244, 242));
        strokeWidth(0.6f);
        beginPath();
        for (float x = -3.5f; x < G1_PANEL_W + 3.5f; x += 7.0f) {
            moveTo(x, 26.5f);
            lineTo(x + 3.5f, 23.8f);
            lineTo(x + 7.0f, 26.5f);
            lineTo(x + 3.5f, 29.2f);
            closePath();
        }
        stroke();

        fillColor(Color(35, 31, 32));
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fontSize(13.5f);
        text(G1_PANEL_W * 0.5f, 13.0f, "Granular 1", NULL);

        // Rule between the knobs and the jacks.
        beginPath();
        rect(8.0f, 241.5f, G1_PANEL_W - 16.0f, 1.2f);
        fillColor(Color(196, 196, 194));
        fill();

        // Footer rule and maker.
        beginPath();
        rect(8.0f, G1_RULE_Y, G1_PANEL_W - 16.0f, 1.2f);
        fillColor(Color(196, 196, 194));
        fill();
        draw_logo(89.0f, 348.5f, 17.0f);
        fillColor(Color(35, 31, 32));
        fontSize(9.5f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        text(109.0f, 355.0f, "Little Fish Audio", NULL);

        // The output block.
        beginPath();
        roundedRect(174.5f, 286.5f, 75.0f, 43.5f, 3.0f);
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

    // A white word in a coloured pill.
    void pill_label(float x, float y, const char* t, Color c, float size = 7.6f)
    {
        fontFaceId(font_bold);
        fontSize(size);
        Rectangle<float> b;
        textBounds(0, 0, t, NULL, b);
        const float w = b.getWidth() + size * 1.1f, h = size * 1.45f;
        beginPath();
        roundedRect(x - w * 0.5f, y - h * 0.5f, w, h, h * 0.5f);
        fillColor(c);
        fill();
        label(x, y + 0.1f, t, size, Color(250, 250, 250));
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

    // Lacy rings behind the big knobs: our own ornament.
    void lace(float cx, float cy, float r)
    {
        strokeColor(Color(208, 208, 206));
        strokeWidth(0.5f);
        for (int ring = 0; ring < 3; ++ring) {
            const float rr = r - ring * 3.5f;
            const int bumps = 30 - ring * 5;
            beginPath();
            for (int i = 0; i <= bumps * 8; ++i) {
                const float a = (float)i / (bumps * 8) * 2.0f * (float)M_PI;
                const float wob = 1.4f * fabsf(sinf(a * bumps * 0.5f));
                const float x = cx + (rr + wob) * sinf(a);
                const float y = cy - (rr + wob) * cosf(a);
                if (i == 0) moveTo(x, y); else lineTo(x, y);
            }
            stroke();
        }
    }

    void draw_markings()
    {
        lace(51.15f, 114.91f, 35.0f);
        lace(129.29f, 114.91f, 35.0f);
        lace(207.42f, 114.91f, 35.0f);

        label(57.5f, 55.62f, "FREEZE", 6.6f);

        // What the LEDs show: quality above (lit red), blend below (lit
        // green). Our own words where the module has icons.
        static const char* quality[4] = { "ST", "MONO", "ST LO", "MONO LO" };
        static const char* blend[4] = { "MIX", "SPREAD", "FEEDBK", "REVERB" };
        for (int i = 0; i < 4; ++i) {
            label(g1_led_x[i], 44.0f, quality[i], 4.4f, G1_RED);
            label(g1_led_x[i], 67.4f, blend[i], 4.4f, G1_TEAL);
        }
        // The Blend button to the LEDs; the pencil marks Load/Save.
        dotted(189.0f, 44.0f, 209.23f, 44.0f);
        dotted(209.23f, 44.0f, 209.23f, 47.5f);
        label(209.23f, 67.4f, "BLEND", 4.4f, Color(90, 90, 90));
        label(229.6f, 67.4f, "LOAD", 4.4f, Color(90, 90, 90));
        label(248.4f, 67.4f, "SAVE", 4.4f, Color(90, 90, 90));

        pill_label(51.15f, 152.5f, "POSITION", G1_RED);
        pill_label(129.29f, 152.5f, "SIZE", G1_TEAL);
        label(207.42f, 152.5f, "PITCH");

        pill_label(34.97f, 224.0f, "IN GAIN", G1_RED);
        pill_label(97.86f, 224.0f, "DENSITY", G1_RED);
        pill_label(160.72f, 224.0f, "TEXTURE", G1_TEAL);
        label(219.0f, 224.0f, "BLEND");
        beginPath();
        circle(239.0f, 224.0f, 2.2f);
        fillColor(G1_TEAL);
        fill();

        label(26.01f, 254.0f, "FREEZE", 6.6f);
        label(67.32f, 254.0f, "TRIG", 6.6f);
        pill_label(108.64f, 254.0f, "POS", G1_RED, 6.6f);
        pill_label(149.96f, 254.0f, "SIZE", G1_TEAL, 6.6f);
        label(191.27f, 254.0f, "V/OCT", 6.6f);
        label(232.58f, 254.0f, "BLEND", 6.6f);

        label(26.01f, 296.0f, "IN L", 6.6f);
        label(67.32f, 296.0f, "IN R", 6.6f);
        pill_label(108.64f, 296.0f, "DENS", G1_RED, 6.6f);
        pill_label(149.96f, 296.0f, "TEXT", G1_TEAL, 6.6f);
        label(191.27f, 296.0f, "OUT L", 6.6f, Color(240, 240, 240));
        // The small Blend-setting jacks' labels, in the box above them.
        label(183.9f, 326.6f, "MIX", 3.6f, Color(240, 240, 240));
        label(202.6f, 326.6f, "SPREAD", 3.6f, Color(240, 240, 240));
        label(221.4f, 326.6f, "FEEDBK", 3.6f, Color(240, 240, 240));
        label(240.1f, 326.6f, "REVERB", 3.6f, Color(240, 240, 240));
        label(232.58f, 296.0f, "OUT R", 6.6f, Color(240, 240, 240));
        dotted(37.0f, 314.28f, 56.0f, 314.28f);
    }

    void draw_control(const g1_control* c)
    {
        switch (c->kind) {
        case G1_KNOB_LARGE:
        case G1_KNOB_MEDIUM:
            draw_capped_knob(c->x, c->y, c->r, knob_value(c));
            break;
        case G1_BUTTON_LIT:
            draw_lit_button(c->x, c->y, c->r, values[G1_FREEZE] > 0.5f ? 1.0f : 0.0f);
            break;
        case G1_BUTTON_BLACK:
            draw_black_button(c->x, c->y, c->r, pressed == c);
            break;
        case G1_JACK:
            draw_jack(c->x, c->y, c->r);
            if (c->param >= 0)
                draw_voltage(c, values[c->param]);
            break;
        case G1_LED: {
            int red, green;
            led_state(c->param, &red, &green);
            draw_bicolour_led(c->x, c->y, c->r, red, green);
            break;
        }
        case G1_LIT_LABEL: {
            const bool on = values[c->param] > 0.5f;
            if (on) {
                beginPath();
                roundedRect(c->x - c->r - 2.0f, c->y - 3.0f, c->r * 2.0f + 4.0f, 6.0f, 3.0f);
                fillPaint(radialGradient(c->x, c->y, 1.5f, c->r + 2.0f,
                                         Color(255, 190, 60, 55), Color(255, 190, 60, 0)));
                fill();
            }
            label(c->x, c->y, "MIDI", 4.2f, on ? Color(226, 118, 0) : Color(168, 168, 166));
            break;
        }
        }
    }

    static float knob_angle(float v) { return (2.0f * v - 1.0f) * G1_KNOB_ANGLE; }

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

    // While Texture is dragged in granular mode, a window above the knob
    // shows the grain envelope as Clouds makes it (grain.h at high
    // quality; granular_processor.cc maps Texture to the window shape),
    // with the Texture jack added. Above 3/4 Texture also adds diffusion.
    void draw_grain_window(const g1_control* c)
    {
        enum { POINTS = 96 };
        float texture = values[G1_TEXTURE] + values[G1_TEXTURE_CV] * 0.2f;
        CONSTRAIN(texture, 0.0f, 1.0f);
        const float shape = texture < 0.75f ? texture * 1.333f : 1.0f;
        const float smoothness = shape >= 0.5f ? (shape - 0.5f) * 2.0f : 0.0f;
        const float slope = shape >= 0.5f ? 0.0f : 0.5f / (shape + 0.01f);

        const float w = 46.0f, h = 26.0f;
        const float x0 = c->x - w * 0.5f, y0 = c->y - c->r - h - 3.0f;
        beginPath();
        roundedRect(x0, y0, w, h, 2.0f);
        fillColor(Color(35, 31, 32, 235));
        fill();
        const float px = x0 + 3.0f, pw = w - 6.0f;
        // Room for the diffusion label above the curve when it shows.
        const float top = texture > 0.75f ? 7.5f : 3.0f;
        const float py = y0 + top, ph = h - top - 3.0f;
        beginPath();
        moveTo(px, py + ph);
        for (int i = 0; i <= POINTS; ++i) {
            const float phase = 2.0f * i / POINTS;
            float gain = phase >= 1.0f ? 2.0f - phase : phase;
            if (smoothness > 0.0f) {
                // As the patched grain.h: the peak takes the table's last entry.
                const float win = gain >= 1.0f ? clouds::lut_window[4096]
                                               : stmlib::Interpolate(clouds::lut_window, gain, 4096.0f);
                gain += smoothness * (win - gain);
            } else {
                gain = std::min(1.0f, gain * slope);
            }
            lineTo(px + pw * i / POINTS, py + ph * (1.0f - gain));
        }
        lineTo(px + pw, py + ph);
        closePath();
        fillColor(Color(245, 245, 245, 60));
        fill();
        strokeColor(Color(245, 245, 245));
        strokeWidth(0.7f);
        stroke();

        if (texture > 0.75f) {
            char buf[32];
            snprintf(buf, sizeof(buf), "DIFFUSION %.0f%%", (texture - 0.75f) * 400.0f);
            fontFaceId(font_bold);
            fontSize(4.2f);
            textAlign(ALIGN_CENTER | ALIGN_TOP);
            fillColor(Color(3, 163, 172));
            text(c->x, y0 + 2.0f, buf, NULL);
            fontFaceId(font);
        }
    }

    // A jack's voltage: an arc around it from 12 o'clock (orange
    // positive, blue negative, a full turn for 5 V) and, when patched, a
    // plug in the socket.
    void draw_voltage(const g1_control* c, float v)
    {
        if (v == 0.0f)
            return;
        const float a0 = -0.5f * (float)M_PI;
        const float a1 = a0 + v / G1_CV_MAX * 2.0f * (float)M_PI * 0.999f;
        const Color col = v > 0.0f ? Color(226, 118, 0) : Color(40, 120, 200);
        beginPath();
        // Thinner and closer on the small jacks.
        const float w = std::min(1.6f, c->r * 0.2f);
        arc(c->x, c->y, c->r + w, std::min(a0, a1), std::max(a0, a1), CW);
        strokeColor(col);
        strokeWidth(w);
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

    // A red/green LED, each half 0..255 as the hardware's set_status:
    // both together make amber.
    void draw_bicolour_led(float x, float y, float r, int red, int green)
    {
        const Color off(78, 76, 74);
        const float level = std::max(red, green) / 255.0f;
        Color on(60, 230, 70);
        if (red + green > 0) {
            const float t = (float)red / (red + green);
            const Color amber(255, 190, 40);
            on = t < 0.5f ? Color(Color(60, 230, 70), amber, t * 2.0f)
                          : Color(amber, Color(255, 40, 30), (t - 0.5f) * 2.0f);
        }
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

    void draw_mode_switch()
    {
        const int mode = (int)values[G1_MODE] & 3;
        const float seg = G1_MODE_W / 4.0f;
        const float top = G1_STRIP_Y - G1_MODE_H * 0.5f;
        beginPath();
        roundedRect(G1_MODE_X, top, G1_MODE_W, G1_MODE_H, G1_MODE_H * 0.5f);
        fillColor(Color(208, 208, 206));
        fill();
        beginPath();
        roundedRect(G1_MODE_X + seg * mode, top, seg, G1_MODE_H, G1_MODE_H * 0.5f);
        fillColor(Color(35, 31, 32));
        fill();
        fontFaceId(font_bold);
        fontSize(4.8f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        for (int i = 0; i < 4; ++i) {
            fillColor(i == mode ? Color(240, 240, 240) : Color(110, 110, 110));
            text(G1_MODE_X + seg * (i + 0.5f), G1_STRIP_Y + 0.2f, g1_mode_short[i], NULL);
        }
        fontFaceId(font);
    }

    // What each knob does depends on the playback mode (the hardware
    // manual's descriptions, in our words).
    const char* knob_hint(int param) const
    {
        const int mode = (int)values[G1_MODE] & 3;
        switch (param) {
        case G1_POSITION:
            return mode == G1_MODE_LOOPING_DELAY ? "Position: delay time (where the loop starts)"
                 : mode == G1_MODE_SPECTRAL ? "Position: which part of the buffer is played"
                 : "Position: where in the recording grains start";
        case G1_SIZE:
            return mode == G1_MODE_GRANULAR ? "Size: grain length; left of noon plays grains backwards"
                 : mode == G1_MODE_STRETCH ? "Size: window size of the stretcher"
                 : mode == G1_MODE_LOOPING_DELAY ? "Size: loop length (and the pitch shifter's window)"
                 : "Size: frequency warping";
        case G1_PITCH:
            return "Pitch: transposition, -24 to +24 semitones (MIDI notes add to it)";
        case G1_DENSITY:
            return mode == G1_MODE_GRANULAR ? "Density: left of noon, regular grains; right, random; noon, none"
                 : mode == G1_MODE_SPECTRAL ? "Density: how often the spectrum updates; extremes add phase noise"
                 : "Density: diffusion";
        case G1_TEXTURE:
            return mode == G1_MODE_GRANULAR ? "Texture: grain envelope; past 3/4, diffusion"
                 : mode == G1_MODE_SPECTRAL ? "Texture: spectral quantization (blurs, then smears)"
                 : "Texture: filter, low-pass left of noon, high-pass right";
        default:
            return NULL;
        }
    }

    void draw_hint()
    {
        const char* hint = NULL;
        char buf[200];
        const g1_control* c = dragging ? dragging : hovered;
        const bool spectral = ((int)values[G1_MODE] & 3) == G1_MODE_SPECTRAL;
        if (status[0] && g1_now_ms() < status_until_ms) {
            hint = status;
        } else if (c) {
            hint = c->hint;
            if ((c->action == G1_ACT_LOAD || c->action == G1_ACT_SAVE) && spectral) {
                snprintf(buf, sizeof(buf), "%s (not in the spectral mode)",
                         c->action == G1_ACT_LOAD ? "Load" : "Save");
                hint = buf;
            } else if (c->kind == G1_LED) {
                hint = led_hint();
            } else if (c->action == G1_ACT_BLEND) {
                const int b = blend_select();
                snprintf(buf, sizeof(buf), "Blend: %s  %.0f%%  (Blend button or right click picks another)",
                         g1_blend_names[b], values[G1_DRY_WET + b] * 100.0f);
                hint = buf;
            } else if (c->kind == G1_JACK && c->param >= 0) {
                const float v = values[c->param];
                if (v == 0.0f)
                    snprintf(buf, sizeof(buf), "%s: unplugged (drag for a voltage; right click for presets)", c->hint);
                else if (g1_is_gate(c->param))
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, %s", c->hint, v, v > G1_GATE_THRESHOLD ? "high" : "low");
                else if (c->param == G1_VOCT_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V (%+.1f st)", c->hint, v, v * 12.0f);
                else if (c->param == G1_BLEND_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, to %s", c->hint, v, g1_blend_names[blend_select()]);
                else
                    snprintf(buf, sizeof(buf), "%s  %+.2f V", c->hint, v);
                hint = buf;
            } else if (c->param == G1_INPUT_GAIN) {
                snprintf(buf, sizeof(buf), "In gain: %+.1f dB", values[G1_INPUT_GAIN]);
                hint = buf;
            } else if (c->param == G1_PITCH) {
                snprintf(buf, sizeof(buf), "%s  %+.1f st", knob_hint(G1_PITCH),
                         g1_pitch_semitones(values[G1_PITCH]));
                hint = buf;
            } else if (c->action == G1_ACT_PARAM) {
                snprintf(buf, sizeof(buf), "%s  %.0f%%", knob_hint(c->param), values[c->param] * 100.0f);
                hint = buf;
            } else if (c->action == G1_ACT_BLEND_BUTTON) {
                snprintf(buf, sizeof(buf), "%s", c->hint);
                hint = buf;
            }
        } else if (hover_mode >= 0) {
            snprintf(buf, sizeof(buf), "Mode: %s", g1_mode_names[hover_mode]);
            hint = buf;
        }
        if (!hint || menu.open)
            return;
        mb_draw_hint(*this, hint, G1_PANEL_W, G1_RULE_Y, 5.6f, false);
    }

    const char* led_hint()
    {
        switch (ui_mode) {
        case G1_UI_BLEND_METER: return "LEDs: the four blend values (green, then amber, then red)";
        case G1_UI_QUALITY:
            snprintf(led_buf, sizeof(led_buf), "LEDs: quality, %s (click the Blend button for the next)",
                     g1_quality_names[(int)values[G1_QUALITY] & 3]);
            return led_buf;
        case G1_UI_BLENDING:
            snprintf(led_buf, sizeof(led_buf), "LEDs: the Blend knob sets %s (click the Blend button for the next)",
                     g1_blend_names[blend_select()]);
            return led_buf;
        case G1_UI_PLAYBACK_MODE:
            snprintf(led_buf, sizeof(led_buf), "LEDs: mode, %s (click the Blend button for the next)",
                     g1_mode_names[(int)values[G1_MODE] & 3]);
            return led_buf;
        default:
            return values[G1_FREEZE] > 0.5f ? "LEDs: output level (frozen)" : "LEDs: input level";
        }
    }

    // -----------------------------------------------------------------------
    // LEDs (ui.cc PaintLeds)

    void led_state(int i, int* red, int* green) const
    {
        *red = *green = 0;
        const long long now = g1_now_ms();
        int fade = (int)((now >> 1) & 255);
        fade = fade <= 127 ? (fade << 1) : 255 - (fade << 1);
        fade = fade * fade >> 8;
        switch (ui_mode) {
        case G1_UI_VU_METER: {
            // leds.h PaintBar, from the meter's peak through lut_db.
            const g1_shared* sh = g1_shared_of(getPluginInstancePointer());
            const float peak = sh ? sh->peak.load(std::memory_order_relaxed) : 0.0f;
            int idx = std::min(256, (int)(peak * 32768.0f) >> 7);
            if (idx < 1) idx = 1;
            if (idx > 255) idx = 255;
            int db = (int)(log2f(idx / 16.0f) * 8192.0f);
            if (db < 0)
                return;
            db = std::min(db, 32767) << 1;
            int st[4][2] = {};
            if (db >= 49152) {
                st[3][0] = (db - 49152) >> 6;
                st[2][0] = st[2][1] = 255;
                st[1][1] = st[0][1] = 255;
            } else if (db >= 32768) {
                st[2][0] = st[2][1] = (db - 32768) >> 6;
                st[1][1] = st[0][1] = 255;
            } else if (db >= 16384) {
                st[1][1] = (db - 16384) >> 6;
                st[0][1] = 255;
            } else {
                st[0][1] = db >> 6;
            }
            *red = std::min(255, st[i][0]);
            *green = std::min(255, st[i][1]);
            break;
        }
        case G1_UI_BLEND_METER: {
            // leds.h set_intensity: green, then amber, then red.
            const int v = (int)(values[G1_DRY_WET + i] * 255.0f);
            if (v < 128) {
                *green = v << 1;
            } else if (v < 192) {
                *green = 255;
                *red = (v - 128) << 2;
            } else {
                *green = 255 - ((v - 192) << 2);
                *red = 255;
            }
            *red = std::min(255, *red);
            *green = std::max(0, std::min(255, *green));
            break;
        }
        case G1_UI_QUALITY:
            if (i == ((int)values[G1_QUALITY] & 3))
                *red = 255;
            break;
        case G1_UI_BLENDING:
            if (i == blend_select())
                *green = 255;
            break;
        case G1_UI_PLAYBACK_MODE:
            if (i == ((int)values[G1_MODE] & 3)) {
                *red = 128 + (fade >> 1);
                *green = 255 - (fade >> 1);
            }
            break;
        }
    }

    // -----------------------------------------------------------------------
    // Mouse

    const g1_control* hit(float px, float py)
    {
        for (int i = 0; i < G1_CONTROL_COUNT; ++i) {
            const g1_control* c = &g1_controls[i];
            if (c->kind == G1_LIT_LABEL) {
                if (fabsf(px - c->x) <= c->r && fabsf(py - c->y) <= 3.5f)
                    return c;
                continue;
            }
            const float r = c->kind == G1_LED ? c->r * 2.0f : c->r;
            if (hypotf(px - c->x, py - c->y) <= r)
                return c;
        }
        return NULL;
    }

    int mode_segment_at(float px, float py) const
    {
        if (px < G1_MODE_X || px > G1_MODE_X + G1_MODE_W || fabsf(py - G1_STRIP_Y) > G1_MODE_H * 0.5f)
            return -1;
        return std::min(3, (int)((px - G1_MODE_X) / (G1_MODE_W / 4.0f)));
    }

    int blend_select() const { return (int)values[G1_BLEND_SELECT] & 3; }

    // The parameter a knob control edits.
    int control_param(const g1_control* c) const
    {
        return c->action == G1_ACT_BLEND ? G1_DRY_WET + blend_select() : c->param;
    }

    // Knobs draw and drag 0..1; Input Gain is stored in dB.
    float knob_value(const g1_control* c) const
    {
        const int p = control_param(c);
        if (p == G1_INPUT_GAIN)
            return (values[p] - G1_INPUT_GAIN_MIN) / (G1_INPUT_GAIN_MAX - G1_INPUT_GAIN_MIN);
        if (g1_is_jack(p))
            return (values[p] - G1_CV_MIN) / (G1_CV_MAX - G1_CV_MIN);
        return values[p];
    }

    static float knob_to_param(int param, float v)
    {
        if (param == G1_INPUT_GAIN)
            return G1_INPUT_GAIN_MIN + v * (G1_INPUT_GAIN_MAX - G1_INPUT_GAIN_MIN);
        if (g1_is_jack(param)) {
            // A detent at 0 V when crossing it, so a drag can't land on
            // "unplugged" by accident, but stays patched near 0 V.
            const float volts = G1_CV_MIN + v * (G1_CV_MAX - G1_CV_MIN);
            return volts == 0.0f ? 0.001f : volts;
        }
        return v;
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

    // -----------------------------------------------------------------------
    // Load and Save: the host's file dialog; the plugin does the work.

    void open_buffer_dialog(bool saving)
    {
        if (((int)values[G1_MODE] & 3) == G1_MODE_SPECTRAL) {
            show_status(saving ? "Save: not in the spectral mode (its buffer isn't audio)"
                               : "Load: not in the spectral mode (its buffer isn't audio)");
            return;
        }
        FileBrowserOptions opts;
        opts.saving = saving;
        opts.defaultName = saving ? "Granular 1 buffer.wav" : NULL;
        opts.title = saving ? "Save the buffer as WAV" : "Load an audio file into the buffer";
        browsing_save = saving;
        if (!openFileBrowser(opts))
            show_status("Can't open a file dialog");
    }

    void uiFileBrowserSelected(const char* filename) override
    {
        if (!filename || !*filename)
            return;
        char err[160];
        char path[4096];
        if (browsing_save) {
            // Add the extension if the dialog didn't.
            const size_t n = strlen(filename);
            const bool has_ext = n > 4 && strcasecmp(filename + n - 4, ".wav") == 0;
            snprintf(path, sizeof(path), "%s%s", filename, has_ext ? "" : ".wav");
            if (g1_save_file(getPluginInstancePointer(), path, err, sizeof(err)))
                show_status("Saved the buffer to %s", base_name(path));
            else
                show_status("Save failed: %s", err);
        } else {
            if (g1_load_file(getPluginInstancePointer(), filename, err, sizeof(err))) {
                // Freeze, or the input would record over it.
                tap_param(G1_FREEZE, 1.0f);
                show_status("Loaded %s (Freeze is on)", base_name(filename));
            } else {
                show_status("Load failed: %s", err);
            }
        }
        repaint();
    }

    static const char* base_name(const char* path)
    {
        const char* b = path;
        for (const char* p = path; *p; ++p)
            if (*p == '/' || *p == '\\')
                b = p + 1;
        return b;
    }

    // A message in the hint strip for a few seconds.
    void show_status(const char* fmt, ...)
    {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(status, sizeof(status), fmt, ap);
        va_end(ap);
        status_until_ms = g1_now_ms() + 4000;
        status_shown = true;
        repaint();
    }

    // Any button press or blend change keeps the LEDs' display up.
    void ui_touch() { last_event_ms = g1_now_ms(); }

    // A short click on the Blend button (ui.cc OnSwitchReleased).
    void blend_click()
    {
        switch (ui_mode) {
        case G1_UI_VU_METER:
        case G1_UI_BLEND_METER:
            ui_mode = G1_UI_BLENDING;
            break;
        case G1_UI_BLENDING:
            tap_param(G1_BLEND_SELECT, (float)((blend_select() + 1) & 3));
            break;
        case G1_UI_QUALITY:
            tap_param(G1_QUALITY, (float)(((int)values[G1_QUALITY] + 1) & 3));
            break;
        case G1_UI_PLAYBACK_MODE:
            tap_param(G1_MODE, (float)(((int)values[G1_MODE] + 1) & 3));
            break;
        }
        ui_touch();
    }

    bool onMouse(const MouseEvent& ev) override
    {
        mb_menu_note_event(&menu, ev.press, ev.time);
        const float s = getWidth() / G1_PANEL_W;
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        if (!menu.open && mb_screws_mouse(&screws, ev.press, ev.button == kMouseButtonLeft, px, py)) {
            repaint();
            return true;
        }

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
            && mb_cog_hit(G1_COG_X, G1_COG_Y, G1_COG_R, px, py)) {
            open_cog_menu(px, py);
            repaint();
            return true;
        }

        if (ev.button == kMouseButtonRight && ev.press) {
            const g1_control* c = hit(px, py);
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
                editParameter(control_param(dragging), false);
                dragging = NULL;
            }
            if (pressed && pressed->action == G1_ACT_BLEND_BUTTON && blend_press_ms > 0) {
                // Released before a long press fired: a click.
                blend_press_ms = 0;
                blend_click();
            }
            blend_press_ms = 0;
            pressed = NULL;
            repaint();
            return true;
        }

        const int seg = mode_segment_at(px, py);
        if (seg >= 0) {
            tap_param(G1_MODE, (float)seg);
            repaint();
            return true;
        }

        const g1_control* c = hit(px, py);
        if (!c)
            return false;
        pressed = c;

        switch (c->action) {
        case G1_ACT_PARAM:
        case G1_ACT_BLEND: {
            const int p = control_param(c);
            const uint32_t t = ev.time;
            const bool double_click = c == last_click && t - last_click_ms < 350;
            last_click = c;
            last_click_ms = t;
            if (double_click) {
                tap_param(p, default_value(p));
            } else {
                dragging = c;
                drag_y = py;
                drag_value = knob_value(c);
                editParameter(p, true);
            }
            break;
        }
        case G1_ACT_FREEZE:
            tap_param(G1_FREEZE, values[G1_FREEZE] > 0.5f ? 0.0f : 1.0f);
            break;
        case G1_ACT_TOGGLE:
            tap_param(c->param, values[c->param] > 0.5f ? 0.0f : 1.0f);
            break;
        case G1_ACT_BLEND_BUTTON:
            blend_press_ms = g1_now_ms();
            blend_long_done = false;
            break;
        case G1_ACT_LOAD:
        case G1_ACT_SAVE:
            open_buffer_dialog(c->action == G1_ACT_SAVE);
            break;
        default:
            break;
        }
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = getWidth() / G1_PANEL_W;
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
            const int p = control_param(dragging);
            set_param(p, knob_to_param(p, v));
            if (dragging->action == G1_ACT_BLEND)
                blend_touched();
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

        const g1_control* h = hit(px, py);
        const int m = mode_segment_at(px, py);
        const bool cog = mb_cog_hit(G1_COG_X, G1_COG_Y, G1_COG_R, px, py);
        if (h != hovered || m != hover_mode || cog != cog_hover) {
            hovered = h;
            hover_mode = m;
            cog_hover = cog;
            repaint();
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = getWidth() / G1_PANEL_W;
        if (mb_screws_scroll(&screws, ev.pos.getX() / s, ev.pos.getY() / s, (float)ev.delta.getY())) {
            repaint();
            return true;
        }
        const g1_control* c = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (!c || (c->action != G1_ACT_PARAM && c->action != G1_ACT_BLEND))
            return false;
        const float step = (ev.mod & kModifierShift) ? 0.002f : 0.02f;
        float v = knob_value(c) + (float)ev.delta.getY() * step;
        v = std::max(0.0f, std::min(1.0f, v));
        const int p = control_param(c);
        tap_param(p, knob_to_param(p, v));
        if (c->action == G1_ACT_BLEND)
            blend_touched();
        repaint();
        return true;
    }

    // Turning Blend shows the four blend values (ui.cc DoEvents).
    void blend_touched()
    {
        if (ui_mode == G1_UI_VU_METER || ui_mode == G1_UI_BLEND_METER || ui_mode == G1_UI_BLENDING) {
            ui_mode = G1_UI_BLEND_METER;
            ui_touch();
        }
    }

    // -----------------------------------------------------------------------
    // Right-click menus

    bool open_menu(const g1_control* c, float px, float py)
    {
        if (c->action == G1_ACT_BLEND_BUTTON) {
            mb_menu_clear(&menu, G1_MENU_BUTTON);
            // Values: 0..3 blend knob, 10..13 quality, 20..23 mode.
            static const char* blend[4] = { "Blend sets dry/wet", "Blend sets stereo spread",
                                            "Blend sets feedback", "Blend sets reverb" };
            for (int i = 0; i < 4; ++i)
                mb_menu_add(&menu, blend[i], (float)i);
            mb_menu_add(&menu, NULL, 0.0f);
            for (int i = 0; i < 4; ++i)
                mb_menu_add(&menu, g1_quality_names[i], 10.0f + i);
            mb_menu_add(&menu, NULL, 0.0f);
            for (int i = 0; i < 4; ++i)
                mb_menu_add(&menu, g1_mode_names[i], 20.0f + i);
            // One tick only: the blend knob's, the most used.
            menu.checked = blend_select();
            // Show the others' current choice in the labels' order instead.
            for (int i = 0; i < menu.count; ++i) {
                if (!menu.items[i])
                    continue;
                const int v = (int)menu.values[i];
                if ((v >= 10 && v < 14 && v - 10 == ((int)values[G1_QUALITY] & 3)) ||
                    (v >= 20 && v < 24 && v - 20 == ((int)values[G1_MODE] & 3))) {
                    snprintf(menu_labels[i], sizeof(menu_labels[i]), "%s  \xe2\x9c\x93",
                             menu.items[i]);
                    menu.items[i] = menu_labels[i];
                }
            }
        } else if (c->action == G1_ACT_PARAM || c->action == G1_ACT_BLEND) {
            mb_menu_clear(&menu, G1_MENU_PARAM);
            menu_param = control_param(c);
            if (c->action == G1_ACT_BLEND) {
                // Pick what the knob sets; values 100..103.
                static const char* blend[4] = { "Set dry/wet", "Set stereo spread",
                                                "Set feedback", "Set reverb" };
                for (int i = 0; i < 4; ++i)
                    mb_menu_add(&menu, blend[i], 100.0f + i);
                menu.checked = blend_select();
                mb_menu_add(&menu, NULL, 0.0f);
                mb_menu_add(&menu, "Reset to default", default_value(menu_param));
            } else if (g1_is_jack(menu_param)) {
                static const char* names[] = { "+5 V", "+2.5 V", "+1 V", "Patched, 0 V",
                                               "-1 V", "-2.5 V", "-5 V" };
                static const float volts[] = { 5.0f, 2.5f, 1.0f, 0.001f, -1.0f, -2.5f, -5.0f };
                for (int i = 0; i < 7; ++i) {
                    mb_menu_add(&menu, names[i], volts[i]);
                    if (fabsf(values[menu_param] - volts[i]) < 0.0005f)
                        menu.checked = i;
                }
                mb_menu_add(&menu, NULL, 0.0f);
                mb_menu_add(&menu, "Unplug", 0.0f);
                if (values[menu_param] == 0.0f)
                    menu.checked = menu.count - 1;
            } else if (menu_param == G1_PITCH) {
                static const char* names[16] = {
                    "-24 two octaves", "-12 octave", "-7 fifth", "-4 major third",
                    "-3 minor third", "-1 semitone", NULL, "Unison", NULL, NULL,
                    "+1 semitone", "+3 minor third", "+4 major third", "+7 fifth",
                    "+12 octave", "+24 two octaves" };
                for (int i = 15; i >= 0; --i) {
                    if (!names[i])
                        continue;
                    mb_menu_add(&menu, names[i], g1_pitch_notch_knob(i));
                    if (fabsf(g1_pitch_semitones(values[G1_PITCH]) - g1_pitch_notches[i]) < 0.05f)
                        menu.checked = menu.count - 1;
                }
            } else if (menu_param == G1_INPUT_GAIN) {
                static const char* names[] = { "+18 dB", "+12 dB", "+6 dB", "0 dB",
                                               "-6 dB", "-12 dB", "-18 dB" };
                static const float db[] = { 18, 12, 6, 0, -6, -12, -18 };
                for (int i = 0; i < 7; ++i) {
                    mb_menu_add(&menu, names[i], db[i]);
                    if (fabsf(values[G1_INPUT_GAIN] - db[i]) < 0.05f)
                        menu.checked = i;
                }
            } else {
                if (menu_param == G1_DENSITY && ((int)values[G1_MODE] & 3) == G1_MODE_GRANULAR) {
                    mb_menu_add(&menu, "Most random grains (fully right)", 1.0f);
                    mb_menu_add(&menu, "No grains (noon)", 0.5f);
                    mb_menu_add(&menu, "Most regular grains (fully left)", 0.0f);
                    mb_menu_add(&menu, NULL, 0.0f);
                }
                mb_menu_add(&menu, "Reset to default", default_value(menu_param));
                for (int i = 0; i < menu.count; ++i)
                    if (menu.items[i] && fabsf(menu.values[i] - values[menu_param]) < 0.0005f) {
                        menu.checked = i;
                        break;
                    }
            }
        } else {
            return false;
        }
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, G1_PANEL_W, G1_PANEL_H, 6.5f);
        hovered = NULL;
        return true;
    }

    void open_cog_menu(float px, float py)
    {
        mb_menu_clear(&menu, G1_MENU_COG);
        mb_midi_mode_add(&menu, &g1_midi, values, midi_labels);
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, G1_PANEL_W, G1_PANEL_H, 6.5f);
        hovered = NULL;
        cog_hover = false;
    }

    void menu_chosen(int i)
    {
        const float v = menu.values[i];
        if (menu.tag == G1_MENU_COG) {
            const int mode = mb_midi_mode_item(v);
            int p[5];
            float pv[5];
            const int n = mode >= 0 ? mb_midi_mode_values(&g1_midi, mode, p, pv) : 0;
            for (int k = 0; k < n; ++k)
                tap_param(p[k], pv[k]);
        } else if (menu.tag == G1_MENU_BUTTON) {
            if (v < 10.0f) {
                tap_param(G1_BLEND_SELECT, v);
                ui_mode = G1_UI_BLENDING;
            } else if (v < 20.0f) {
                tap_param(G1_QUALITY, v - 10.0f);
                ui_mode = G1_UI_QUALITY;
            } else {
                tap_param(G1_MODE, v - 20.0f);
                ui_mode = G1_UI_PLAYBACK_MODE;
            }
            ui_touch();
        } else if (v >= 100.0f) {
            tap_param(G1_BLEND_SELECT, v - 100.0f);
            ui_mode = G1_UI_BLENDING;
            ui_touch();
        } else {
            tap_param(menu_param, v);
        }
    }

    // -----------------------------------------------------------------------
    // Idle: long presses, the display's timeout, and the moving LEDs.

    void uiIdle() override
    {
        const long long now = g1_now_ms();

        if (status_shown && now >= status_until_ms) {
            status_shown = false;
            repaint();
        }

        // The Blend button's long presses fire while it is held
        // (ui.cc Poll), so the LEDs change under the finger.
        if (blend_press_ms > 0) {
            const long long held = now - blend_press_ms;
            if (held >= G1_VERY_LONG_PRESS_MS) {
                ui_mode = G1_UI_PLAYBACK_MODE;
                blend_press_ms = 0;
                ui_touch();
            } else if (held >= G1_LONG_PRESS_MS && !blend_long_done) {
                ui_mode = ui_mode == G1_UI_QUALITY ? G1_UI_VU_METER : G1_UI_QUALITY;
                blend_long_done = true;
                ui_touch();
            }
        }

        // Back to the meter after three seconds without a touch.
        if (ui_mode != G1_UI_VU_METER && blend_press_ms == 0 && !dragging &&
            now - last_event_ms > G1_UI_TIMEOUT_MS)
            ui_mode = G1_UI_VU_METER;

        int state[8];
        for (int i = 0; i < 4; ++i)
            led_state(i, &state[2 * i], &state[2 * i + 1]);
        bool changed = ui_mode != idle_mode;
        for (int i = 0; i < 8; ++i)
            if (abs(state[i] - idle_state[i]) > 2) {
                idle_state[i] = state[i];
                changed = true;
            }
        idle_mode = ui_mode;
        if (changed)
            repaint();
    }

private:
    static float default_value(int param)
    {
        switch (param) {
        case G1_POSITION: return 0.0f;
        case G1_DENSITY: return 0.7f;
        case G1_SPREAD:
        case G1_FEEDBACK:
        case G1_REVERB: return 0.0f;
        case G1_INPUT_GAIN: return 0.0f;
        case G1_MIDI_PITCH: case G1_MIDI_TRIGGER: return 0.0f;
        default: return g1_is_jack(param) ? 0.0f : 0.5f;    // jacks: unplugged
        }
    }

    float values[G1_PARAM_COUNT];
    FontId font = -1;
    FontId font_bold = -1;
    NanoImage logo;

    char status[256] = "";
    long long status_until_ms = 0;
    bool status_shown = false;
    bool browsing_save = false;

    const g1_control* hovered = NULL;
    const g1_control* pressed = NULL;
    const g1_control* dragging = NULL;
    int hover_mode = -1;
    float drag_y = 0.0f;
    float drag_value = 0.0f;
    const g1_control* last_click = NULL;
    uint32_t last_click_ms = 0;

    g1_ui_mode ui_mode = G1_UI_VU_METER;
    long long last_event_ms = 0;
    long long blend_press_ms = 0;
    bool blend_long_done = false;
    int idle_state[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    int idle_mode = -1;
    char led_buf[160];

    mb_menu menu = {};
    mb_screws screws;
    char menu_labels[MB_MENU_MAX][64];
    int menu_param = 0;
    bool menu_swallow_release = false;
    bool cog_hover = false;
    char midi_labels[MB_MIDI_MODE_COUNT][48];

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Granular1UI)
};

UI* createUI() { return new Granular1UI(); }

END_NAMESPACE_DISTRHO
