// Macro 1 panel.
//
// Laid out like the Braids front panel: every control sits at the
// position of its hole in Mutable's panel drawing
// (braids/hardware_design/panel/braids.ai), in points from the panel's
// top-left corner. The drawing is ours, made to look like the module;
// the module's paisley artwork is not used, nor any of Mutable's names.
//
// The display and the encoder work as the hardware's: turn to change the
// shape, click to get the settings menu, turn to pick a setting, click
// to edit it, click to go back. A click on the display lists what it
// shows; a right click on the encoder lists every setting. Buttons under
// the display (and the arrow keys, Enter and Escape) do the same as the
// encoder, plus Back, which goes up a level.
//
// Everything is drawn in panel points and scaled to the window, so the
// panel can be resized freely.

#include "DistrhoUI.hpp"

#include "macro1_params.h"
#include "fish_logo_png.h"
#include "font_bold_ttf.h"
#include "font_regular_ttf.h"
#include "mb_hint.h"
#include "mb_screw.h"
#include "mb_menu.h"
#include "mb_cog.h"
#include "mb_midi_mode.h"
#include "braids/resources.h"     // chr_characters, the display's segments

#include <math.h>
#include <chrono>
#include <stdio.h>
#include <string.h>

START_NAMESPACE_DISTRHO

// ---------------------------------------------------------------------------
// Panel geometry (points), from the hardware panel drawing.

static const float M1_PANEL_W = 229.05f;
static const float M1_PANEL_H = 363.82f;

// The MIDI switches, for the cog menu's MIDI modes (Off also turns
// MIDI Gate, the plugin's VCA, off).
static const mb_midi_switches m1_midi = { M1_MIDI_PITCH, { M1_MIDI_TRIGGER, -1, -1 }, M1_MIDI_GATE, "Trigger" };
static const float M1_UI_SCALE = 2.3f;      // default pixels per point

enum m1_kind {
    M1_KNOB,            // the six big knobs
    M1_KNOB_SMALL,      // Volume
    M1_ENCODER,
    M1_DISPLAY,
    M1_JACK,
    M1_VALUE_BOX,       // plugin-only setting in the strip, shows its value
    M1_LIT_LABEL,       // a word that lights up when its switch is on
    M1_NAV_BUTTON,      // under the display (not on the hardware); param: m1_nav
};

// The buttons under the display, alternates to the encoder.
enum m1_nav { M1_NAV_LEFT, M1_NAV_RIGHT, M1_NAV_ENTER, M1_NAV_BACK };
static const float M1_NAV_Y = 118.0f;
static const float M1_NAV_HALF_H = 4.6f;

struct m1_control {
    m1_kind kind;
    int param;          // -1 for the encoder and display
    float x, y;         // centre
    float r;            // drawn radius (half width for boxes and labels)
    const char* hint;
};

// The display window and the strip of plugin-only settings.
static const float M1_DISP_X0 = 12.98f, M1_DISP_X1 = 154.98f;
static const float M1_DISP_Y0 = 51.16f, M1_DISP_Y1 = 104.22f;
static const float M1_RULE_Y = 337.0f;      // the hardware's lower rule
static const float M1_STRIP_Y = 344.5f;
static const float M1_BOX_HALF = 15.0f;
static const float M1_JACK_Y = 314.56f;

static const m1_control m1_controls[] = {
    { M1_DISPLAY, -1, (M1_DISP_X0 + M1_DISP_X1) * 0.5f, (M1_DISP_Y0 + M1_DISP_Y1) * 0.5f,
      (M1_DISP_X1 - M1_DISP_X0) * 0.5f, NULL },
    { M1_ENCODER, -1, 190.04f, 77.24f, 12.5f, NULL },
    { M1_NAV_BUTTON, M1_NAV_LEFT,   26.0f, M1_NAV_Y, 10.0f, "Left: as turning the encoder left (key: Left arrow)" },
    { M1_NAV_BUTTON, M1_NAV_RIGHT,  50.0f, M1_NAV_Y, 10.0f, "Right: as turning the encoder right (key: Right arrow)" },
    { M1_NAV_BUTTON, M1_NAV_ENTER, 100.0f, M1_NAV_Y, 16.0f, "Enter: as clicking the encoder (key: Enter)" },
    { M1_NAV_BUTTON, M1_NAV_BACK,  138.0f, M1_NAV_Y, 16.0f, "Back: up a level, from a setting to the menu, from the menu to the shape (key: Escape)" },

    { M1_KNOB, M1_FINE,       39.02f, 154.54f, 14.0f, "Fine tune" },
    { M1_KNOB, M1_COARSE,    114.53f, 154.54f, 14.0f, "Coarse tune" },
    { M1_KNOB, M1_FM_AMOUNT, 190.04f, 154.54f, 14.0f, "FM attenuverter: depth of the FM jack (with Meta on: how far it moves the shape)" },
    { M1_KNOB, M1_TIMBRE,     39.02f, 230.06f, 14.0f, "Timbre" },
    { M1_KNOB, M1_MODULATION,114.53f, 230.06f, 14.0f, "Modulation: attenuverter for the Timbre jack" },
    { M1_KNOB, M1_COLOR,     190.04f, 230.06f, 14.0f, "Color" },

    { M1_JACK, M1_TRIG_CV,    21.04f, M1_JACK_Y, 9.3f, "Trigger (high above 1 V): strikes the oscillator and the envelope" },
    { M1_JACK, M1_VOCT_CV,    57.00f, M1_JACK_Y, 9.3f, "V/Oct CV, 1 V/oct, added to the MIDI note" },
    { M1_JACK, M1_FM_CV,      92.95f, M1_JACK_Y, 9.3f, "FM CV, through the FM attenuverter (with Meta on: picks the shape)" },
    { M1_JACK, M1_TIMBRE_CV, 128.91f, M1_JACK_Y, 9.3f, "Timbre CV, through the Modulation attenuverter" },
    { M1_JACK, M1_COLOR_CV,  164.87f, M1_JACK_Y, 9.3f, "Color CV" },
    // Where the OUT jack is (not on the hardware).
    { M1_KNOB_SMALL, M1_VOLUME, 208.00f, 311.5f, 8.6f, "Volume: the output level; full is the module's own level" },

    // MIDI switches (not on the hardware).
    { M1_LIT_LABEL, M1_MIDI_TRIGGER, 21.04f, 329.5f, 6.0f, "MIDI Trigger: notes fire the Trigger input (off: Trigger is only its jack)" },
    { M1_LIT_LABEL, M1_MIDI_PITCH,   57.00f, 329.5f, 6.0f, "MIDI Pitch: notes and pitch bend set V/Oct (off: V/Oct is only its jack, as with no note)" },
    { M1_LIT_LABEL, M1_MIDI_GATE,   208.00f, 325.8f, 8.0f, "MIDI Gate: a held note opens a VCA at its velocity (cuts the sound at note off; with Env VCA off, gives held notes)" },

    // Plugin-only and envelope settings, in the strip under the rule.
    { M1_VALUE_BOX, M1_VOICES,    40.0f, M1_STRIP_Y, M1_BOX_HALF, "Voices: 1 is the module; more play chords, one Braids voice each" },
    { M1_VALUE_BOX, M1_AD_ATTACK, 90.0f, M1_STRIP_Y, M1_BOX_HALF, "Envelope attack (the menu's \xe2\x86\x97" "ATT)" },
    { M1_VALUE_BOX, M1_AD_DECAY, 140.0f, M1_STRIP_Y, M1_BOX_HALF, "Envelope decay (the menu's \xe2\x86\x97" "DEC)" },
    { M1_VALUE_BOX, M1_AD_VCA,   190.0f, M1_STRIP_Y, M1_BOX_HALF, "Envelope to VCA: the envelope shapes the output (the menu's \xe2\x86\x97" "VCA)" },
};

static const int M1_CONTROL_COUNT = (int)(sizeof(m1_controls) / sizeof(m1_controls[0]));

static const Color M1_TEAL(0, 149, 161);
static const Color M1_RED(217, 54, 89);
static const Color M1_INK(35, 31, 32);

// Knob travel: 300 degrees, centred on 12 o'clock.
static const float M1_KNOB_ANGLE = 150.0f * (float)M_PI / 180.0f;

enum m1_menu_tag { M1_MENU_PARAM, M1_MENU_SETTINGS, M1_MENU_PAGES, M1_MENU_COG };

// Menus longer than this are split into pages.
static const int M1_PAGE = 24;
// Menu values that aren't parameter values.
static const float M1_MENU_MIDI = 1001.0f;
static const float M1_MENU_PAGE = 2000.0f;      // + page number

// The display's modes (ui.h): showing a setting's value, or the menu.
enum m1_disp_mode { M1_DISP_EDIT, M1_DISP_MENU };

// ---------------------------------------------------------------------------

class Macro1UI : public UI {
public:
    Macro1UI()
        : UI((uint)(M1_PANEL_W * M1_UI_SCALE), (uint)(M1_PANEL_H * M1_UI_SCALE))
    {
        mb_screws_init(&screws);
        for (int i = 0; i < M1_PARAM_COUNT; ++i)
            values[i] = default_value(i);
        font_bold = createFontFromMemory("bold", m1_font_bold_ttf, m1_font_bold_ttf_size, false);
        font = createFontFromMemory("regular", m1_font_regular_ttf, m1_font_regular_ttf_size, false);
        logo = createImageFromMemory((const uchar*)m1_fish_logo_png,
                                     m1_fish_logo_png_size, IMAGE_GENERATE_MIPMAPS);

        const double scale = getScaleFactor();
        const uint w = (uint)(M1_PANEL_W * M1_UI_SCALE * scale);
        const uint h = (uint)(M1_PANEL_H * M1_UI_SCALE * scale);
        // Keep the aspect, but don't let DPF scale the drawing: we scale
        // it ourselves from the window width, and mouse positions match.
        setGeometryConstraints((uint)(M1_PANEL_W * 1.2f * scale),
                               (uint)(M1_PANEL_H * 1.2f * scale), true, false);
        if (scale != 1.0)
            setSize(w, h);
    }

protected:
    // -----------------------------------------------------------------------
    // Host -> panel

    void parameterChanged(uint32_t index, float value) override
    {
        if (index < M1_PARAM_COUNT) {
            values[index] = value;
            repaint();
        }
    }

    // -----------------------------------------------------------------------
    // Drawing

    void onNanoDisplay() override
    {
        const float s = getWidth() / M1_PANEL_W;
        save();
        scale(s, s);
        if (font >= 0)
            fontFaceId(font);

        draw_panel();
        draw_markings();
        for (int i = 0; i < M1_CONTROL_COUNT; ++i)
            draw_control(&m1_controls[i]);
        mb_cog_draw(this, M1_COG_X, M1_COG_Y, M1_COG_R, cog_hover, Color(240, 240, 238));
        draw_hint();
        restore();
        if (font >= 0)
            fontFaceId(font);
        mb_menu_draw(&menu, this, s);
    }

    void draw_panel()
    {
        beginPath();
        rect(0, 0, M1_PANEL_W, M1_PANEL_H);
        fillPaint(linearGradient(0, 0, 0, M1_PANEL_H, Color(240, 240, 238), Color(226, 226, 224)));
        fill();

        // Mounting screws.
        const float holes[4][2] = { { 21.24f, 8.49f }, { 208.22f, 8.49f },
                                    { 21.24f, 355.33f }, { 208.22f, 355.33f } };
        mb_screws_draw(&screws, this, holes);

        // Patterned band under the title.
        beginPath();
        rect(0, 23.0f, M1_PANEL_W, 6.0f);
        fillColor(Color(214, 214, 212));
        fill();
        strokeColor(Color(244, 244, 242));
        strokeWidth(0.5f);
        beginPath();
        for (float x = -3.0f; x < M1_PANEL_W + 3.0f; x += 6.0f) {
            moveTo(x, 26.0f);
            lineTo(x + 3.0f, 24.0f);
            lineTo(x + 6.0f, 26.0f);
            lineTo(x + 3.0f, 28.0f);
            closePath();
        }
        stroke();

        // Title: the plugin's name where the module has its own.
        fillColor(M1_INK);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fontSize(13.0f);
        text(M1_PANEL_W * 0.5f, 13.0f, "Macro 1", NULL);

        // The rules above and below the jacks.
        beginPath();
        rect(6.0f, 277.8f, M1_PANEL_W - 12.0f, 1.2f);
        rect(6.0f, M1_RULE_Y, M1_PANEL_W - 12.0f, 1.2f);
        fillColor(Color(196, 196, 194));
        fill();

        // Maker, between the lower mounting holes.
        draw_logo(76.0f, 351.0f, 12.0f);
        fillColor(M1_INK);
        fontSize(7.0f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        text(91.0f, 355.3f, "Little Fish Audio", NULL);

        // The output block.
        beginPath();
        roundedRect(192.8f, 285.3f, 31.2f, 45.1f, 3.0f);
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

    void label(float x, float y, const char* t, float size = 7.6f, Color c = M1_INK)
    {
        fontFaceId(font_bold);
        fontSize(size);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(c);
        text(x, y, t, NULL);
        fontFaceId(font);
    }

    // A label in a coloured pill, as the module marks its timbre and
    // color controls.
    void pill(float x, float y, const char* t, Color bg, float size = 7.0f)
    {
        fontFaceId(font_bold);
        fontSize(size);
        Rectangle<float> b;
        textBounds(0, 0, t, NULL, b);
        const float w = b.getWidth() + size * 1.3f, h = size * 1.45f;
        beginPath();
        roundedRect(x - w * 0.5f, y - h * 0.5f, w, h, 1.6f);
        fillColor(bg);
        fill();
        label(x, y + 0.2f, t, size, Color(255, 255, 255));
    }

    void dotted(float x0, float y0, float x1, float y1)
    {
        const float len = hypotf(x1 - x0, y1 - y0);
        const int n = (int)(len / 2.6f);
        fillColor(M1_INK);
        for (int i = 0; i <= n; ++i) {
            const float t = n ? (float)i / n : 0.0f;
            beginPath();
            circle(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 0.45f);
            fill();
        }
    }

    // A minus | plus mark over an attenuverter.
    void minus_plus(float x, float y)
    {
        for (int i = 0; i < 2; ++i) {
            const float cx = x + (i ? 13.5f : -13.5f);
            beginPath();
            circle(cx, y, 3.2f);
            fillColor(M1_INK);
            fill();
            beginPath();
            rect(cx - 1.8f, y - 0.4f, 3.6f, 0.8f);
            if (i)
                rect(cx - 0.4f, y - 1.8f, 0.8f, 3.6f);
            fillColor(Color(255, 255, 255));
            fill();
        }
        beginPath();
        rect(x - 0.35f, y - 3.5f, 0.7f, 7.0f);
        fillColor(M1_INK);
        fill();
    }

    void draw_markings()
    {
        dotted(156.5f, 77.24f, 173.5f, 77.24f);
        label(190.04f, 106.8f, "EDIT");
        minus_plus(190.04f, 128.3f);
        label(39.02f, 186.0f, "FINE");
        label(114.53f, 186.0f, "COARSE");
        label(190.04f, 186.0f, "FM");
        minus_plus(114.53f, 204.2f);
        pill(39.02f, 262.6f, "TIMBRE", M1_TEAL);
        pill(114.53f, 262.6f, "MODULATION", M1_TEAL);
        pill(190.04f, 262.6f, "COLOR", M1_RED);

        label(21.04f, 294.0f, "TRIG", 7.0f);
        label(57.00f, 294.0f, "V/OCT", 7.0f);
        label(92.95f, 294.0f, "FM", 7.0f);
        pill(128.91f, 294.0f, "TIMBRE", M1_TEAL, 6.6f);
        pill(164.87f, 294.0f, "COLOR", M1_RED, 6.6f);
        label(208.4f, 293.0f, "VOLUME", 5.0f, Color(240, 240, 240));
    }

    void draw_control(const m1_control* c)
    {
        switch (c->kind) {
        case M1_KNOB:
            draw_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case M1_KNOB_SMALL:
            draw_small_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case M1_ENCODER:
            draw_encoder(c);
            break;
        case M1_DISPLAY:
            draw_display(c);
            break;
        case M1_JACK:
            draw_jack(c->x, c->y, c->r);
            draw_voltage(c, values[c->param]);
            break;
        case M1_LIT_LABEL: {
            const bool on = values[c->param] > 0.5f;
            const Color lit(226, 118, 0);
            const bool dark = c->param == M1_MIDI_GATE;     // on the output block
            if (on && !dark) {
                beginPath();
                roundedRect(c->x - c->r - 2.0f, c->y - 3.0f, c->r * 2.0f + 4.0f, 6.0f, 3.0f);
                fillPaint(radialGradient(c->x, c->y, 1.5f, c->r + 2.0f,
                                         Color(255, 190, 60, 55), Color(255, 190, 60, 0)));
                fill();
            }
            label(c->x, c->y, c->param == M1_MIDI_GATE ? "MIDI GATE" : "MIDI", 4.2f,
                  on ? (dark ? Color(255, 176, 60) : lit) : (dark ? Color(150, 148, 149) : Color(168, 168, 166)));
            break;
        }
        case M1_VALUE_BOX:
            draw_value_box(c);
            break;
        case M1_NAV_BUTTON:
            draw_nav_button(c);
            break;
        }
    }

    void draw_nav_button(const m1_control* c)
    {
        const bool down = pressed == c;
        const float y = c->y + (down ? 0.4f : 0.0f);
        beginPath();
        roundedRect(c->x - c->r + 0.3f, c->y - M1_NAV_HALF_H + 0.8f, c->r * 2.0f, M1_NAV_HALF_H * 2.0f, 2.0f);
        fillColor(Color(0, 0, 0, 50));
        fill();
        beginPath();
        roundedRect(c->x - c->r, y - M1_NAV_HALF_H, c->r * 2.0f, M1_NAV_HALF_H * 2.0f, 2.0f);
        fillPaint(linearGradient(0, y - M1_NAV_HALF_H, 0, y + M1_NAV_HALF_H,
                                 down ? Color(30, 30, 32) : Color(66, 66, 68),
                                 down ? Color(40, 40, 42) : Color(24, 24, 26)));
        fill();
        if (hovered == c) {
            strokeColor(Color(120, 118, 119));
            strokeWidth(0.5f);
            stroke();
        }
        if (c->param == M1_NAV_LEFT || c->param == M1_NAV_RIGHT) {
            const float d = c->param == M1_NAV_LEFT ? -1.0f : 1.0f;
            beginPath();
            moveTo(c->x + d * 2.4f, y);
            lineTo(c->x - d * 1.8f, y - 2.6f);
            lineTo(c->x - d * 1.8f, y + 2.6f);
            closePath();
            fillColor(Color(235, 235, 235));
            fill();
        } else {
            label(c->x, y + 0.2f, c->param == M1_NAV_ENTER ? "ENTER" : "BACK", 5.0f, Color(235, 235, 235));
        }
    }

    void draw_value_box(const m1_control* c)
    {
        char t[32];
        const int v = (int)(values[c->param] + 0.5f);
        switch (c->param) {
        case M1_VOICES:
            snprintf(t, sizeof(t), "%d VOICE%s", v, v == 1 ? "" : "S");
            break;
        case M1_AD_ATTACK:
            snprintf(t, sizeof(t), "ATTACK %d", v);
            break;
        case M1_AD_DECAY:
            snprintf(t, sizeof(t), "DECAY %d", v);
            break;
        case M1_AD_VCA:
            snprintf(t, sizeof(t), "ENV VCA %s", v ? "ON" : "OFF");
            break;
        default:
            t[0] = 0;
        }
        beginPath();
        roundedRect(c->x - c->r, c->y - 3.2f, c->r * 2.0f, 6.4f, 1.5f);
        fillColor(dragging == c ? Color(190, 190, 188) : Color(208, 208, 206));
        fill();
        fontFaceId(font_bold);
        fontSize(4.4f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(M1_INK);
        text(c->x, c->y + 0.2f, t, NULL);
        fontFaceId(font);
    }

    static float knob_angle(float v) { return (2.0f * v - 1.0f) * M1_KNOB_ANGLE; }

    // A big black knob with a white line, as the module's.
    void draw_knob(float x, float y, float r, float v)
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
            moveTo(x + sinf(a) * r * 0.86f, y - cosf(a) * r * 0.86f);
            lineTo(x + sinf(a) * r * 0.96f, y - cosf(a) * r * 0.96f);
            stroke();
        }
        beginPath();
        circle(x, y, r * 0.78f);
        fillPaint(radialGradient(x - r * 0.2f, y - r * 0.3f, r * 0.1f, r * 0.78f,
                                 Color(52, 52, 54), Color(24, 24, 26)));
        fill();
        save();
        translate(x, y);
        rotate(knob_angle(v));
        beginPath();
        roundedRect(-r * 0.06f, -r * 0.92f, r * 0.12f, r * 0.5f, r * 0.04f);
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

    // The encoder: a knurled knob that turns in detents, with a dot.
    void draw_encoder(const m1_control* c)
    {
        const float x = c->x, y = c->y, r = c->r * (pressed == c ? 0.96f : 1.0f);
        beginPath();
        circle(x + 0.6f, y + 1.2f, r);
        fillColor(Color(0, 0, 0, 60));
        fill();
        beginPath();
        circle(x, y, r);
        fillPaint(radialGradient(x, y - r * 0.3f, r * 0.2f, r, Color(70, 70, 72), Color(22, 22, 24)));
        fill();
        strokeColor(Color(90, 90, 92));
        strokeWidth(0.5f);
        for (int i = 0; i < 36; ++i) {
            const float a = i * 2.0f * (float)M_PI / 36.0f + encoder_turn * 2.0f * (float)M_PI / 24.0f;
            beginPath();
            moveTo(x + sinf(a) * r * 0.82f, y - cosf(a) * r * 0.82f);
            lineTo(x + sinf(a) * r * 0.97f, y - cosf(a) * r * 0.97f);
            stroke();
        }
        const float a = encoder_turn * 2.0f * (float)M_PI / 24.0f;
        beginPath();
        circle(x + sinf(a) * r * 0.55f, y - cosf(a) * r * 0.55f, r * 0.08f);
        fillColor(Color(210, 210, 210));
        fill();
    }

    // The four-character display: dark glass, the text in lit segments
    // (drawn as plain letters in four cells).
    void draw_display(const m1_control* c)
    {
        beginPath();
        roundedRect(M1_DISP_X0, M1_DISP_Y0, M1_DISP_X1 - M1_DISP_X0, M1_DISP_Y1 - M1_DISP_Y0, 2.8f);
        fillColor(Color(28, 26, 27));
        fill();
        if (hovered == c) {
            strokeColor(Color(120, 118, 119));
            strokeWidth(0.6f);
            stroke();
        }

        if ((int)values[M1_DISPLAY_STYLE] == M1_DISPLAY_TEXT)
            draw_display_text();
        else
            draw_display_segments();
    }

    // The display as text in a font, one character per cell.
    void draw_display_text()
    {
        char txt[32];
        display_text(txt, sizeof(txt));

        // Split into up to four characters (UTF-8 aware), right-aligned
        // short words as the module pads them.
        const char* chars[4];
        int lens[4];
        int n = 0;
        for (const char* p = txt; *p && n < 4;) {
            int len = 1;
            const unsigned char b = (unsigned char)*p;
            if (b >= 0xF0) len = 4; else if (b >= 0xE0) len = 3; else if (b >= 0xC0) len = 2;
            chars[n] = p;
            lens[n] = len;
            ++n;
            p += len;
        }
        const float cell_w = 29.0f, cell_h = 38.0f;
        const float x0 = (M1_DISP_X0 + M1_DISP_X1) * 0.5f - cell_w * 2.0f;
        const float yc = (M1_DISP_Y0 + M1_DISP_Y1) * 0.5f;
        const Color lit(120, 236, 120);
        fontFaceId(font_bold);
        fontSize(30.0f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        for (int i = 0; i < 4; ++i) {
            const float cx = x0 + cell_w * (i + 0.5f);
            // An unlit cell.
            beginPath();
            roundedRect(cx - cell_w * 0.42f, yc - cell_h * 0.5f, cell_w * 0.84f, cell_h, 1.5f);
            fillColor(Color(38, 36, 37));
            fill();
            if (i < n && !(lens[i] == 1 && chars[i][0] == ' ')) {
                char one[5];
                memcpy(one, chars[i], (size_t)lens[i]);
                one[lens[i]] = 0;
                fontBlur(6.0f);
                fillColor(Color(lit.red, lit.green, lit.blue, 0.55f));
                text(cx, yc + 1.0f, one, NULL);
                fontBlur(0.0f);
                fillColor(lit);
                text(cx, yc + 1.0f, one, NULL);
            }
        }
        fontFaceId(font);
    }

    // The display as the module's: four 14-segment characters, lit from
    // the firmware's own character table (resources.cc chr_characters),
    // unlit segments faintly visible.
    void draw_display_segments()
    {
        char txt[8];
        segment_text(txt);
        const float cell_w = 29.0f, cell_h = 38.0f;
        const float x0 = (M1_DISP_X0 + M1_DISP_X1) * 0.5f - cell_w * 2.0f;
        const float yc = (M1_DISP_Y0 + M1_DISP_Y1) * 0.5f;
        for (int i = 0; i < 4; ++i) {
            const uint16_t bits = braids::chr_characters[(uint8_t)txt[i]];
            const float cx = x0 + cell_w * (i + 0.5f);
            draw_segments(cx - cell_w * 0.36f, yc - cell_h * 0.42f, cell_w * 0.72f, cell_h * 0.84f, bits);
        }
    }

    // One character. The bit of each segment in chr_characters, found
    // from characters of known shape ('-', '0', 'A', 'L', 'J', 'K', '/',
    // '\\', 'I', '<', '>'): bits 0 and 1 are unused.
    void draw_segments(float x, float y, float w, float h, uint16_t bits)
    {
        // Ends of each segment in the cell (0..1), then its bit.
        struct seg { float x0, y0, x1, y1; int bit; bool diag; };
        const float l = 0.0f, r = 1.0f, c = 0.5f, t = 0.0f, m = 0.5f, b = 1.0f;
        static const seg segs[14] = {
            { l, t, r, t, 15, false },  // top
            { r, t, r, m, 14, false },  // upper right
            { r, m, r, b, 13, false },  // lower right
            { l, b, r, b, 12, false },  // bottom
            { l, m, l, b, 11, false },  // lower left
            { l, t, l, m, 10, false },  // upper left
            { l, m, c, m, 2, false },   // middle, left half
            { c, m, r, m, 6, false },   // middle, right half
            { c, t, c, m, 8, false },   // centre, upper
            { c, m, c, b, 4, false },   // centre, lower
            { l, t, c, m, 9, true },    // diagonal, upper left
            { r, t, c, m, 7, true },    // diagonal, upper right
            { c, m, l, b, 3, true },    // diagonal, lower left
            { c, m, r, b, 5, true },    // diagonal, lower right
        };
        const Color lit(120, 236, 120);
        const Color glow(120, 236, 120, 0.28f);
        const Color off(44, 42, 43);
        const float thick = w * 0.13f;
        const float slant = w * 0.12f;      // the italic lean of LED displays
        for (int pass = 0; pass < 3; ++pass) {
            for (int i = 0; i < 14; ++i) {
                const seg& sg = segs[i];
                const bool on = (bits >> sg.bit) & 1;
                if ((pass == 0) == on)      // pass 0: unlit; 1: glow; 2: lit
                    continue;
                // Endpoints in panel points, leaning right towards the top.
                float ax = x + sg.x0 * w + (0.5f - sg.y0) * slant, ay = y + sg.y0 * h;
                float bx = x + sg.x1 * w + (0.5f - sg.y1) * slant, by = y + sg.y1 * h;
                float dx = bx - ax, dy = by - ay;
                const float len = sqrtf(dx * dx + dy * dy);
                dx /= len;
                dy /= len;
                // Gaps at the joints; the diagonals keep clear of the bars.
                const float gap = sg.diag ? thick * 1.1f : thick * 0.18f;
                ax += dx * gap; ay += dy * gap;
                bx -= dx * gap; by -= dy * gap;
                const float nx = -dy * thick * 0.5f, ny = dx * thick * 0.5f;
                const float tip = sg.diag ? thick * 0.25f : thick * 0.5f;
                beginPath();
                moveTo(ax, ay);
                lineTo(ax + dx * tip + nx, ay + dy * tip + ny);
                lineTo(bx - dx * tip + nx, by - dy * tip + ny);
                lineTo(bx, by);
                lineTo(bx - dx * tip - nx, by - dy * tip - ny);
                lineTo(ax + dx * tip - nx, ay + dy * tip - ny);
                closePath();
                if (pass == 0) {
                    fillColor(off);
                    fill();
                } else if (pass == 1) {
                    strokeColor(glow);
                    strokeWidth(thick * 1.4f);
                    lineJoin(ROUND);
                    stroke();
                } else {
                    fillColor(lit);
                    fill();
                }
            }
        }
    }

    // What the segment display shows, in the firmware's character codes:
    // shape names as the module spells them, with its waveform glyphs;
    // the envelope arrow as its glyph (0x8F). Always four characters.
    void segment_text(char out[8]) const
    {
        const m1_setting* st = &m1_settings[disp_setting];
        if (disp_mode == M1_DISP_EDIT && st->param == M1_SHAPE) {
            const int v = values[M1_META] > 0.5f ? active_shape() : setting_value(st);
            snprintf(out, 8, "%s", m1_shape_segments[v]);
        } else {
            char txt[32];
            display_text(txt, sizeof(txt));
            int n = 0;
            for (const unsigned char* p = (const unsigned char*)txt; *p && n < 4;) {
                if (p[0] == 0xE2 && p[1] == 0x86 && p[2] == 0x97) {     // the arrow
                    out[n++] = (char)0x8F;
                    p += 3;
                } else if (*p >= 0x80) {
                    out[n++] = '?';
                    ++p;
                    while ((*p & 0xC0) == 0x80)
                        ++p;
                } else {
                    out[n++] = (char)*p++;
                }
            }
            out[n] = 0;
        }
        for (int n = (int)strlen(out); n < 4; ++n)
            out[n] = ' ';
        out[4] = 0;
    }

    // What the display shows (ui.cc RefreshDisplay): in edit mode the
    // setting's value, in the menu the setting's name.
    void display_text(char* out, int size) const
    {
        const m1_setting* st = &m1_settings[disp_setting];
        if (disp_mode == M1_DISP_MENU) {
            snprintf(out, size, "%s", st->name);
            return;
        }
        int v = setting_value(st);
        if (st->param == M1_SHAPE && values[M1_META] > 0.5f)
            v = active_shape();
        if (st->values)
            snprintf(out, size, "%s", st->values[v]);
        else
            snprintf(out, size, "%4d", v);
    }

    int setting_value(const m1_setting* st) const
    {
        int v = (int)(values[st->param] + 0.5f);
        return v < 0 ? 0 : (v > st->max ? st->max : v);
    }

    int active_shape() const
    {
        const m1_shared* sh = m1_shared_of(const_cast<Macro1UI*>(this)->getPluginInstancePointer());
        const int a = sh ? sh->active_shape.load(std::memory_order_relaxed) : -1;
        return a < 0 || a >= M1_SHAPE_COUNT ? setting_value(&m1_settings[0]) : a;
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
    void draw_voltage(const m1_control* c, float v)
    {
        if (v == 0.0f)
            return;
        const float a0 = -0.5f * (float)M_PI;
        const float a1 = a0 + v / M1_CV_MAX * 2.0f * (float)M_PI * 0.999f;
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

    // The control under the mouse (or being dragged) says what it is.
    void draw_hint()
    {
        const char* hint = NULL;
        char buf[220];
        const m1_control* c = dragging ? dragging : hovered;
        const int shape = setting_value(&m1_settings[0]);
        if (c) {
            hint = c->hint;
            if (c->kind == M1_DISPLAY || c->kind == M1_ENCODER) {
                const m1_setting* st = &m1_settings[disp_setting];
                const char* what = c->kind == M1_ENCODER
                    ? "turn: drag or scroll; click: menu; right click: every setting"
                    : "click for a list";
                if (disp_mode == M1_DISP_MENU) {
                    snprintf(buf, sizeof(buf), "Menu: %s (%s)", st->title, what);
                } else if (st->param == M1_SHAPE) {
                    snprintf(buf, sizeof(buf), "%s%s (%s)", values[M1_META] > 0.5f ? "Meta: " : "",
                             m1_shape_names[active_shape()], what);
                } else {
                    char val[40];
                    value_name(st, setting_value(st), val, sizeof(val));
                    snprintf(buf, sizeof(buf), "%s: %s (%s)", st->title, val, what);
                }
                hint = buf;
            } else if (m1_is_jack(c->param)) {
                const float v = values[c->param];
                if (v == 0.0f)
                    snprintf(buf, sizeof(buf), "%s: unplugged (drag for a voltage; right click for presets)", c->hint);
                else if (c->param == M1_TRIG_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, %s", c->hint, v, v > M1_GATE_THRESHOLD ? "high" : "low");
                else if (c->param == M1_VOCT_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V (%+.1f st)", c->hint, v, v * 12.0f);
                else
                    snprintf(buf, sizeof(buf), "%s  %+.2f V", c->hint, v);
                hint = buf;
            } else if (c->param == M1_TIMBRE || c->param == M1_COLOR) {
                const char* what = c->param == M1_TIMBRE ? m1_help[shape].timbre : m1_help[shape].color;
                snprintf(buf, sizeof(buf), "%s: %s  %.0f%%", c->hint, what, values[c->param] * 100.0f);
                hint = buf;
            } else if (c->param == M1_COARSE) {
                snprintf(buf, sizeof(buf), "Coarse  %+.1f semitones from the MIDI note",
                         (values[M1_COARSE] * 2.0f - 1.0f) * 48.0f);
                hint = buf;
            } else if (c->param == M1_FINE) {
                snprintf(buf, sizeof(buf), "Fine  %+.0f cents", (values[M1_FINE] * 2.0f - 1.0f) * 100.0f);
                hint = buf;
            } else if (c->param == M1_VOLUME) {
                const float v = values[M1_VOLUME];
                if (v < 0.001f)
                    snprintf(buf, sizeof(buf), "Volume  off");
                else
                    snprintf(buf, sizeof(buf), "Volume  %.1f dB", 40.0f * log10f(v));
                hint = buf;
            } else if (c->param == M1_FM_AMOUNT || c->param == M1_MODULATION) {
                snprintf(buf, sizeof(buf), "%s  %+.0f%%", c->hint, (values[c->param] * 2.0f - 1.0f) * 100.0f);
                hint = buf;
            }
        }
        if (!hint || menu.open)
            return;
        // Above the rule, wrapping upward: the strip is below it.
        mb_draw_hint(*this, hint, M1_PANEL_W, M1_RULE_Y, 5.2f, true);
    }

    // A setting's value in words, for hints and menus.
    static void value_name(const m1_setting* st, int v, char* out, int size)
    {
        switch (st->param) {
        case M1_SHAPE:     snprintf(out, size, "%s  %s", m1_shape_short[v], m1_shape_names[v]); return;
        case M1_QUANTIZER: snprintf(out, size, "%s", m1_scale_names[v]); return;
        case M1_OCTAVE:
            if (v == 2) snprintf(out, size, "0 (no shift)");
            else snprintf(out, size, "%+d octave%s", v - 2, v == 1 || v == 3 ? "" : "s");
            return;
        default: break;
        }
        if (st->values)
            snprintf(out, size, "%s", st->values[v]);
        else
            snprintf(out, size, "%d", v);
    }

    // -----------------------------------------------------------------------
    // The encoder (ui.cc OnIncrement, OnClick)

    void encoder_turn_by(int dir)
    {
        encoder_turn += dir;
        if (disp_mode == M1_DISP_MENU) {
            disp_setting = std::max(0, std::min(M1_SETTING_COUNT - 1, disp_setting + dir));
        } else {
            const m1_setting* st = &m1_settings[disp_setting];
            const int v = std::max(0, std::min(st->max, setting_value(st) + dir));
            if (v != setting_value(st))
                tap_param(st->param, (float)v);
        }
        repaint();
    }

    void encoder_click()
    {
        if (disp_mode == M1_DISP_EDIT) {
            disp_mode = M1_DISP_MENU;
        } else {
            disp_mode = M1_DISP_EDIT;
            from_menu = true;
        }
        repaint();
    }

    // Back (not on the hardware): up a level. A setting opened from the
    // menu goes back to the menu; the menu goes back to the shape, where
    // the module starts.
    void nav_back()
    {
        if (menu.open) {
            menu.open = false;
        } else if (disp_mode == M1_DISP_MENU) {
            disp_mode = M1_DISP_EDIT;
            disp_setting = 0;
            from_menu = false;
        } else if (from_menu) {
            disp_mode = M1_DISP_MENU;
            from_menu = false;
        }
        repaint();
    }

    void nav(int which)
    {
        switch (which) {
        case M1_NAV_LEFT:  encoder_turn_by(-1); break;
        case M1_NAV_RIGHT: encoder_turn_by(1); break;
        case M1_NAV_ENTER: encoder_click(); break;
        case M1_NAV_BACK:  nav_back(); break;
        }
    }

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (!ev.press)
            return false;
        switch (ev.key) {
        case kKeyLeft:   if (menu.open) return false; nav(M1_NAV_LEFT); return true;
        case kKeyRight:  if (menu.open) return false; nav(M1_NAV_RIGHT); return true;
        case kKeyEnter:  if (menu.open) return false; nav(M1_NAV_ENTER); return true;
        case kKeyEscape: nav(M1_NAV_BACK); return true;
        default: return false;
        }
    }

    // -----------------------------------------------------------------------
    // Mouse

    const m1_control* hit(float px, float py)
    {
        for (int i = 0; i < M1_CONTROL_COUNT; ++i) {
            const m1_control* c = &m1_controls[i];
            if (c->kind == M1_VALUE_BOX || c->kind == M1_LIT_LABEL) {
                if (fabsf(px - c->x) <= c->r && fabsf(py - c->y) <= 3.3f)
                    return c;
            } else if (c->kind == M1_NAV_BUTTON) {
                if (fabsf(px - c->x) <= c->r && fabsf(py - c->y) <= M1_NAV_HALF_H)
                    return c;
            } else if (c->kind == M1_DISPLAY) {
                if (px >= M1_DISP_X0 && px <= M1_DISP_X1 && py >= M1_DISP_Y0 && py <= M1_DISP_Y1)
                    return c;
            } else if (hypotf(px - c->x, py - c->y) <= c->r + 0.8f)
                return c;
        }
        return NULL;
    }

    static bool is_stepped(int param)
    {
        if (param == M1_VOICES)
            return true;
        for (int s = 0; s < M1_SETTING_COUNT; ++s)
            if (m1_settings[s].param == param)
                return true;
        return false;
    }

    static void param_range(int param, float* lo, float* hi)
    {
        *lo = 0.0f;
        *hi = 1.0f;
        if (m1_is_jack(param)) { *lo = M1_CV_MIN; *hi = M1_CV_MAX; }
        else if (param == M1_VOICES) { *lo = 1.0f; *hi = M1_MAX_VOICES; }
        else {
            for (int s = 0; s < M1_SETTING_COUNT; ++s)
                if (m1_settings[s].param == param)
                    *hi = (float)m1_settings[s].max;
        }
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
        if (m1_is_jack(param) && x == 0.0f)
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

    bool onMouse(const MouseEvent& ev) override
    {
        mb_menu_note_event(&menu, ev.press, ev.time);
        const float s = getWidth() / M1_PANEL_W;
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
                menu.open = false;
                if (i >= 0)
                    menu_chosen(i, px, py);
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
            && mb_cog_hit(M1_COG_X, M1_COG_Y, M1_COG_R, px, py)) {
            open_cog_menu(px, py);
            repaint();
            return true;
        }

        if (ev.button == kMouseButtonRight && ev.press) {
            const m1_control* c = hit(px, py);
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
                if (dragging->param >= 0)
                    editParameter(dragging->param, false);
                // An encoder press that didn't turn it is a click.
                if (dragging->kind == M1_ENCODER && !encoder_moved)
                    encoder_click();
                dragging = NULL;
            }
            pressed = NULL;
            repaint();
            return true;
        }

        const m1_control* c = hit(px, py);
        if (!c)
            return false;
        pressed = c;

        if (c->kind == M1_NAV_BUTTON) {
            nav(c->param);
        } else if (c->kind == M1_DISPLAY) {
            open_display_menu(px, py, 0);
        } else if (c->kind == M1_ENCODER) {
            dragging = c;
            drag_y = py;
            encoder_moved = false;
        } else if (c->kind == M1_LIT_LABEL) {
            tap_param(c->param, values[c->param] > 0.5f ? 0.0f : 1.0f);
        } else if (c->param == M1_AD_VCA) {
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
        const float s = getWidth() / M1_PANEL_W;
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        if (mb_screws_motion(&screws, py)) {
            repaint();
            return true;
        }

        if (dragging && dragging->kind == M1_ENCODER) {
            // A detent every 8 points of travel.
            const float d = drag_y - py;
            if (fabsf(d) >= 8.0f) {
                const int steps = (int)(d / 8.0f);
                for (int i = 0; i < abs(steps); ++i)
                    encoder_turn_by(steps > 0 ? 1 : -1);
                drag_y -= steps * 8.0f;
                encoder_moved = true;
            }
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

        const m1_control* h = hit(px, py);
        const bool cog = mb_cog_hit(M1_COG_X, M1_COG_Y, M1_COG_R, px, py);
        if (h != hovered || cog != cog_hover) {
            hovered = h;
            cog_hover = cog;
            repaint();
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = getWidth() / M1_PANEL_W;
        if (mb_screws_scroll(&screws, ev.pos.getX() / s, ev.pos.getY() / s, (float)ev.delta.getY())) {
            repaint();
            return true;
        }
        const m1_control* c = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (!c || c->kind == M1_LIT_LABEL || c->kind == M1_NAV_BUTTON)
            return false;
        const int dir = ev.delta.getY() > 0 ? 1 : -1;
        if (c->kind == M1_ENCODER || c->kind == M1_DISPLAY) {
            encoder_turn_by(dir);
            return true;
        }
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
    // Menus

    // The display's list: the settings (in the menu) or the values of
    // the setting shown, in pages when long.
    void open_display_menu(float px, float py, int page)
    {
        if (disp_mode == M1_DISP_MENU) {
            open_settings_menu(px, py);
            return;
        }
        const m1_setting* st = &m1_settings[disp_setting];
        mb_menu_clear(&menu, M1_MENU_PARAM);
        menu_param = st->param;
        const int count = st->max + 1;
        const int pages = (count + M1_PAGE - 1) / M1_PAGE;
        page = std::max(0, std::min(pages - 1, page));
        if (page > 0) {
            mb_menu_add(&menu, "\xe2\x96\xb2 Previous", M1_MENU_PAGE + page - 1);
            mb_menu_add(&menu, NULL, 0.0f);
        }
        const int v = setting_value(st);
        for (int i = page * M1_PAGE; i < std::min(count, (page + 1) * M1_PAGE); ++i) {
            char val[40];
            value_name(st, i, val, sizeof(val));
            snprintf(menu_labels[menu.count], sizeof(menu_labels[0]), "%s", val);
            mb_menu_add(&menu, menu_labels[menu.count], (float)i);
            if (i == v)
                menu.checked = menu.count - 1;
        }
        if (page < pages - 1) {
            mb_menu_add(&menu, NULL, 0.0f);
            mb_menu_add(&menu, "\xe2\x96\xbc More", M1_MENU_PAGE + page + 1);
        }
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, M1_PANEL_W, M1_PANEL_H, 5.6f);
        hovered = NULL;
    }

    void open_settings_menu(float px, float py)
    {
        mb_menu_clear(&menu, M1_MENU_SETTINGS);
        for (int s = 0; s < M1_SETTING_COUNT; ++s) {
            char val[40];
            value_name(&m1_settings[s], setting_value(&m1_settings[s]), val, sizeof(val));
            snprintf(menu_labels[s], sizeof(menu_labels[0]), "%s: %s", m1_settings[s].title, val);
            mb_menu_add(&menu, menu_labels[s], (float)s);
            if (s == disp_setting)
                menu.checked = s;
        }
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, M1_PANEL_W, M1_PANEL_H, 5.6f);
        hovered = NULL;
    }

    bool open_menu(const m1_control* c, float px, float py)
    {
        if (c->kind == M1_NAV_BUTTON)
            return false;
        if (c->kind == M1_ENCODER) {
            open_settings_menu(px, py);
            return true;
        }
        if (c->kind == M1_DISPLAY) {
            open_display_menu(px, py, page_of_current());
            return true;
        }
        mb_menu_clear(&menu, M1_MENU_PARAM);
        menu_param = c->param;
        if (c->param == M1_VOCT_CV) {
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
        } else if (m1_is_jack(c->param)) {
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
            if (c->param == M1_TRIG_CV || c->param == M1_VOCT_CV) {
                const bool trig = c->param == M1_TRIG_CV;
                const bool on = values[trig ? M1_MIDI_TRIGGER : M1_MIDI_PITCH] > 0.5f;
                mb_menu_add(&menu, NULL, 0.0f);
                if (trig)
                    mb_menu_add(&menu, on ? "MIDI notes fire it: on (click for off)"
                                          : "MIDI notes fire it: off (click for on)", M1_MENU_MIDI);
                else
                    mb_menu_add(&menu, on ? "MIDI notes set it: on (click for off)"
                                          : "MIDI notes set it: off (click for on)", M1_MENU_MIDI);
            }
        } else if (c->param == M1_VOICES) {
            static const char* names[M1_MAX_VOICES] = { "1 voice (the module)", "2 voices", "3 voices",
                "4 voices", "5 voices", "6 voices", "7 voices", "8 voices" };
            for (int i = 0; i < M1_MAX_VOICES; ++i) {
                mb_menu_add(&menu, names[i], (float)(i + 1));
                if ((int)values[M1_VOICES] == i + 1)
                    menu.checked = i;
            }
        } else if (c->param == M1_AD_ATTACK || c->param == M1_AD_DECAY) {
            for (int i = 15; i >= 0; --i) {
                snprintf(menu_labels[15 - i], sizeof(menu_labels[0]), "%d%s", i,
                         i == (int)default_value(c->param) ? " (default)" : "");
                mb_menu_add(&menu, menu_labels[15 - i], (float)i);
                if ((int)(values[c->param] + 0.5f) == i)
                    menu.checked = 15 - i;
            }
        } else if (c->kind == M1_LIT_LABEL || c->param == M1_AD_VCA) {
            mb_menu_add(&menu, "On", 1.0f);
            mb_menu_add(&menu, "Off", 0.0f);
            menu.checked = values[c->param] > 0.5f ? 0 : 1;
        } else {
            add_special_positions(c->param);
            mb_menu_add(&menu, "Reset to default", default_value(c->param));
            for (int i = 0; i < menu.count; ++i)
                if (menu.items[i] && fabsf(menu.values[i] - values[c->param]) < 0.0005f) {
                    menu.checked = i;
                    break;
                }
        }
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, M1_PANEL_W, M1_PANEL_H, 6.5f);
        hovered = NULL;
        return true;
    }

    int page_of_current() const
    {
        if (disp_mode == M1_DISP_MENU)
            return 0;
        return setting_value(&m1_settings[disp_setting]) / M1_PAGE;
    }

    // The positions where a knob does something special.
    void add_special_positions(int param)
    {
        switch (param) {
        case M1_FM_AMOUNT:
        case M1_MODULATION:
            mb_menu_add(&menu, "Full, positive (fully right)", 1.0f);
            mb_menu_add(&menu, "Off (noon)", 0.5f);
            mb_menu_add(&menu, "Full, inverted (fully left)", 0.0f);
            break;
        case M1_VOLUME:
            mb_menu_add(&menu, "0 dB (the module)", 1.0f);
            mb_menu_add(&menu, "-6 dB", 0.70795f);
            mb_menu_add(&menu, "-12 dB", 0.50119f);
            mb_menu_add(&menu, "-24 dB", 0.25119f);
            break;
        case M1_COARSE: {
            static const char* names[] = { "+4 octaves", "+2 octaves", "+1 octave", "The MIDI note (noon)",
                                           "-1 octave", "-2 octaves", "-4 octaves" };
            static const float st[] = { 48, 24, 12, 0, -12, -24, -48 };
            for (int i = 0; i < 7; ++i)
                mb_menu_add(&menu, names[i], 0.5f + st[i] / 96.0f);
            break;
        }
        case M1_FINE:
            mb_menu_add(&menu, "+1 semitone", 1.0f);
            mb_menu_add(&menu, "In tune (noon)", 0.5f);
            mb_menu_add(&menu, "-1 semitone", 0.0f);
            break;
        default:
            return;
        }
        mb_menu_add(&menu, NULL, 0.0f);
    }

    // The settings cog, under the title strip at the right edge, as on
    // the other modules: plugin-only options.
    static constexpr float M1_COG_X = 221.5f;
    static constexpr float M1_COG_Y = 37.0f;
    static constexpr float M1_COG_R = 4.2f;

    char midi_labels[MB_MIDI_MODE_COUNT][48];

    void open_cog_menu(float px, float py)
    {
        mb_menu_clear(&menu, M1_MENU_COG);
        mb_menu_add(&menu, "Display: segments, as the module", (float)M1_DISPLAY_SEGMENTS);
        mb_menu_add(&menu, "Display: plain text", (float)M1_DISPLAY_TEXT);
        menu.checked = (int)values[M1_DISPLAY_STYLE] == M1_DISPLAY_TEXT ? 1 : 0;
        mb_midi_mode_add(&menu, &m1_midi, values, midi_labels);
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, M1_PANEL_W, M1_PANEL_H, 5.6f);
        hovered = NULL;
        cog_hover = false;
    }

    void menu_chosen(int i, float px, float py)
    {
        const float v = menu.values[i];
        if (menu.tag == M1_MENU_COG && mb_midi_mode_item(v) >= 0) {
            int p[5];
            float pv[5];
            const int n = mb_midi_mode_values(&m1_midi, mb_midi_mode_item(v), p, pv);
            for (int k = 0; k < n; ++k)
                tap_param(p[k], pv[k]);
        } else if (menu.tag == M1_MENU_COG) {
            tap_param(M1_DISPLAY_STYLE, v);
        } else if (menu.tag == M1_MENU_SETTINGS) {
            // Jump to that setting, showing its value, as after a click
            // in the hardware's menu.
            disp_setting = (int)v;
            disp_mode = M1_DISP_EDIT;
            from_menu = true;
        } else if (v >= M1_MENU_PAGE) {
            open_display_menu(menu.x, menu.y, (int)(v - M1_MENU_PAGE));
            (void)px; (void)py;
        } else if (v == M1_MENU_MIDI) {
            const int mp = menu_param == M1_VOCT_CV ? M1_MIDI_PITCH : M1_MIDI_TRIGGER;
            tap_param(mp, values[mp] > 0.5f ? 0.0f : 1.0f);
        } else {
            tap_param(menu_param, v);
        }
    }

    // Redraw when the shape playing (Meta) changes.
    void uiIdle() override
    {
        const int a = active_shape();
        if (a != idle_shape) {
            idle_shape = a;
            if (values[M1_META] > 0.5f)
                repaint();
        }
    }
    int idle_shape = -1;

private:
    static float default_value(int param)
    {
        if (m1_is_jack(param))
            return 0.0f;    // unplugged
        switch (param) {
        case M1_SHAPE: case M1_META: case M1_TRIG_SOURCE: case M1_AD_ATTACK:
        case M1_AD_FM: case M1_AD_TIMBRE: case M1_AD_COLOR: case M1_MIDI_GATE:
        case M1_QUANTIZER: case M1_ROOT: case M1_FLATTEN: case M1_DRIFT:
        case M1_SIGNATURE:
            return 0.0f;
        case M1_BITS: case M1_RATE: return 6.0f;
        case M1_TRIG_DELAY: return 1.0f;
        case M1_AD_DECAY: return 8.0f;
        case M1_OCTAVE: return 2.0f;
        case M1_VOICES: case M1_MIDI_TRIGGER: case M1_MIDI_PITCH: case M1_AD_VCA: case M1_VOLUME:
            return 1.0f;
        default: return 0.5f;
        }
    }

    float values[M1_PARAM_COUNT];
    FontId font = -1;
    FontId font_bold = -1;
    NanoImage logo;

    const m1_control* hovered = NULL;
    bool cog_hover = false;
    const m1_control* pressed = NULL;
    const m1_control* dragging = NULL;
    float drag_y = 0.0f;
    float drag_value = 0.0f;
    bool encoder_moved = false;
    int encoder_turn = 0;
    const m1_control* last_click = NULL;
    uint32_t last_click_ms = 0;

    m1_disp_mode disp_mode = M1_DISP_EDIT;
    int disp_setting = 0;       // index in m1_settings; 0 is the shape
    bool from_menu = false;     // the setting shown was opened from the menu

    mb_menu menu = {};
    mb_screws screws;
    char menu_labels[MB_MENU_MAX][64];
    int menu_param = 0;
    bool menu_swallow_release = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Macro1UI)
};

UI* createUI() { return new Macro1UI(); }

END_NAMESPACE_DISTRHO
