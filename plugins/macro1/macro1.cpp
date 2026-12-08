// Macro 1: Mutable Instruments Braids as a plugin.
//
// Braids renders in blocks of 24 frames at 96 kHz, as the hardware, and
// reads its knobs and CVs once per block; braids.cc's RenderBlock is
// followed step by step below. The output is resampled to the host's
// rate. Each voice is a whole Braids voice (oscillator, envelope,
// quantizer, drift and signature) with its own trigger and pitch; the
// knobs and settings are shared. One voice (the default) is the
// hardware; more is a plugin extra.
//
// On the hardware the knobs and jacks are summed in analog before the
// ADC (Coarse, Fine and V/Oct into the pitch channel; Timbre with the
// Modulation-attenuated jack; Color with its jack; the FM jack through
// its attenuverter). The plugin sums them in the same places.

#include "DistrhoPlugin.hpp"

#include "braids/envelope.h"
#include "braids/macro_oscillator.h"
#include "braids/quantizer.h"
#include "braids/quantizer_scales.h"
#include "braids/signature_waveshaper.h"
#include "braids/vco_jitter_source.h"

#include "mb_arena.h"
#include "mb_fifo.h"
#include "mb_resample.h"
#include "mb_safe.h"

#include "macro1_params.h"

#include <math.h>

START_NAMESPACE_DISTRHO

static const double M1_DSP_RATE = 96000.0;
static const int M1_BLOCK = 24;

// Knob ranges (plugin choices: the MIDI note sets the pitch).
static const float M1_COARSE_RANGE = 48.0f;  // semitones each way
static const float M1_FINE_RANGE = 1.0f;     // semitones each way
// CV inputs. FM and Meta from the firmware's scaling (settings.h) with
// the ADC reading a 10 V span, as the default V/Oct calibration gives
// (408.5 codes per volt): FM is 6 semitones per volt; Meta moves 9.6
// shapes per volt. Timbre and Color from the manual: 0 V is the knob's
// minimum, +5 V its maximum, so a fifth of their range per volt (their
// jacks have more gain than V/Oct's).
static const float M1_CV_FM = 6.0f;
static const float M1_CV_META = 48.0f / 5.0f;
static const float M1_CV_PARAM = 0.2f;
static const float M1_BEND_RANGE = 2.0f;      // semitones
// MIDI Gate: a one-pole VCA, about 2 ms, so notes don't click.
static const float M1_GATE_COEF = 0.005f;

// braids.cc
static const uint16_t m1_bit_masks[] = { 0xc000, 0xe000, 0xf000, 0xf800, 0xff00, 0xfff0, 0xffff };
static const int m1_decimation[] = { 24, 12, 6, 4, 3, 2, 1 };

struct m1_voice {
    braids::MacroOscillator osc;
    braids::Envelope envelope;
    braids::VcoJitterSource jitter;
    braids::SignatureWaveshaper ws;
    braids::Quantizer quantizer;
    int scale;              // the quantizer's configured scale
    int key;
    bool gate;
    bool used;              // has had a note (voice 0 always sounds, as the module)
    bool edge;              // a trigger edge to deliver
    int trigger_delay;      // samples until the delayed trigger fires; 0 = none
    float velocity;
    float gate_lp;          // MIDI Gate VCA
    int32_t previous_pitch;
    uint16_t gain_lp;       // the hardware's VCA smoothing
    unsigned age;           // when it was last started or released
};

class Macro1 : public Plugin {
public:
    Macro1()
        : Plugin(M1_PARAM_COUNT, 0, 0)
    {
        for (int i = 0; i < M1_PARAM_COUNT; ++i) {
            Parameter p;
            initParameter(i, p);
            values[i] = p.ranges.def;
        }

        for (int i = 0; i < M1_MAX_VOICES; ++i) {
            // Value-initialised: zeroed, as the hardware's RAM at boot.
            m1_voice* v = voices[i] = new m1_voice();
            v->osc.Init();
            v->envelope.Init();
            v->envelope.Trigger(braids::ENV_SEGMENT_DEAD);
            v->jitter.Init();
            // The hardware seeds its signature with the chip's serial
            // number; each voice gets its own fixed one here.
            v->ws.Init(0x5a17c3e1u + (uint32_t)i * 0x9e3779b9u);
            v->quantizer.Init();
            v->quantizer.Configure(braids::scales[0]);
            v->scale = 0;
            v->key = 60;
            v->used = i == 0;
        }

        // Host-dependent buffers are made in activate().
        mb_arena_init(&io_arena, 0);
    }

    ~Macro1() override
    {
        for (int i = 0; i < M1_MAX_VOICES; ++i)
            delete voices[i];
        mb_arena_free(&io_arena);
    }

protected:
    const char* getLabel() const override { return "Macro1"; }
    const char* getDescription() const override
    {
        return "Macro oscillator, based on Mutable Instruments Braids.";
    }
    const char* getMaker() const override { return "Little Fish Audio"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(MB_VERSION_MAJOR, MB_VERSION_MINOR, MB_VERSION_PATCH); }

    void initParameter(uint32_t index, Parameter& p) override
    {
        p.hints = kParameterIsAutomatable;
        p.ranges.min = 0.0f;
        p.ranges.max = 1.0f;
        p.ranges.def = 0.5f;

        // Menu settings: integers with the display's values as labels.
        for (int s = 0; s < M1_SETTING_COUNT; ++s) {
            const m1_setting* st = &m1_settings[s];
            if (st->param != (int)index)
                continue;
            p.hints |= kParameterIsInteger;
            p.ranges.max = (float)st->max;
            if (st->max == 1 && st->values == m1_off_on)
                p.hints |= kParameterIsBoolean;
            const char* const* labels = st->values;
            if (index == M1_SHAPE)
                labels = m1_shape_names;
            else if (index == M1_QUANTIZER)
                labels = m1_scale_names;
            if (labels) {
                static ParameterEnumerationValue ev[M1_SETTING_COUNT][M1_SCALE_COUNT];
                for (int i = 0; i <= st->max; ++i) {
                    ev[s][i].value = (float)i;
                    ev[s][i].label = labels[i];
                }
                p.enumValues.count = st->max + 1;
                p.enumValues.restrictedMode = true;
                p.enumValues.values = ev[s];
                p.enumValues.deleteLater = false;
            }
        }

        // Defaults are the hardware's (settings.cc kInitSettings), except
        // Env to VCA, on so that a note plays a note rather than a drone.
        switch (index) {
        case M1_SHAPE:        p.name = "Shape";          p.symbol = "shape";       p.ranges.def = 0; break;
        case M1_FINE:         p.name = "Fine";           p.symbol = "fine";        break;
        case M1_COARSE:       p.name = "Coarse";         p.symbol = "coarse";      break;
        case M1_FM_AMOUNT:    p.name = "FM Amount";      p.symbol = "fm_amount";   break;
        case M1_TIMBRE:       p.name = "Timbre";         p.symbol = "timbre";      break;
        case M1_MODULATION:   p.name = "Timbre Mod";     p.symbol = "modulation";  break;
        case M1_COLOR:        p.name = "Color";          p.symbol = "color";       break;
        case M1_META:         p.name = "Meta";           p.symbol = "meta";        p.ranges.def = 0; break;
        case M1_BITS:         p.name = "Bit Depth";      p.symbol = "bits";        p.ranges.def = 6; break;
        case M1_RATE:         p.name = "Sample Rate";    p.symbol = "rate";        p.ranges.def = 6; break;
        case M1_TRIG_SOURCE:  p.name = "Trigger Source"; p.symbol = "trig_source"; p.ranges.def = 0; break;
        case M1_TRIG_DELAY:   p.name = "Trigger Delay";  p.symbol = "trig_delay";  p.ranges.def = 1; break;
        case M1_AD_ATTACK:    p.name = "Env Attack";     p.symbol = "ad_attack";   p.ranges.def = 0; break;
        case M1_AD_DECAY:     p.name = "Env Decay";      p.symbol = "ad_decay";    p.ranges.def = 8; break;
        case M1_AD_FM:        p.name = "Env to FM";      p.symbol = "ad_fm";       p.ranges.def = 0; break;
        case M1_AD_TIMBRE:    p.name = "Env to Timbre";  p.symbol = "ad_timbre";   p.ranges.def = 0; break;
        case M1_AD_COLOR:     p.name = "Env to Color";   p.symbol = "ad_color";    p.ranges.def = 0; break;
        case M1_AD_VCA:       p.name = "Env to VCA";     p.symbol = "ad_vca";      p.ranges.def = 1; break;
        case M1_OCTAVE:       p.name = "Octave";         p.symbol = "octave";      p.ranges.def = 2; break;
        case M1_QUANTIZER:    p.name = "Quantizer";      p.symbol = "quantizer";   p.ranges.def = 0; break;
        case M1_ROOT:         p.name = "Root";           p.symbol = "root";        p.ranges.def = 0; break;
        case M1_FLATTEN:      p.name = "Flatten";        p.symbol = "flatten";     p.ranges.def = 0; break;
        case M1_DRIFT:        p.name = "Drift";          p.symbol = "drift";       p.ranges.def = 0; break;
        case M1_SIGNATURE:    p.name = "Signature";      p.symbol = "signature";   p.ranges.def = 0; break;
        case M1_VOICES:
            p.name = "Voices"; p.symbol = "voices";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 1.0f;
            p.ranges.max = M1_MAX_VOICES;
            p.ranges.def = 1.0f;
            break;
        case M1_MIDI_PITCH:
            p.name = "MIDI Pitch"; p.symbol = "midi_pitch";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case M1_MIDI_TRIGGER:
            p.name = "MIDI Trigger"; p.symbol = "midi_trigger";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case M1_MIDI_GATE:
            p.name = "MIDI Gate"; p.symbol = "midi_gate";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case M1_VOLUME: p.name = "Volume"; p.symbol = "volume"; p.ranges.def = 1.0f; break;
        case M1_TRIG_CV:   jack(p, "Trigger", "trig_cv");     break;
        case M1_VOCT_CV:   jack(p, "V/Oct CV", "voct_cv");    break;
        case M1_FM_CV:     jack(p, "FM CV", "fm_cv");         break;
        case M1_TIMBRE_CV: jack(p, "Timbre CV", "timbre_cv"); break;
        case M1_COLOR_CV:  jack(p, "Color CV", "color_cv");   break;
        case M1_DISPLAY_STYLE: {
            // Panel only: saved with the project, not automated.
            p.name = "Display"; p.symbol = "display_style";
            p.hints = kParameterIsInteger | kParameterIsHidden;
            p.ranges.min = 0.0f;
            p.ranges.max = 1.0f;
            p.ranges.def = M1_DISPLAY_SEGMENTS;
            static ParameterEnumerationValue v[2] = {
                { 0.0f, "Segments" }, { 1.0f, "Text" },
            };
            p.enumValues.count = 2;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        }
    }

    static void jack(Parameter& p, const char* name, const char* symbol)
    {
        p.name = name;
        p.symbol = symbol;
        p.unit = "V";
        p.ranges.min = M1_CV_MIN;
        p.ranges.max = M1_CV_MAX;
        p.ranges.def = 0.0f;
    }

    float getParameterValue(uint32_t index) const override { return values[index]; }
    void setParameterValue(uint32_t index, float value) override
    {
        // A NaN would stick in the smoothing and the DSP: ignored.
        if (isfinite(value))
            values[index] = value;
    }

    void activate() override
    {
        const double host_rate = getSampleRate();
        const int host_block = (int)getBufferSize();
        const int max_host = host_block + 64;

        mb_arena_free(&io_arena);
        mb_arena_init(&io_arena, (8 << 20) + 8 * (max_host * 2 + 4096) * sizeof(float));
        mb_resampler_init(&up, &io_arena, M1_DSP_RATE, host_rate, M1_BLOCK);
        host_tmp_cap = (int)(M1_BLOCK * host_rate / M1_DSP_RATE) + 16;
        for (int c = 0; c < 2; ++c)
            host_tmp[c] = MB_ARENA_NEW(&io_arena, float, host_tmp_cap);
        const int cap = max_host * 2 + 4096;
        out_fifo = { { MB_ARENA_NEW(&io_arena, float, cap), MB_ARENA_NEW(&io_arena, float, cap) },
                     0, cap };
        step = M1_DSP_RATE / host_rate;

        latency = (int)ceil(M1_BLOCK / step) + (int)ceil(mb_resampler_latency(&up)) + 2;
        setLatency((uint32_t)latency);

        mb_resampler_reset(&up);
        out_fifo.len = latency;
        pending = 0.0;
    }

    void run(const float**, float** outputs, uint32_t frames,
             const MidiEvent* midi, uint32_t midi_count) override
    {
        configure_voices();

        // Render up to each MIDI event, then apply it: notes land on the
        // next Braids block (0.25 ms).
        uint32_t pos = 0;
        for (uint32_t e = 0; e <= midi_count; ++e) {
            const uint32_t at = e < midi_count ? std::min(std::max(midi[e].frame, pos), frames) : frames;
            pending += (at - pos) * step;
            while (pending >= M1_BLOCK) {
                render_block();
                pending -= M1_BLOCK;
            }
            pos = at;
            if (e < midi_count)
                read_midi(&midi[e]);
        }

        const int have = std::min((int)frames, out_fifo.len);
        mb_fifo_pop(&out_fifo, outputs, have);
        for (int c = 0; c < 2; ++c)
            for (uint32_t i = have; i < frames; ++i)
                outputs[c][i] = 0.0f;
        // Never hand the host a NaN (mb_safe.h).
        for (int c = 0; c < 2; ++c)
            mb_clean_block(outputs[c], (int)frames);
    }

private:
    // -----------------------------------------------------------------------
    // MIDI

    void read_midi(const MidiEvent* ev)
    {
        if (ev->size < 2)
            return;
        const uint8_t status = ev->data[0] & 0xF0;
        const uint8_t d1 = ev->data[1];
        const uint8_t d2 = ev->size > 2 ? ev->data[2] : 0;
        // Every MIDI switch off: MIDI is ignored altogether.
        if (values[M1_MIDI_PITCH] < 0.5f && values[M1_MIDI_TRIGGER] < 0.5f
            && values[M1_MIDI_GATE] < 0.5f)
            return;
        if (status == 0x90 && d2 > 0)
            note_on(d1, d2 / 127.0f);
        else if (status == 0x80 || status == 0x90)
            note_off(d1);
        else if (status == 0xE0)
            bend = (float)((d2 << 7 | d1) - 8192) / 8192.0f * M1_BEND_RANGE;
        else if (status == 0xB0 && (d1 == 120 || d1 == 123))
            all_notes_off();
    }

    void note_on(int key, float velocity)
    {
        m1_voice* v;
        if (voice_count == 1) {
            // Last note wins; a note played over another retriggers.
            stack_remove(key);
            if (stack_len < 128)
                stack[stack_len++] = key;
            v = voices[0];
        } else {
            v = allocate(key);
        }
        v->key = key;
        v->gate = true;
        v->used = true;
        v->velocity = velocity;
        v->age = ++clock;
        if (values[M1_MIDI_TRIGGER] > 0.5f)
            v->edge = true;
    }

    void note_off(int key)
    {
        if (voice_count == 1) {
            stack_remove(key);
            m1_voice* v = voices[0];
            if (v->key != key)
                return;
            if (stack_len > 0)
                v->key = stack[stack_len - 1];    // back to the held note, legato
            else
                v->gate = false;
            return;
        }
        for (int i = 0; i < voice_count; ++i) {
            if (voices[i]->gate && voices[i]->key == key) {
                voices[i]->gate = false;
                voices[i]->age = ++clock;
            }
        }
    }

    void all_notes_off()
    {
        for (int i = 0; i < M1_MAX_VOICES; ++i)
            voices[i]->gate = false;
        stack_len = 0;
    }

    // The voice already on this key, else the longest-released free one,
    // else the oldest playing one.
    m1_voice* allocate(int key)
    {
        m1_voice* best = NULL;
        for (int i = 0; i < voice_count; ++i)
            if (voices[i]->used && voices[i]->key == key)
                return voices[i];
        for (int i = 0; i < voice_count; ++i)
            if (!voices[i]->gate && (!best || voices[i]->age < best->age))
                best = voices[i];
        if (best)
            return best;
        for (int i = 0; i < voice_count; ++i)
            if (!best || voices[i]->age < best->age)
                best = voices[i];
        return best;
    }

    void stack_remove(int key)
    {
        int j = 0;
        for (int i = 0; i < stack_len; ++i)
            if (stack[i] != key)
                stack[j++] = stack[i];
        stack_len = j;
    }

    // A change of voice count starts over: no notes held, only voice 0
    // sounding.
    void configure_voices()
    {
        int n = (int)values[M1_VOICES];
        n = n < 1 ? 1 : (n > M1_MAX_VOICES ? M1_MAX_VOICES : n);
        if (n == voice_count)
            return;
        voice_count = n;
        all_notes_off();
        for (int i = 1; i < M1_MAX_VOICES; ++i)
            voices[i]->used = false;
    }

    int setting(int param) const
    {
        int v = (int)(values[param] + 0.5f);
        for (int s = 0; s < M1_SETTING_COUNT; ++s)
            if (m1_settings[s].param == param)
                return v < 0 ? 0 : (v > m1_settings[s].max ? m1_settings[s].max : v);
        return v;
    }

    // -----------------------------------------------------------------------
    // One Braids block per sounding voice (braids.cc RenderBlock), mixed
    // and resampled.

    void render_block()
    {
        const int shape_setting = setting(M1_SHAPE);
        const bool meta = setting(M1_META) != 0;
        const int attack = setting(M1_AD_ATTACK), decay = setting(M1_AD_DECAY);
        const int ad_fm = setting(M1_AD_FM), ad_timbre = setting(M1_AD_TIMBRE);
        const int ad_color = setting(M1_AD_COLOR), ad_vca = setting(M1_AD_VCA);
        const int scale = setting(M1_QUANTIZER), root = setting(M1_ROOT);
        const bool flatten = setting(M1_FLATTEN) != 0;
        const int drift = setting(M1_DRIFT);
        const int signature = setting(M1_SIGNATURE);
        const bool auto_trig = setting(M1_TRIG_SOURCE) != 0;
        const int td = setting(M1_TRIG_DELAY);
        const size_t decimation = (size_t)m1_decimation[setting(M1_RATE)];
        const uint16_t bit_mask = m1_bit_masks[setting(M1_BITS)];
        const int32_t transposition = (setting(M1_OCTAVE) - 2) * 12 * 128;
        const bool midi_gate = values[M1_MIDI_GATE] > 0.5f;
        const bool midi_pitch = values[M1_MIDI_PITCH] > 0.5f;
        const bool ad_used = ad_vca || ad_timbre || ad_color || ad_fm;
        const uint16_t sign_amount = (uint16_t)(signature * signature * 4095);

        // The analog sums the ADC reads.
        const float fm_volts = values[M1_FM_CV] * (values[M1_FM_AMOUNT] * 2.0f - 1.0f);
        const float knob_pitch = (values[M1_COARSE] * 2.0f - 1.0f) * M1_COARSE_RANGE
                               + (values[M1_FINE] * 2.0f - 1.0f) * M1_FINE_RANGE;
        const float timbre = values[M1_TIMBRE]
                           + values[M1_TIMBRE_CV] * M1_CV_PARAM * (values[M1_MODULATION] * 2.0f - 1.0f);
        const float color = values[M1_COLOR] + values[M1_COLOR_CV] * M1_CV_PARAM;

        // The trigger jack: a rising edge (with hysteresis) strikes every
        // sounding voice.
        const float trig_v = values[M1_TRIG_CV];
        bool jack_edge = false;
        if (!trig_high && trig_v > M1_GATE_THRESHOLD) {
            trig_high = true;
            jack_edge = true;
        } else if (trig_high && trig_v < M1_GATE_THRESHOLD / 3.0f) {
            trig_high = false;
        }

        // Meta: the FM channel picks the shape, from the one set.
        int shape = shape_setting;
        if (meta) {
            shape += (int)floorf(fm_volts * M1_CV_META);
            CONSTRAIN(shape, 0, (int)braids::MACRO_OSC_SHAPE_LAST_ACCESSIBLE_FROM_META);
        }

        float sum[M1_BLOCK] = {};

        for (int i = 0; i < voice_count; ++i) {
            m1_voice* v = voices[i];
            if (!v->used)
                continue;

            if (v->scale != scale) {
                v->scale = scale;
                v->quantizer.Configure(braids::scales[scale]);
            }

            v->envelope.Update(attack * 8, decay * 8);
            const uint32_t ad_value = v->envelope.Render();

            v->osc.set_shape((braids::MacroOscillatorShape)shape);

            // Timbre and color: CV + internal modulation.
            int32_t params[2];
            const float knob[2] = { timbre, color };
            const int ad_amount[2] = { ad_timbre, ad_color };
            for (int p = 0; p < 2; ++p) {
                int32_t value = (int32_t)(std::max(-1.0f, std::min(2.0f, knob[p])) * 32767.0f);
                value += (int32_t)(ad_value * ad_amount[p] >> 5);
                CONSTRAIN(value, 0, 32767);
                params[p] = value;
            }
            v->osc.set_parameters((int16_t)params[0], (int16_t)params[1]);

            // Pitch: the V/Oct channel (MIDI note, jack, bend and the
            // tuning knobs) through the quantizer, then FM.
            // MIDI Pitch off: as if no note had come (C4).
            const float note = (midi_pitch ? (float)v->key : 60.0f) + values[M1_VOCT_CV] * 12.0f
                + (midi_pitch ? bend : 0.0f) + knob_pitch;
            const int32_t note_code = (int32_t)lrintf(std::max(-8.0f, std::min(136.0f, note)) * 128.0f);
            int32_t pitch = v->quantizer.Process(note_code, (60 + root) << 7);
            if (!meta)
                pitch += (int32_t)lrintf(fm_volts * M1_CV_FM * 128.0f);

            // A pitch change of half a semitone or more is a trigger.
            const int32_t pitch_delta = pitch - v->previous_pitch;
            bool edge = v->edge || jack_edge;
            if (auto_trig && (pitch_delta >= 0x40 || -pitch_delta >= 0x40))
                edge = true;
            v->previous_pitch = pitch;
            v->edge = false;

            pitch += v->jitter.Render(drift);
            pitch += (int32_t)(ad_value * ad_fm >> 7);
            CONSTRAIN(pitch, 0, 16383);
            if (flatten)
                pitch = stmlib::Interpolate88(braids::lut_vco_detune, (uint16_t)(pitch << 2));
            // The firmware adds the Octave setting after its clamp, so high
            // octaves can pass 16383: the flute then reads past its
            // 128-entry filter table (harmless on the module, undefined
            // here). Clamp the sum to the same range.
            int32_t osc_pitch = pitch + transposition;
            CONSTRAIN(osc_pitch, 0, 16383);
            v->osc.set_pitch((int16_t)osc_pitch);

            // The trigger delay (TDLY): 125 us times 2^(n-1), counted in
            // blocks as the firmware checks it once per block.
            uint8_t sync[M1_BLOCK] = {};
            if (edge) {
                if (!ad_used)
                    sync[0] = 1;    // the trigger also hard-syncs the oscillator
                v->trigger_delay = 1 + (td ? 6 << td : 0);
            }
            bool strike = false;
            if (v->trigger_delay > 0) {
                v->trigger_delay -= M1_BLOCK;
                if (v->trigger_delay <= 0) {
                    v->trigger_delay = 0;
                    strike = true;
                }
            }
            if (strike) {
                v->osc.Strike();
                v->envelope.Trigger(braids::ENV_SEGMENT_ATTACK);
            }

            int16_t buffer[M1_BLOCK];
            v->osc.Render(sync, buffer, M1_BLOCK);

            // Sample rate and bit reduction, the VCA and the signature
            // waveshaper, as braids.cc.
            int16_t held = 0;
            const int32_t gain = ad_vca ? (int32_t)ad_value : 65535;
            const float gate_target = midi_gate ? (v->gate ? v->velocity : 0.0f) : 1.0f;
            for (int s = 0; s < M1_BLOCK; ++s) {
                if ((s % decimation) == 0)
                    held = (int16_t)(buffer[s] & bit_mask);
                const int16_t sample = (int16_t)(held * v->gain_lp >> 16);
                v->gain_lp += (uint16_t)((gain - v->gain_lp) >> 4);
                const int16_t warped = (int16_t)v->ws.Transform(sample);
                const int16_t out = stmlib::Mix(sample, warped, sign_amount);
                v->gate_lp += (gate_target - v->gate_lp) * M1_GATE_COEF;
                if (fabsf(v->gate_lp - gate_target) < 1e-6f)
                    v->gate_lp = gate_target;   // no denormals as it settles
                // The firmware negates for its DAC, whose stage inverts
                // back.
                sum[s] += out / 32768.0f * v->gate_lp;
            }
        }
        shared.active_shape.store(shape, std::memory_order_relaxed);

        // Volume, where the OUT jack is: an audio taper, ramped over the
        // block. Braids has one output: both channels.
        const float g_to = values[M1_VOLUME] * values[M1_VOLUME];
        float out[M1_BLOCK];
        for (int s = 0; s < M1_BLOCK; ++s) {
            const float g = out_gain + (g_to - out_gain) * (float)(s + 1) / (float)M1_BLOCK;
            out[s] = sum[s] * g;
        }
        out_gain = g_to;

        const float* blk[2] = { out, out };
        const int n = mb_resampler_process(&up, blk, M1_BLOCK, host_tmp, host_tmp_cap);
        // Several voices can sum past full scale, and the resampler can
        // overshoot: clip what the host gets, as a safety.
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < n; ++s)
                CONSTRAIN(host_tmp[c][s], -1.0f, 1.0f);
        mb_fifo_push(&out_fifo, host_tmp, n);
    }

    float values[M1_PARAM_COUNT];

    m1_voice* voices[M1_MAX_VOICES];
    int voice_count = 1;
    unsigned clock = 0;
    int stack[128];
    int stack_len = 0;
    float bend = 0.0f;
    bool trig_high = false;
    float out_gain = 1.0f;

    mb_arena io_arena;
    mb_resampler up;
    float* host_tmp[2];
    int host_tmp_cap = 0;
    mb_fifo out_fifo;
    double step = 1.0;      // Braids frames per host frame
    double pending = 0.0;   // Braids frames owed
    int latency = 0;

public:
    m1_shared shared;

private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Macro1)
};

Plugin* createPlugin() { return new Macro1(); }

END_NAMESPACE_DISTRHO

m1_shared* m1_shared_of(void* plugin)
{
    return plugin ? &static_cast<DISTRHO::Macro1*>((DISTRHO::Plugin*)plugin)->shared : nullptr;
}
