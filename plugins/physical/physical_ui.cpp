// Physical Synth panel.
//
// Laid out like the Elements front panel: every control sits at the
// position of its hole in Mutable's panel drawing
// (elements/hardware_design/panel/elements.ai), in points from the
// panel's top-left corner. The drawing is ours, made to look like the
// module (the rosettes behind the big knobs are our own pattern); none
// of Mutable's artwork or names are used.
//
// Everything is drawn in panel points and scaled to the window, so the
// panel can be resized freely.

#include "DistrhoUI.hpp"

#include "elements/dsp/multistage_envelope.h"   // for the Contour window

#include "physical_params.h"
#include "fish_logo_png.h"
#include "font_bold_ttf.h"
#include "font_regular_ttf.h"
#include "mb_hint.h"
#include "mb_screw.h"
#include "mb_menu.h"
#include "mb_midi_mode.h"
#include "mb_tuning.h"

#include <math.h>
#include <chrono>
#include <stdio.h>
#include <string.h>

START_NAMESPACE_DISTRHO

// ---------------------------------------------------------------------------
// Panel geometry (points), from the hardware panel drawing.

static const float PS_PANEL_W = 488.98f;
static const float PS_PANEL_H = 364.25f;

// The MIDI switches, for the settings menu's MIDI modes.
static const mb_midi_switches ps_midi = { PS_MIDI_PITCH, { PS_MIDI_GATE, PS_MIDI_STRENGTH, -1 }, -1, "Gate" };
static const float PS_UI_SCALE = 2.0f;      // default pixels per point

enum ps_kind {
    PS_KNOB_LARGE,      // Flow, Mallet, Geometry, Brightness
    PS_KNOB_MEDIUM,
    PS_KNOB_SMALL,      // attenuverters, Volume
    PS_BUTTON_PLAY,     // the Play button, with the gate LED in it
    PS_LED,             // exciter and resonator LEDs
    PS_JACK,
    PS_INPUT_JACK,      // EXT IN: a switch, plugged when the input goes there
    PS_VALUE_BOX,       // plugin-only setting under the jacks, shows its value
    PS_LIT_LABEL,       // a word that lights up when its switch is on
};

struct ps_control {
    ps_kind kind;
    int param;          // the parameter; for LEDs 0 exciter, 1 resonator
    float x, y;         // centre
    float r;            // drawn radius (half width for boxes and labels)
    const char* hint;
};

// The strip of plugin-only settings, under the jacks.
static const float PS_STRIP_Y = 336.0f;
static const float PS_RULE_Y = 346.0f;
static const float PS_BOX_HALF = 23.0f;
// Half the height of a value box.
static float ps_box_half_h(float) { return 4.4f; }

// Columns and rows of the drawing.
static const float PS_TOP_Y = 60.08f;
static const float PS_BIG_Y = 136.89f;
static const float PS_MID_Y = 213.69f;
static const float PS_ATT_Y = 270.27f;
static const float PS_JACK_Y = 314.29f;
static const float PS_COL_L = 30.77f;
static const float PS_COL_R = 64.89f;
static const float PS_DIVIDER_X = 283.55f;

static const float PS_R_MED = 12.5f;
static const float PS_R_BIG = 17.0f;
static const float PS_R_SMALL = 7.6f;
static const float PS_R_JACK = 8.2f;

static const ps_control ps_controls[] = {
    // Top row
    { PS_KNOB_MEDIUM, PS_CONTOUR,      47.83f, PS_TOP_Y, PS_R_MED, "Contour: the envelope, from percussive (left) through AD to slow swells (right)" },
    { PS_KNOB_MEDIUM, PS_BOW_LEVEL,   115.10f, PS_TOP_Y, PS_R_MED, "Bow: level of the bow exciter (continuous friction, shaped by the envelope)" },
    { PS_KNOB_MEDIUM, PS_BLOW_LEVEL,  182.48f, PS_TOP_Y, PS_R_MED, "Blow: level of the blow exciter (breath noise; the last third adds the tube)" },
    { PS_KNOB_MEDIUM, PS_STRIKE_LEVEL, 249.87f, PS_TOP_Y, PS_R_MED, "Strike: level of the strike exciter (past 80%, the raw strike bleeds into the output)" },
    { PS_KNOB_MEDIUM, PS_COARSE,      317.25f, PS_TOP_Y, PS_R_MED, "Coarse" },
    { PS_KNOB_MEDIUM, PS_FINE,        384.63f, PS_TOP_Y, PS_R_MED, "Fine" },
    { PS_KNOB_MEDIUM, PS_FM_AMOUNT,   452.01f, PS_TOP_Y, PS_R_MED, "FM attenuverter: depth of the FM input (quartic: fine near noon)" },

    // Play, the big knobs, the LEDs
    { PS_BUTTON_PLAY, PS_PLAY,         47.83f, 123.88f, 11.0f, "Play: a gate while held (the gate LED shows the gate from any source)" },
    { PS_KNOB_LARGE,  PS_FLOW,        135.78f, PS_BIG_Y, PS_R_BIG, "Flow: the air flow of the blow exciter, from steady to turbulent and granular" },
    { PS_KNOB_LARGE,  PS_MALLET,      229.19f, PS_BIG_Y, PS_R_BIG, "Mallet: synthetic mallets (soft to hard), then sampled sticks and brushes, then bouncing particles" },
    { PS_KNOB_LARGE,  PS_GEOMETRY,    337.93f, PS_BIG_Y, PS_R_BIG, "Geometry" },
    { PS_KNOB_LARGE,  PS_BRIGHTNESS,  431.34f, PS_BIG_Y, PS_R_BIG, "Brightness: how much the high modes ring (dark wood to bright glass)" },
    { PS_LED,         0,              182.48f, 163.39f, 4.6f, "Exciter level" },
    { PS_LED,         1,              384.63f, 163.39f, 4.6f, "Resonator level" },

    // Timbre row
    { PS_KNOB_MEDIUM, PS_BOW_TIMBRE,    115.10f, PS_MID_Y, PS_R_MED, "Bow timbre: the bow's friction, smooth to rough" },
    { PS_KNOB_MEDIUM, PS_BLOW_TIMBRE,   182.48f, PS_MID_Y, PS_R_MED, "Blow timbre: the colour of the breath noise" },
    { PS_KNOB_MEDIUM, PS_STRIKE_TIMBRE, 249.87f, PS_MID_Y, PS_R_MED, "Strike timbre: the mallet's brightness, the samples' speed, the particles' density" },
    { PS_KNOB_MEDIUM, PS_DAMPING,       317.25f, PS_MID_Y, PS_R_MED, "Damping: how fast the resonator dies away" },
    { PS_KNOB_MEDIUM, PS_POSITION,      384.63f, PS_MID_Y, PS_R_MED, "Position: where the resonator is excited (comb filtering of the modes)" },
    { PS_KNOB_MEDIUM, PS_SPACE,         452.01f, PS_MID_Y, PS_R_MED, "Space: mono to stereo, then reverb (CV past the end freezes the reverb)" },

    // Attenuverters
    { PS_KNOB_SMALL, PS_BOW_TIMBRE_AMT,    108.93f, PS_ATT_Y, PS_R_SMALL, "Bow timbre attenuverter" },
    { PS_KNOB_SMALL, PS_FLOW_AMT,          145.71f, PS_ATT_Y, PS_R_SMALL, "Flow attenuverter" },
    { PS_KNOB_SMALL, PS_BLOW_TIMBRE_AMT,   182.48f, PS_ATT_Y, PS_R_SMALL, "Blow timbre attenuverter" },
    { PS_KNOB_SMALL, PS_MALLET_AMT,        219.26f, PS_ATT_Y, PS_R_SMALL, "Mallet attenuverter" },
    { PS_KNOB_SMALL, PS_STRIKE_TIMBRE_AMT, 256.03f, PS_ATT_Y, PS_R_SMALL, "Strike timbre attenuverter" },
    { PS_KNOB_SMALL, PS_DAMPING_AMT,       311.08f, PS_ATT_Y, PS_R_SMALL, "Damping attenuverter" },
    { PS_KNOB_SMALL, PS_GEOMETRY_AMT,      347.86f, PS_ATT_Y, PS_R_SMALL, "Geometry attenuverter" },
    { PS_KNOB_SMALL, PS_POSITION_AMT,      384.63f, PS_ATT_Y, PS_R_SMALL, "Position attenuverter" },
    { PS_KNOB_SMALL, PS_BRIGHTNESS_AMT,    421.40f, PS_ATT_Y, PS_R_SMALL, "Brightness attenuverter" },
    { PS_KNOB_SMALL, PS_SPACE_AMT,         458.18f, PS_ATT_Y, PS_R_SMALL, "Space attenuverter" },

    // Jacks. Each input is a voltage, -5..+5 V, dragged like a knob;
    // 0 V is unplugged.
    { PS_JACK, PS_VOCT_CV,          PS_COL_L, 182.23f, PS_R_JACK, "V/Oct CV, 1 V/oct, added to the MIDI note" },
    { PS_JACK, PS_FM_CV,            PS_COL_R, 182.23f, PS_R_JACK, "FM CV (through the FM attenuverter)" },
    { PS_JACK, PS_GATE_CV,          PS_COL_L, 226.25f, PS_R_JACK, "Gate (high above 1 V), as holding Play" },
    { PS_JACK, PS_STRENGTH_CV,      PS_COL_R, 226.25f, PS_R_JACK, "Strength CV: the excitation's accent, 3 dB per volt" },
    { PS_JACK, PS_BOW_TIMBRE_CV,    108.93f, PS_JACK_Y, PS_R_JACK, "Bow timbre CV" },
    { PS_JACK, PS_FLOW_CV,          145.71f, PS_JACK_Y, PS_R_JACK, "Flow CV" },
    { PS_JACK, PS_BLOW_TIMBRE_CV,   182.48f, PS_JACK_Y, PS_R_JACK, "Blow timbre CV" },
    { PS_JACK, PS_MALLET_CV,        219.26f, PS_JACK_Y, PS_R_JACK, "Mallet CV" },
    { PS_JACK, PS_STRIKE_TIMBRE_CV, 256.03f, PS_JACK_Y, PS_R_JACK, "Strike timbre CV" },
    { PS_JACK, PS_DAMPING_CV,       311.08f, PS_JACK_Y, PS_R_JACK, "Damping CV" },
    { PS_JACK, PS_GEOMETRY_CV,      347.86f, PS_JACK_Y, PS_R_JACK, "Geometry CV" },
    { PS_JACK, PS_POSITION_CV,      384.63f, PS_JACK_Y, PS_R_JACK, "Position CV" },
    { PS_JACK, PS_BRIGHTNESS_CV,    421.40f, PS_JACK_Y, PS_R_JACK, "Brightness CV" },
    { PS_JACK, PS_SPACE_CV,         458.18f, PS_JACK_Y, PS_R_JACK, "Space CV" },

    // The external inputs: the plugin's audio input, summed to mono,
    // goes to each one that is plugged.
    { PS_INPUT_JACK, PS_INPUT_BLOW,   PS_COL_L, PS_ATT_Y, PS_R_JACK, NULL },
    { PS_INPUT_JACK, PS_INPUT_STRIKE, PS_COL_R, PS_ATT_Y, PS_R_JACK, NULL },
    // Output section, where the OUT L and OUT R jacks are.
    { PS_KNOB_SMALL, PS_VOLUME, 47.83f, PS_JACK_Y, PS_R_SMALL, "Volume" },

    // MIDI switches under the jacks they drive (not on the hardware).
    { PS_LIT_LABEL, PS_MIDI_PITCH,    PS_COL_L, 194.58f, 7.0f, "MIDI Pitch: notes and pitch bend set V/Oct (off: V/Oct is only its jack, as with no note)" },
    { PS_LIT_LABEL, PS_MIDI_GATE,     PS_COL_L, 238.6f, 7.0f, "MIDI Gate: notes drive the Gate (off: the gate is only Play and its jack)" },
    { PS_LIT_LABEL, PS_MIDI_STRENGTH, PS_COL_R, 238.6f, 7.0f, "MIDI Strength: velocity is the Strength (64 is the unpatched strength)" },

    // Plugin-only settings, in the strip under the jacks.
    { PS_VALUE_BOX, PS_VOICES,          127.0f, PS_STRIP_Y, PS_BOX_HALF, "Voices: 1 is the module; more play chords, one whole Elements voice each" },
    { PS_VALUE_BOX, PS_INPUT_GAIN,      182.48f, PS_STRIP_Y, PS_BOX_HALF, "Input gain, for the external input (the audio input, summed to mono)" },
    { PS_VALUE_BOX, PS_RESONATOR_MODEL, 347.86f, PS_STRIP_Y, PS_BOX_HALF, "Resonator model (the hardware's hidden setting)" },
    { PS_VALUE_BOX, PS_OMINOUS,         421.40f, PS_STRIP_Y, PS_BOX_HALF, "Ominous Voice: the hardware's easter egg, two FM voices through resonant filters (the knobs change roles)" },
};

static const int PS_CONTROL_COUNT = (int)(sizeof(ps_controls) / sizeof(ps_controls[0]));

// Section colours: blow red, strike teal.
static const Color PS_RED(222, 30, 72);
static const Color PS_TEAL(0, 152, 160);
static const Color PS_INK(35, 31, 32);

// Knob travel: 300 degrees, centred on 12 o'clock.
static const float PS_KNOB_ANGLE = 150.0f * (float)M_PI / 180.0f;

// ---------------------------------------------------------------------------

class PhysicalSynthUI : public UI {
public:
    PhysicalSynthUI()
        : UI((uint)(PS_PANEL_W * PS_UI_SCALE), (uint)(PS_PANEL_H * PS_UI_SCALE))
    {
        mb_screws_init(&screws);
        for (int i = 0; i < PS_PARAM_COUNT; ++i)
            values[i] = default_value(i);
        font_bold = createFontFromMemory("bold", ps_font_bold_ttf, ps_font_bold_ttf_size, false);
        font = createFontFromMemory("regular", ps_font_regular_ttf, ps_font_regular_ttf_size, false);
        logo = createImageFromMemory((const uchar*)ps_fish_logo_png,
                                     ps_fish_logo_png_size, IMAGE_GENERATE_MIPMAPS);

        const double scale = getScaleFactor();
        const uint w = (uint)(PS_PANEL_W * PS_UI_SCALE * scale);
        const uint h = (uint)(PS_PANEL_H * PS_UI_SCALE * scale);
        // Keep the aspect, but don't let DPF scale the drawing: we scale
        // it ourselves from the window width, and mouse positions match.
        setGeometryConstraints((uint)(PS_PANEL_W * 1.0f * scale),
                               (uint)(PS_PANEL_H * 1.0f * scale), true, false);
        if (scale != 1.0)
            setSize(w, h);
    }

protected:
    // -----------------------------------------------------------------------
    // Host -> panel

    void parameterChanged(uint32_t index, float value) override
    {
        if (index < PS_PARAM_COUNT) {
            values[index] = value;
            repaint();
        }
    }

    // -----------------------------------------------------------------------
    // Drawing

    void onNanoDisplay() override
    {
        const float s = getWidth() / PS_PANEL_W;
        save();
        scale(s, s);
        if (font >= 0)
            fontFaceId(font);

        draw_panel();
        draw_markings();
        draw_tuning_marks();
        mb_cog_draw(this, PS_COG_X, PS_COG_Y, PS_COG_R, settings_hover, Color(240, 240, 238));
        for (int i = 0; i < PS_CONTROL_COUNT; ++i)
            draw_control(&ps_controls[i]);
        draw_hint();
        if (dragging && dragging->param == PS_CONTOUR)
            draw_envelope_window(dragging);
        restore();
        if (font >= 0)
            fontFaceId(font);
        mb_menu_draw(&menu, this, s);
    }

    void draw_panel()
    {
        // Brushed-aluminium white.
        beginPath();
        rect(0, 0, PS_PANEL_W, PS_PANEL_H);
        fillPaint(linearGradient(0, 0, 0, PS_PANEL_H, Color(240, 240, 238), Color(226, 226, 224)));
        fill();

        // Mounting screws.
        const float holes[4][2] = { { 21.71f, 8.49f }, { 467.19f, 8.49f },
                                    { 21.71f, 355.02f }, { 467.19f, 355.02f } };
        mb_screws_draw(&screws, this, holes);

        // Patterned band under the title.
        beginPath();
        rect(0, 21.5f, PS_PANEL_W, 8.0f);
        fillColor(Color(214, 214, 212));
        fill();
        strokeColor(Color(244, 244, 242));
        strokeWidth(0.6f);
        beginPath();
        for (float x = -4.0f; x < PS_PANEL_W + 4.0f; x += 8.0f) {
            moveTo(x, 25.5f);
            lineTo(x + 4.0f, 22.5f);
            lineTo(x + 8.0f, 25.5f);
            lineTo(x + 4.0f, 28.5f);
            closePath();
        }
        stroke();

        // Title: the plugin's name where the module has its own.
        fillColor(PS_INK);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fontSize(13.0f);
        text(PS_PANEL_W * 0.5f, 12.5f, "Physical Synth", NULL);

        // Footer rule and maker.
        beginPath();
        rect(8.0f, PS_RULE_Y, PS_PANEL_W - 16.0f, 1.2f);
        fillColor(Color(196, 196, 194));
        fill();
        draw_logo(205.0f, 350.0f, 14.0f);
        fillColor(PS_INK);
        fontSize(8.0f);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        text(222.0f, 355.0f, "Little Fish Audio", NULL);

        // The output block.
        beginPath();
        roundedRect(13.0f, 291.0f, 69.6f, 37.5f, 3.0f);
        fillColor(Color(100, 98, 99));
        fill();

        // Rosettes behind the big knobs: our own pattern of petals.
        const float big[4][2] = { { 135.78f, PS_BIG_Y }, { 229.19f, PS_BIG_Y },
                                  { 337.93f, PS_BIG_Y }, { 431.34f, PS_BIG_Y } };
        for (int i = 0; i < 4; ++i)
            draw_rosette(big[i][0], big[i][1]);

        // The divider between exciter and resonator.
        for (float y = 40.0f; y < 330.0f; y += 3.2f) {
            beginPath();
            circle(PS_DIVIDER_X + (((int)(y / 3.2f)) & 1 ? 0.7f : -0.7f), y, 0.55f);
            fillColor(Color(170, 170, 168));
            fill();
        }
        // A small knot at its middle.
        save();
        translate(PS_DIVIDER_X, 171.0f);
        for (int i = 0; i < 4; ++i) {
            rotate((float)M_PI * 0.5f);
            beginPath();
            ellipse(0.0f, -4.0f, 1.8f, 3.6f);
            strokeColor(Color(170, 170, 168));
            strokeWidth(0.6f);
            stroke();
        }
        restore();
    }

    // The settings button, under the title strip, at the right edge.
    static constexpr float PS_COG_X = 479.0f;
    static constexpr float PS_COG_Y = 40.0f;
    static constexpr float PS_COG_R = 4.2f;

    // Arcs and faint wedges round Geometry where it sounds in tune for
    // the resonator model (mb_tuning.h; docs/physical.md). Elements'
    // modal resonator and string are Rings' (the same tables), so are
    // their zones; the chord model is always in tune.
    void draw_tuning_marks()
    {
        if (values[PS_MARKS_TUNE] < 0.5f || values[PS_OMINOUS] > 0.5f)
            return;
        const mb_zone* z = mb_zones_modal_plain;
        int n = MB_ZONE_COUNT(mb_zones_modal_plain);
        if (model() == 1) {
            z = mb_zones_string;
            n = MB_ZONE_COUNT(mb_zones_string);
        } else if (model() == 2) {
            z = mb_zones_all;
            n = 1;
        }
        mb_tuning_draw(this, 337.93f, PS_BIG_Y, PS_R_BIG, 38.0f, PS_KNOB_ANGLE, z, n, true, false);
    }

    void open_settings(float px, float py)
    {
        mb_menu_clear(&menu, 1);
        mb_menu_add(&menu, values[PS_MARKS_TUNE] > 0.5f ? "Hide in-tune marks (Geometry)"
                                                        : "Show in-tune marks (Geometry)",
                    (float)PS_MARKS_TUNE);
        fontFaceId(font);
        mb_midi_mode_add(&menu, &ps_midi, values, midi_labels);
        mb_menu_open(&menu, this, px, py, PS_PANEL_W, PS_PANEL_H, 5.6f);
        hovered = NULL;
    }

    // A MIDI mode from the settings menu: sets the switches.
    void set_midi_mode(int mode)
    {
        int p[5];
        float v[5];
        const int n = mb_midi_mode_values(&ps_midi, mode, p, v);
        for (int i = 0; i < n; ++i)
            tap_param(p[i], v[i]);
    }
    char midi_labels[MB_MIDI_MODE_COUNT][48];

    void draw_rosette(float x, float y)
    {
        const Color line(206, 206, 204);
        strokeColor(line);
        strokeWidth(0.5f);
        for (int ring = 0; ring < 2; ++ring) {
            const int n = ring ? 24 : 16;
            const float r0 = ring ? 26.0f : 21.0f;
            const float len = ring ? 7.0f : 5.0f;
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
        circle(x, y, 34.0f);
        stroke();
        for (int i = 0; i < 48; ++i) {
            const float a = i * 2.0f * (float)M_PI / 48.0f;
            beginPath();
            circle(x + sinf(a) * 36.0f, y - cosf(a) * 36.0f, 0.5f);
            fillColor(line);
            fill();
        }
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

    void label(float x, float y, const char* t, float size = 7.6f, Color c = PS_INK)
    {
        fontFaceId(font_bold);
        fontSize(size);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(c);
        text(x, y, t, NULL);
        fontFaceId(font);
    }

    // A white word on a coloured pill, as the module marks its sections.
    void pill(float x, float y, const char* t, Color c, float size = 7.0f)
    {
        fontFaceId(font_bold);
        fontSize(size);
        Rectangle<float> b;
        textBounds(0, 0, t, NULL, b);
        const float w = b.getWidth() + 6.0f;
        beginPath();
        roundedRect(x - w * 0.5f, y - size * 0.62f, w, size * 1.24f, 2.0f);
        fillColor(c);
        fill();
        label(x, y + 0.2f, t, size, Color(250, 250, 250));
    }

    void dotted(float x0, float y0, float x1, float y1)
    {
        const float len = hypotf(x1 - x0, y1 - y0);
        const int n = (int)(len / 2.6f);
        fillColor(PS_INK);
        for (int i = 0; i <= n; ++i) {
            const float t = n ? (float)i / n : 0.0f;
            beginPath();
            circle(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 0.45f);
            fill();
        }
    }

    // A dotted S-curve, for the big-knob-to-attenuverter runs.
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
        const float label_y = 90.0f;
        label(47.83f, label_y, "CONTOUR");
        label(115.10f, label_y, "BOW");
        pill(182.48f, label_y, "BLOW", PS_RED);
        pill(249.87f, label_y, "STRIKE", PS_TEAL);
        label(317.25f, label_y, "COARSE");
        label(384.63f, label_y, "FINE");
        label(452.01f, label_y, "FM");
        // The FM attenuverter's ends.
        sign_dot(430.0f, label_y, false);
        sign_dot(474.0f, label_y, true);
        // Contour's ends: short (left) and long (right) envelopes.
        envelope_icon(34.0f, 78.5f, false);
        envelope_icon(61.6f, 78.5f, true);
        // The envelope shapes the bow and the blow.
        dotted(60.5f, PS_TOP_Y, 102.5f, PS_TOP_Y);
        dotted(127.7f, PS_TOP_Y, 169.9f, PS_TOP_Y);
        beginPath();
        rect(451.5f, 41.0f, 1.0f, 6.0f);
        fillColor(PS_INK);
        fill();

        label(80.0f, 124.0f, "PLAY");
        pill(135.78f, 173.0f, "FLOW", PS_RED);
        pill(229.19f, 173.0f, "MALLET", PS_TEAL);
        label(337.93f, 173.0f, "GEOMETRY");
        label(431.34f, 173.0f, "BRIGHTNESS");

        label(115.10f, 243.0f, "TIMBRE");
        pill(182.48f, 243.0f, "TIMBRE", PS_RED);
        pill(249.87f, 243.0f, "TIMBRE", PS_TEAL);
        label(317.25f, 243.0f, "DAMPING");
        label(384.63f, 243.0f, "POSITION");
        label(452.01f, 243.0f, "SPACE");

        label(PS_COL_L, 165.0f, "V/OCT", 7.0f);
        label(PS_COL_R, 165.0f, "FM", 7.0f);
        label(PS_COL_L, 209.0f, "GATE", 7.0f);
        label(PS_COL_R, 209.0f, "STRENGTH", 7.0f);
        pill(PS_COL_L, 252.0f, "EXT IN", PS_RED, 6.2f);
        pill(PS_COL_R, 252.0f, "EXT IN", PS_TEAL, 6.2f);
        label(47.83f, 298.5f, "VOLUME", 6.4f, Color(240, 240, 240));

        // Attenuverter ends, and the dotted runs from knob to jack.
        const float att[10] = { 108.93f, 145.71f, 182.48f, 219.26f, 256.03f,
                                311.08f, 347.86f, 384.63f, 421.40f, 458.18f };
        for (int i = 0; i < 10; ++i) {
            label(att[i] - 8.0f, 257.0f, "\xe2\x88\x92", 6.0f);
            label(att[i] + 8.0f, 257.0f, "+", 6.0f);
            beginPath();
            rect(att[i] - 0.5f, 253.0f, 1.0f, 6.0f);
            fillColor(PS_INK);
            fill();
            dotted(att[i], 281.0f, att[i], 302.5f);
        }
        dotted_curve(135.78f, 180.0f, 145.71f, 259.0f);
        dotted_curve(229.19f, 180.0f, 219.26f, 259.0f);
        dotted_curve(337.93f, 180.0f, 347.86f, 259.0f);
        dotted_curve(431.34f, 180.0f, 421.40f, 259.0f);
    }

    void sign_dot(float x, float y, bool plus)
    {
        beginPath();
        circle(x, y, 3.2f);
        fillColor(PS_INK);
        fill();
        beginPath();
        rect(x - 1.8f, y - 0.4f, 3.6f, 0.8f);
        if (plus)
            rect(x - 0.4f, y - 1.8f, 0.8f, 3.6f);
        fillColor(Color(250, 250, 250));
        fill();
    }

    // While Contour is dragged, a window under the knob shows the
    // exciter envelope as Elements makes it: voice.cc's mapping of the
    // shape to an ADSR, run through the module's own envelope once per
    // 16-sample block at 32 kHz, for a gate held 1 s (the dashed line)
    // then released. The percussive end is also louder (up to 5x).
    void draw_envelope_window(const ps_control* c)
    {
        enum { POINTS = 120, RATE = 2000, HELD = RATE, TOTAL = RATE * 3 };
        const float shape = values[PS_CONTOUR];
        // Zeroed first, as the voice's memory on the hardware: once done
        // the envelope reads the shape of a segment set_adsr leaves unset.
        elements::MultistageEnvelope env;
        memset((void*)&env, 0, sizeof(env));
        env.Init();
        if (shape < 0.4f) {
            const float a = shape * 0.75f + 0.15f;
            env.set_adsr(a, a * 1.8f, 0.0f, a * 1.8f);
        } else if (shape < 0.6f) {
            env.set_adsr(0.45f, 0.81f, (shape - 0.4f) * 5.0f, 0.81f);
        } else {
            const float a = (1.0f - shape) * 0.75f + 0.15f;
            env.set_adsr(a, a * 1.8f, 1.0f, a * 1.8f);
        }
        float peak[POINTS] = { 0 };
        for (int i = 0; i < TOTAL; ++i) {
            // As Voice::GetGateFlags.
            uint8_t flags = i < HELD ? elements::ENVELOPE_FLAG_GATE : 0;
            if (i == 0)
                flags |= elements::ENVELOPE_FLAG_RISING_EDGE;
            if (i == HELD)
                flags = elements::ENVELOPE_FLAG_FALLING_EDGE;
            const float v = env.Process(flags);
            float* p = &peak[i * POINTS / TOTAL];
            if (v > *p)
                *p = v;
        }

        const float w = 52.0f, h = 26.0f;
        const float x0 = c->x - w * 0.5f, y0 = c->y + c->r + 4.0f;
        beginPath();
        roundedRect(x0, y0, w, h, 2.0f);
        fillColor(Color(35, 31, 32, 235));
        fill();
        const float px = x0 + 3.0f, pw = w - 6.0f;
        const float py = y0 + 3.0f, ph = h - 6.0f;
        // The gate's release.
        const float rx = px + pw * HELD / TOTAL;
        for (float y = py; y < py + ph; y += 2.0f) {
            beginPath();
            moveTo(rx, y);
            lineTo(rx, std::min(y + 1.0f, py + ph));
            strokeColor(Color(245, 245, 245, 110));
            strokeWidth(0.4f);
            stroke();
        }
        beginPath();
        moveTo(px, py + ph);
        for (int i = 0; i < POINTS; ++i)
            lineTo(px + pw * (i + 0.5f) / POINTS, py + ph * (1.0f - peak[i]));
        lineTo(px + pw, py + ph);
        closePath();
        fillColor(Color(245, 245, 245, 60));
        fill();
        strokeColor(Color(245, 245, 245));
        strokeWidth(0.7f);
        stroke();
    }

    // A tiny envelope in a dot: a sharp decay, or a slow swell.
    void envelope_icon(float x, float y, bool slow)
    {
        beginPath();
        circle(x, y, 3.2f);
        fillColor(PS_INK);
        fill();
        beginPath();
        if (slow) {
            moveTo(x - 2.0f, y + 1.2f);
            bezierTo(x - 1.0f, y - 1.6f, x + 1.0f, y - 1.6f, x + 2.0f, y + 1.2f);
        } else {
            moveTo(x - 2.0f, y + 1.2f);
            lineTo(x - 1.2f, y - 1.6f);
            bezierTo(x - 0.6f, y + 0.6f, x + 0.8f, y + 1.2f, x + 2.0f, y + 1.2f);
        }
        strokeColor(Color(250, 250, 250));
        strokeWidth(0.6f);
        stroke();
    }

    void draw_control(const ps_control* c)
    {
        switch (c->kind) {
        case PS_KNOB_LARGE:
            draw_big_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case PS_KNOB_MEDIUM:
            draw_capped_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case PS_KNOB_SMALL:
            draw_small_knob(c->x, c->y, c->r, knob_value(c->param));
            break;
        case PS_BUTTON_PLAY:
            draw_play(c);
            break;
        case PS_LED: {
            const ps_shared* sh = shared();
            const float level = sh ? (c->param ? sh->resonator : sh->exciter).load(std::memory_order_relaxed) : 0.0f;
            draw_led(c->x, c->y, c->r, c->param ? Color(255, 60, 40) : Color(60, 220, 70), level);
            break;
        }
        case PS_JACK:
            draw_jack(c->x, c->y, c->r);
            draw_voltage(c, values[c->param]);
            break;
        case PS_INPUT_JACK:
            draw_jack(c->x, c->y, c->r);
            if (values[c->param] > 0.5f)
                draw_plug(c, c->param == PS_INPUT_BLOW ? PS_RED : PS_TEAL);
            break;
        case PS_LIT_LABEL: {
            const bool on = values[c->param] > 0.5f;
            const Color lit(226, 118, 0);
            if (on) {
                beginPath();
                roundedRect(c->x - c->r - 2.0f, c->y - 3.0f, c->r * 2.0f + 4.0f, 6.0f, 3.0f);
                fillPaint(radialGradient(c->x, c->y, 1.5f, c->r + 2.0f,
                                         Color(255, 190, 60, 55), Color(255, 190, 60, 0)));
                fill();
            }
            label(c->x, c->y, c->param == PS_MIDI_STRENGTH ? "MIDI VEL" : "MIDI", 4.2f,
                  on ? lit : Color(168, 168, 166));
            break;
        }
        case PS_VALUE_BOX:
            draw_value_box(c);
            break;
        }
    }

    void draw_value_box(const ps_control* c)
    {
        char t[32];
        const float v = values[c->param];
        bool lit = false;
        switch (c->param) {
        case PS_VOICES:
            snprintf(t, sizeof(t), "%d VOICE%s", (int)v, (int)v == 1 ? "" : "S");
            break;
        case PS_INPUT_GAIN:
            snprintf(t, sizeof(t), "INPUT %+.1f dB", v);
            break;
        case PS_RESONATOR_MODEL: {
            int m = (int)v;
            m = m < 0 ? 0 : (m >= PS_MODEL_COUNT ? PS_MODEL_COUNT - 1 : m);
            snprintf(t, sizeof(t), "%s", ps_model_short[m]);
            break;
        }
        case PS_OMINOUS:
            snprintf(t, sizeof(t), "OMINOUS VOICE");
            lit = v > 0.5f;
            break;
        default:
            t[0] = 0;
        }
        beginPath();
        const float hh = ps_box_half_h(c->r);
        roundedRect(c->x - c->r, c->y - hh, c->r * 2.0f, hh * 2.0f, 2.0f);
        if (lit)
            fillColor(Color(60, 40, 70));
        else
            fillColor(dragging == c ? Color(190, 190, 188) : Color(208, 208, 206));
        fill();
        fontFaceId(font_bold);
        fontSize(5.2f);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(lit ? Color(255, 120, 90) : PS_INK);
        text(c->x, c->y + 0.2f, t, NULL);
        fontFaceId(font);
    }

    static float knob_angle(float v) { return (2.0f * v - 1.0f) * PS_KNOB_ANGLE; }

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

    // The big knobs: a wide black skirt with a long white line.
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

    // The Play button: a translucent cap lit by the gate LED inside.
    void draw_play(const ps_control* c)
    {
        const ps_shared* sh = shared();
        const bool gate = (sh && sh->gate.load(std::memory_order_relaxed)) || values[PS_PLAY] > 0.5f;
        const float r = c->r;
        beginPath();
        circle(c->x + 0.5f, c->y + 1.0f, r);
        fillColor(Color(0, 0, 0, 60));
        fill();
        beginPath();
        circle(c->x, c->y, r);
        fillColor(Color(60, 60, 62));
        fill();
        const float cr = (pressed == c ? 0.80f : 0.84f) * r;
        beginPath();
        circle(c->x, c->y, cr);
        if (gate)
            fillPaint(radialGradient(c->x, c->y, cr * 0.1f, cr, Color(255, 250, 235), Color(255, 210, 140)));
        else
            fillPaint(radialGradient(c->x - cr * 0.2f, c->y - cr * 0.3f, cr * 0.1f, cr,
                                     Color(250, 250, 248), Color(214, 214, 212)));
        fill();
        if (gate) {
            beginPath();
            circle(c->x, c->y, r * 1.6f);
            fillPaint(radialGradient(c->x, c->y, r * 0.8f, r * 1.6f,
                                     Color(255, 220, 150, 110), Color(255, 220, 150, 0)));
            fill();
        }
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

    void draw_plug(const ps_control* c, Color col)
    {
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

    // A jack's voltage: an arc around it from 12 o'clock (orange
    // positive, blue negative, a full turn for 5 V) and, when patched, a
    // plug in the socket.
    void draw_voltage(const ps_control* c, float v)
    {
        if (v == 0.0f)
            return;
        const float a0 = -0.5f * (float)M_PI;
        const float a1 = a0 + v / PS_CV_MAX * 2.0f * (float)M_PI * 0.999f;
        const Color col = v > 0.0f ? Color(226, 118, 0) : Color(40, 120, 200);
        beginPath();
        arc(c->x, c->y, c->r + 1.6f, std::min(a0, a1), std::max(a0, a1), CW);
        strokeColor(col);
        strokeWidth(1.6f);
        lineCap(ROUND);
        stroke();
        draw_plug(c, col);
    }

    void draw_led(float x, float y, float r, Color on, float level)
    {
        const Color off(186, 180, 170);
        level = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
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

    const ps_shared* shared() const
    {
        return ps_shared_of(const_cast<PhysicalSynthUI*>(this)->getPluginInstancePointer());
    }

    int model() const
    {
        const int m = (int)values[PS_RESONATOR_MODEL];
        return m < 0 ? 0 : (m >= PS_MODEL_COUNT ? PS_MODEL_COUNT - 1 : m);
    }

    // The control under the mouse (or being dragged) says what it is.
    void draw_hint()
    {
        const char* hint = NULL;
        char buf[240];
        const ps_control* c = dragging ? dragging : hovered;
        if (c) {
            hint = c->hint;
            const int p = c->param;
            const float v = values[p];
            if (c->kind == PS_LED) {
                // The hint is enough.
            } else if (c->kind == PS_INPUT_JACK) {
                snprintf(buf, sizeof(buf), "%s input: %s (click to switch; the audio input, summed to mono)",
                         p == PS_INPUT_BLOW ? "Blow (enveloped, with the blow exciter)"
                                            : "Strike (straight into the resonator)",
                         v > 0.5f ? "fed" : "not fed");
                hint = buf;
            } else if (ps_is_jack(p)) {
                if (v == 0.0f)
                    snprintf(buf, sizeof(buf), "%s: unplugged (drag for a voltage; right click for presets)", c->hint);
                else if (p == PS_GATE_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V, %s", c->hint, v, v > PS_GATE_THRESHOLD ? "high" : "low");
                else if (p == PS_VOCT_CV)
                    snprintf(buf, sizeof(buf), "%s  %+.2f V (%+.1f st)", c->hint, v, v * 12.0f);
                else
                    snprintf(buf, sizeof(buf), "%s  %+.2f V", c->hint, v);
                hint = buf;
            } else if (p == PS_COARSE) {
                snprintf(buf, sizeof(buf), "Coarse  %+d semitones from the MIDI note", (int)floorf(v * 60.0f + 0.5f) - 30);
                hint = buf;
            } else if (p == PS_FINE) {
                const float x = v * 2.0f - 1.0f;
                snprintf(buf, sizeof(buf), "Fine  %+.2f semitones", (x < 0.0f ? -x * x : x * x) * 2.0f);
                hint = buf;
            } else if (p == PS_GEOMETRY) {
                static const char* what[PS_MODEL_COUNT] = {
                    "the resonator's shape: plates and bars, to strings, to bells and inharmonic objects",
                    "the string's stiffness (dispersion)",
                    "the chord the sympathetic strings are tuned to",
                };
                snprintf(buf, sizeof(buf), "Geometry: %s  %.0f%%", what[model()], v * 100.0f);
                hint = buf;
            } else if (p == PS_VOLUME) {
                if (v < 0.001f)
                    snprintf(buf, sizeof(buf), "Volume  off");
                else
                    snprintf(buf, sizeof(buf), "Volume  %.1f dB (full: the module's own level)", 40.0f * log10f(v));
                hint = buf;
            } else if (p == PS_RESONATOR_MODEL) {
                snprintf(buf, sizeof(buf), "Resonator: %s (the hardware's hidden setting; click to step)", ps_model_names[model()]);
                hint = buf;
            } else if (p == PS_OMINOUS) {
                snprintf(buf, sizeof(buf), "%s: %s (click)", c->hint, v > 0.5f ? "on" : "off");
                hint = buf;
            } else if (c->kind == PS_KNOB_SMALL || p == PS_FM_AMOUNT) {
                snprintf(buf, sizeof(buf), "%s  %+.0f%%", c->hint, (v * 2.0f - 1.0f) * 100.0f);
                hint = buf;
            } else if (c->kind == PS_KNOB_MEDIUM || c->kind == PS_KNOB_LARGE) {
                snprintf(buf, sizeof(buf), "%s  %.0f%%", c->hint, v * 100.0f);
                hint = buf;
            }
        }
        if (!hint || menu.open)
            return;
        mb_draw_hint(*this, hint, PS_PANEL_W, PS_RULE_Y, 5.6f, false);
    }

    // -----------------------------------------------------------------------
    // Mouse

    const ps_control* hit(float px, float py)
    {
        for (int i = 0; i < PS_CONTROL_COUNT; ++i) {
            const ps_control* c = &ps_controls[i];
            if (c->kind == PS_VALUE_BOX || c->kind == PS_LIT_LABEL) {
                if (fabsf(px - c->x) <= c->r && fabsf(py - c->y) <= ps_box_half_h(c->r) + 0.1f)
                    return c;
            } else if (hypotf(px - c->x, py - c->y) <= c->r + 0.8f)
                return c;
        }
        return NULL;
    }

    static bool is_stepped(int param) { return param == PS_VOICES || param == PS_RESONATOR_MODEL; }

    static bool is_toggle(int param)
    {
        return param == PS_OMINOUS || param == PS_MIDI_PITCH || param == PS_MIDI_GATE || param == PS_MIDI_STRENGTH
            || param == PS_INPUT_BLOW || param == PS_INPUT_STRIKE;
    }

    static void param_range(int param, float* lo, float* hi)
    {
        *lo = 0.0f;
        *hi = 1.0f;
        if (ps_is_jack(param)) { *lo = PS_CV_MIN; *hi = PS_CV_MAX; }
        else if (param == PS_VOICES) { *lo = 1.0f; *hi = PS_MAX_VOICES; }
        else if (param == PS_RESONATOR_MODEL) { *hi = PS_MODEL_COUNT - 1; }
        else if (param == PS_INPUT_GAIN) { *lo = PS_INPUT_GAIN_MIN; *hi = PS_INPUT_GAIN_MAX; }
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
        else if (param == PS_INPUT_GAIN)
            x = floorf(x * 2.0f + 0.5f) * 0.5f;     // half-dB steps
        // A jack crossing 0 V stays patched: only "Unplug" unplugs.
        if (ps_is_jack(param) && x == 0.0f)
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
        const float s = getWidth() / PS_PANEL_W;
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
                if (i >= 0 && menu.tag == 1 && mb_midi_mode_item(menu.values[i]) >= 0) {
                    set_midi_mode(mb_midi_mode_item(menu.values[i]));
                } else if (i >= 0 && menu.tag == 1) {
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
            && mb_cog_hit(PS_COG_X, PS_COG_Y, PS_COG_R, px, py)) {
            open_settings(px, py);
            repaint();
            return true;
        }
        if (ev.button == kMouseButtonRight && ev.press) {
            const ps_control* c = hit(px, py);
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
            if (pressed && pressed->kind == PS_BUTTON_PLAY) {
                set_param(PS_PLAY, 0.0f);
                editParameter(PS_PLAY, false);
            }
            pressed = NULL;
            repaint();
            return true;
        }

        const ps_control* c = hit(px, py);
        if (!c || c->kind == PS_LED)
            return false;
        pressed = c;

        if (c->kind == PS_BUTTON_PLAY) {
            // A gate for as long as the button is held.
            editParameter(PS_PLAY, true);
            set_param(PS_PLAY, 1.0f);
        } else if (is_toggle(c->param)) {
            tap_param(c->param, values[c->param] > 0.5f ? 0.0f : 1.0f);
        } else if (c->param == PS_RESONATOR_MODEL) {
            tap_param(c->param, (float)((model() + 1) % PS_MODEL_COUNT));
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
        const float s = getWidth() / PS_PANEL_W;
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

        const ps_control* h = hit(px, py);
        const bool cog = mb_cog_hit(PS_COG_X, PS_COG_Y, PS_COG_R, px, py);
        if (h != hovered || cog != settings_hover) {
            hovered = h;
            settings_hover = cog;
            repaint();
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = getWidth() / PS_PANEL_W;
        if (mb_screws_scroll(&screws, ev.pos.getX() / s, ev.pos.getY() / s, (float)ev.delta.getY())) {
            repaint();
            return true;
        }
        const ps_control* c = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (!c || c->kind == PS_LED || c->kind == PS_BUTTON_PLAY || is_toggle(c->param))
            return false;
        const int dir = ev.delta.getY() > 0 ? 1 : -1;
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

    bool open_menu(const ps_control* c, float px, float py)
    {
        if (c->kind == PS_LED || c->kind == PS_BUTTON_PLAY || c->kind == PS_LIT_LABEL)
            return false;
        const int p = c->param;
        mb_menu_clear(&menu, 0);
        menu_param = p;
        const float cur = values[p];
        if (p == PS_VOCT_CV) {
            static const char* names[] = { "+4 octaves", "+3 octaves", "+2 octaves", "+1 octave",
                                           "Patched, no offset", "-1 octave", "-2 octaves",
                                           "-3 octaves", "-4 octaves" };
            static const float volts[] = { 4.0f, 3.0f, 2.0f, 1.0f, 0.001f, -1.0f, -2.0f, -3.0f, -4.0f };
            for (int i = 0; i < 9; ++i)
                mb_menu_add(&menu, names[i], volts[i]);
            mb_menu_add(&menu, NULL, 0.0f);
            mb_menu_add(&menu, "Unplug", 0.0f);
        } else if (ps_is_jack(p)) {
            static const char* names[] = { "+5 V", "+2.5 V", "+1 V", "Patched, 0 V",
                                           "-1 V", "-2.5 V", "-5 V" };
            static const float volts[] = { 5.0f, 2.5f, 1.0f, 0.001f, -1.0f, -2.5f, -5.0f };
            for (int i = 0; i < 7; ++i)
                mb_menu_add(&menu, names[i], volts[i]);
            mb_menu_add(&menu, NULL, 0.0f);
            mb_menu_add(&menu, "Unplug", 0.0f);
        } else if (p == PS_INPUT_BLOW || p == PS_INPUT_STRIKE) {
            mb_menu_add(&menu, "Fed by the audio input", 1.0f);
            mb_menu_add(&menu, "Not fed", 0.0f);
        } else if (p == PS_OMINOUS) {
            mb_menu_add(&menu, "Ominous Voice", 1.0f);
            mb_menu_add(&menu, "Elements voice (normal)", 0.0f);
        } else if (p == PS_RESONATOR_MODEL) {
            static char names[PS_MODEL_COUNT][64];
            for (int i = 0; i < PS_MODEL_COUNT; ++i) {
                snprintf(names[i], sizeof(names[i]), "%s%s", ps_model_names[i],
                         i == 0 ? " (default)" : "");
                mb_menu_add(&menu, names[i], (float)i);
            }
        } else if (p == PS_VOICES) {
            static const char* names[PS_MAX_VOICES] = { "1 voice (the module)", "2 voices", "3 voices",
                "4 voices", "5 voices", "6 voices", "7 voices", "8 voices" };
            for (int i = 0; i < PS_MAX_VOICES; ++i)
                mb_menu_add(&menu, names[i], (float)(i + 1));
        } else if (p == PS_INPUT_GAIN) {
            static const float db[] = { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -24.0f };
            static const char* names[] = { "+12 dB", "+6 dB", "0 dB", "-6 dB", "-12 dB", "-24 dB" };
            for (int i = 0; i < 6; ++i)
                mb_menu_add(&menu, names[i], db[i]);
        } else {
            add_special_positions(p);
            mb_menu_add(&menu, "Reset to default", default_value(p));
        }
        for (int i = 0; i < menu.count; ++i)
            if (menu.items[i] && fabsf(menu.values[i] - cur) < 0.0005f) {
                menu.checked = i;
                break;
            }
        fontFaceId(font);
        mb_menu_open(&menu, this, px, py, PS_PANEL_W, PS_PANEL_H, 6.5f);
        hovered = NULL;
        return true;
    }

    // The positions where a knob does something special.
    void add_special_positions(int param)
    {
        if (ps_is_attenuverter(param)) {
            mb_menu_add(&menu, "Full, positive (fully right)", 1.0f);
            mb_menu_add(&menu, "Off (noon)", 0.5f);
            mb_menu_add(&menu, "Full, inverted (fully left)", 0.0f);
        } else if (param == PS_COARSE) {
            static const char* names[] = { "+2 octaves", "+1 octave", "+7 semitones", "The MIDI note (noon)",
                                           "-1 octave", "-2 octaves" };
            static const float st[] = { 24, 12, 7, 0, -12, -24 };
            for (int i = 0; i < 6; ++i)
                mb_menu_add(&menu, names[i], (30.0f + st[i]) / 60.0f);
        } else if (param == PS_VOLUME) {
            mb_menu_add(&menu, "0 dB (the module)", 1.0f);
            mb_menu_add(&menu, "-6 dB", 0.70795f);
            mb_menu_add(&menu, "-12 dB", 0.50119f);
            mb_menu_add(&menu, "-24 dB", 0.25119f);
        } else if (param == PS_SPACE) {
            mb_menu_add(&menu, "Full reverb (fully right)", 1.0f);
            mb_menu_add(&menu, "Wide stereo, reverb starts", 0.6f);
            mb_menu_add(&menu, "Dry, mono (fully left)", 0.0f);
        } else {
            return;
        }
        mb_menu_add(&menu, NULL, 0.0f);
    }

    static long long now_ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Redraw for the LEDs, only when they change.
    void uiIdle() override
    {
        const ps_shared* sh = shared();
        if (!sh)
            return;
        const float state[3] = { sh->gate.load(std::memory_order_relaxed) ? 1.0f : 0.0f,
                                 sh->exciter.load(std::memory_order_relaxed),
                                 sh->resonator.load(std::memory_order_relaxed) };
        bool changed = false;
        for (int i = 0; i < 3; ++i) {
            if (fabsf(state[i] - idle_state[i]) > 0.02f) {
                idle_state[i] = state[i];
                changed = true;
            }
        }
        if (changed)
            repaint();
    }
    float idle_state[3] = { -1.0f, -1.0f, -1.0f };

private:
    // The DSP's defaults (physical.cpp), for double-click and the UI's
    // starting values.
    static float default_value(int param)
    {
        if (ps_is_jack(param))
            return 0.0f;    // unplugged
        switch (param) {
        case PS_CONTOUR: return 1.0f;
        case PS_BOW_LEVEL:
        case PS_BLOW_LEVEL: return 0.0f;
        case PS_STRIKE_LEVEL: return 0.8f;
        case PS_GEOMETRY: return 0.2f;
        case PS_DAMPING: return 0.25f;
        case PS_POSITION: return 0.3f;
        case PS_PLAY:
        case PS_RESONATOR_MODEL:
        case PS_OMINOUS:
        case PS_INPUT_BLOW:
        case PS_INPUT_GAIN: return 0.0f;
        case PS_VOICES:
        case PS_MIDI_PITCH:
        case PS_MIDI_GATE:
        case PS_MIDI_STRENGTH:
        case PS_INPUT_STRIKE:
        case PS_MARKS_TUNE:
        case PS_VOLUME: return 1.0f;
        default: return 0.5f;
        }
    }

    float values[PS_PARAM_COUNT];
    bool settings_hover = false;
    FontId font = -1;
    FontId font_bold = -1;
    NanoImage logo;

    const ps_control* hovered = NULL;
    const ps_control* pressed = NULL;
    const ps_control* dragging = NULL;
    float drag_y = 0.0f;
    float drag_value = 0.0f;
    const ps_control* last_click = NULL;
    uint32_t last_click_ms = 0;

    mb_menu menu = {};
    mb_screws screws;
    int menu_param = 0;
    bool menu_swallow_release = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhysicalSynthUI)
};

UI* createUI() { return new PhysicalSynthUI(); }

END_NAMESPACE_DISTRHO
