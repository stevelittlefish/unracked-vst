// Physical Synth: Mutable Instruments Elements as a plugin.
//
// Elements renders in blocks of 16 frames at 32 kHz, the hardware's
// codec rate, and reads its knobs and CVs once per block, as the
// firmware does (cv_scaler.cc). The host's audio input (summed to mono)
// is resampled to 32 kHz and fed to the Strike and/or Blow inputs; the
// output is resampled back. Each voice is a whole Elements part (exciter,
// resonator and reverb) with its own gate, strength and pitch; the knobs
// are shared. One voice (the default) is the hardware.

#include "DistrhoPlugin.hpp"

#include "elements/dsp/part.h"
#include "elements/resources.h"

#include "mb_arena.h"
#include "mb_fifo.h"
#include "mb_resample.h"
#include "mb_safe.h"

#include "physical_params.h"

#include <math.h>
#include <new>

START_NAMESPACE_DISTRHO

static const double PS_RATE = 32000.0;
static const int PS_BLOCK = 16;
// Each part's reverb buffer, as elements.cc.
static const int PS_REVERB_WORDS = 32768;

// CV inputs. The ADC reads the jacks inverted, with 0 V at the
// calibration offset. The offset default (cv_scaler.cc: 10 * 20 / 120 /
// 3.3) is a 10 V reference into an inverting stage with 20k feedback;
// the schematic's CV inputs are 100k, so a volt is 0.2 V at the 3.3 V
// ADC: 0.0606 of its range (x3.3 at full attenuverter: 0.2 per volt,
// +-5 V spans the knob).
static const float PS_CV_UNIT = 20.0f / 100.0f / 3.3f;
// Strength: the accent table is 3 dB per volt around unity at 0.5
// (resources/lookup_tables.py), a 30 dB range over 0..1: 0.1 per volt.
static const float PS_CV_STRENGTH = 0.1f;
static const float PS_BEND_RANGE = 2.0f;    // semitones
// elements.cc: the soft noise gate on each audio input.
static const float PS_NOISE_GATE = 0.0001f;

// The hardware's pot laws (cv_scaler.cc).
enum ps_law { PS_LINEAR, PS_QUADRATIC_BIPOLAR, PS_QUARTIC_BIPOLAR, PS_QUANTIZED_NOTE };

struct ps_voice {
    elements::Part* part;
    int key;
    bool gate;
    bool retrigger;     // hold the gate low for one block (legato or steal)
    bool sent_high;     // the gate the part got last block
    bool used;          // has had a note (voice 0 always sounds, as the module)
    float velocity;
    float note_lp;      // the V/Oct slew (cv_scaler.cc)
    unsigned age;
};

class PhysicalSynth : public Plugin {
public:
    PhysicalSynth()
        : Plugin(PS_PARAM_COUNT, 0, 0)
    {
        for (int i = 0; i < PS_PARAM_COUNT; ++i) {
            Parameter p;
            initParameter(i, p);
            values[i] = p.ranges.def;
        }

        // The arena hands out zeroed memory, as the hardware's globals:
        // Part leaves some members to that (panic_).
        const size_t part_size = (sizeof(elements::Part) + 64) * PS_MAX_VOICES;
        const size_t reverb_size = (PS_REVERB_WORDS * sizeof(uint16_t) + 64) * PS_MAX_VOICES;
        mb_arena_init(&dsp_arena, part_size + reverb_size + 4096);
        for (int i = 0; i < PS_MAX_VOICES; ++i) {
            ps_voice* v = &voices[i];
            void* mem = mb_arena_alloc(&dsp_arena, sizeof(elements::Part));
            uint16_t* reverb = MB_ARENA_NEW(&dsp_arena, uint16_t, PS_REVERB_WORDS);
            v->part = new (mem) elements::Part();
            v->part->Init(reverb);
            v->key = 60;
            v->gate = v->retrigger = v->sent_high = false;
            v->used = i == 0;
            v->velocity = 0.5f;
            v->note_lp = 60.0f;
            v->age = 0;
        }
        for (int i = 0; i < PS_POT_COUNT; ++i)
            pot_lp[i] = pot_law(i);
        pot_raw_note = values[PS_COARSE] * 60.0f;
        pot_quantized = floorf(pot_raw_note + 0.5f);
        for (int i = 0; i < PS_BIND_COUNT; ++i)
            bound[i] = bind_value(i);

        // Host-dependent buffers are made in activate().
        mb_arena_init(&io_arena, 0);
    }

    ~PhysicalSynth() override
    {
        for (int i = 0; i < PS_MAX_VOICES; ++i)
            voices[i].part->~Part();
        mb_arena_free(&dsp_arena);
        mb_arena_free(&io_arena);
    }

protected:
    const char* getLabel() const override { return "PhysicalSynth"; }
    const char* getDescription() const override
    {
        return "Modal synthesis voice, based on Mutable Instruments Elements.";
    }
    const char* getMaker() const override { return "Little Fish Audio"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(MB_VERSION_MAJOR, MB_VERSION_MINOR, MB_VERSION_PATCH); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupStereo;
        Plugin::initAudioPort(input, index, port);
        if (input) {
            port.name = index == 0 ? "Exciter In Left" : "Exciter In Right";
            port.symbol = index == 0 ? "exciter_in_l" : "exciter_in_r";
        }
    }

    void initParameter(uint32_t index, Parameter& p) override
    {
        p.hints = kParameterIsAutomatable;
        p.ranges.min = 0.0f;
        p.ranges.max = 1.0f;
        p.ranges.def = 0.5f;

        switch (index) {
        // Defaults: the patch Part::Init starts with (a struck modal
        // resonator), the attenuverters at noon.
        case PS_CONTOUR:       knob(p, "Contour", "contour", 1.0f); break;
        case PS_BOW_LEVEL:     knob(p, "Bow Level", "bow_level", 0.0f); break;
        case PS_BLOW_LEVEL:    knob(p, "Blow Level", "blow_level", 0.0f); break;
        case PS_STRIKE_LEVEL:  knob(p, "Strike Level", "strike_level", 0.8f); break;
        case PS_FLOW:          knob(p, "Flow", "flow", 0.5f); break;
        case PS_MALLET:        knob(p, "Mallet", "mallet", 0.5f); break;
        case PS_BOW_TIMBRE:    knob(p, "Bow Timbre", "bow_timbre", 0.5f); break;
        case PS_BLOW_TIMBRE:   knob(p, "Blow Timbre", "blow_timbre", 0.5f); break;
        case PS_STRIKE_TIMBRE: knob(p, "Strike Timbre", "strike_timbre", 0.5f); break;
        case PS_COARSE:        knob(p, "Coarse", "coarse", 0.5f); break;
        case PS_FINE:          knob(p, "Fine", "fine", 0.5f); break;
        case PS_FM_AMOUNT:     knob(p, "FM Amount", "fm_amount", 0.5f); break;
        case PS_GEOMETRY:      knob(p, "Geometry", "geometry", 0.2f); break;
        case PS_BRIGHTNESS:    knob(p, "Brightness", "brightness", 0.5f); break;
        case PS_DAMPING:       knob(p, "Damping", "damping", 0.25f); break;
        case PS_POSITION:      knob(p, "Position", "position", 0.3f); break;
        case PS_SPACE:         knob(p, "Space", "space", 0.5f); break;
        case PS_BOW_TIMBRE_AMT:    knob(p, "Bow Timbre Amount", "bow_timbre_amount", 0.5f); break;
        case PS_FLOW_AMT:          knob(p, "Flow Amount", "flow_amount", 0.5f); break;
        case PS_BLOW_TIMBRE_AMT:   knob(p, "Blow Timbre Amount", "blow_timbre_amount", 0.5f); break;
        case PS_MALLET_AMT:        knob(p, "Mallet Amount", "mallet_amount", 0.5f); break;
        case PS_STRIKE_TIMBRE_AMT: knob(p, "Strike Timbre Amount", "strike_timbre_amount", 0.5f); break;
        case PS_DAMPING_AMT:       knob(p, "Damping Amount", "damping_amount", 0.5f); break;
        case PS_GEOMETRY_AMT:      knob(p, "Geometry Amount", "geometry_amount", 0.5f); break;
        case PS_POSITION_AMT:      knob(p, "Position Amount", "position_amount", 0.5f); break;
        case PS_BRIGHTNESS_AMT:    knob(p, "Brightness Amount", "brightness_amount", 0.5f); break;
        case PS_SPACE_AMT:         knob(p, "Space Amount", "space_amount", 0.5f); break;
        case PS_PLAY:
            p.name = "Play"; p.symbol = "play";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case PS_RESONATOR_MODEL: {
            p.name = "Resonator Model"; p.symbol = "resonator_model";
            p.hints |= kParameterIsInteger;
            p.ranges.max = PS_MODEL_COUNT - 1;
            p.ranges.def = 0.0f;
            static ParameterEnumerationValue v[PS_MODEL_COUNT];
            for (int i = 0; i < PS_MODEL_COUNT; ++i) {
                v[i].value = (float)i;
                v[i].label = ps_model_names[i];
            }
            p.enumValues.count = PS_MODEL_COUNT;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case PS_MARKS_TUNE:
            p.name = "In-Tune Marks"; p.symbol = "marks_tune";
            p.hints = kParameterIsBoolean | kParameterIsInteger | kParameterIsHidden;
            p.ranges.def = 1.0f;
            break;
        case PS_OMINOUS:
            p.name = "Ominous Voice"; p.symbol = "ominous";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case PS_VOICES:
            p.name = "Voices"; p.symbol = "voices";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 1.0f;
            p.ranges.max = PS_MAX_VOICES;
            p.ranges.def = 1.0f;
            break;
        case PS_MIDI_PITCH:
            p.name = "MIDI Pitch"; p.symbol = "midi_pitch";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case PS_MIDI_GATE:
            p.name = "MIDI Gate"; p.symbol = "midi_gate";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case PS_MIDI_STRENGTH:
            p.name = "MIDI Strength"; p.symbol = "midi_strength";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case PS_INPUT_STRIKE:
            p.name = "Input to Strike"; p.symbol = "input_strike";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case PS_INPUT_BLOW:
            p.name = "Input to Blow"; p.symbol = "input_blow";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case PS_INPUT_GAIN:
            p.name = "Input Gain"; p.symbol = "input_gain"; p.unit = "dB";
            p.ranges.min = PS_INPUT_GAIN_MIN;
            p.ranges.max = PS_INPUT_GAIN_MAX;
            p.ranges.def = 0.0f;
            break;
        case PS_VOLUME: knob(p, "Volume", "volume", 1.0f); break;
        case PS_VOCT_CV:          jack(p, "V/Oct CV", "voct_cv"); break;
        case PS_FM_CV:            jack(p, "FM CV", "fm_cv"); break;
        case PS_GATE_CV:          jack(p, "Gate", "gate_cv"); break;
        case PS_STRENGTH_CV:      jack(p, "Strength CV", "strength_cv"); break;
        case PS_BOW_TIMBRE_CV:    jack(p, "Bow Timbre CV", "bow_timbre_cv"); break;
        case PS_FLOW_CV:          jack(p, "Flow CV", "flow_cv"); break;
        case PS_BLOW_TIMBRE_CV:   jack(p, "Blow Timbre CV", "blow_timbre_cv"); break;
        case PS_MALLET_CV:        jack(p, "Mallet CV", "mallet_cv"); break;
        case PS_STRIKE_TIMBRE_CV: jack(p, "Strike Timbre CV", "strike_timbre_cv"); break;
        case PS_DAMPING_CV:       jack(p, "Damping CV", "damping_cv"); break;
        case PS_GEOMETRY_CV:      jack(p, "Geometry CV", "geometry_cv"); break;
        case PS_POSITION_CV:      jack(p, "Position CV", "position_cv"); break;
        case PS_BRIGHTNESS_CV:    jack(p, "Brightness CV", "brightness_cv"); break;
        case PS_SPACE_CV:         jack(p, "Space CV", "space_cv"); break;
        }
    }

    static void knob(Parameter& p, const char* name, const char* symbol, float def)
    {
        p.name = name;
        p.symbol = symbol;
        p.ranges.def = def;
    }

    static void jack(Parameter& p, const char* name, const char* symbol)
    {
        p.name = name;
        p.symbol = symbol;
        p.unit = "V";
        p.ranges.min = PS_CV_MIN;
        p.ranges.max = PS_CV_MAX;
        p.ranges.def = 0.0f;
    }

    float getParameterValue(uint32_t index) const override { return values[index]; }
    void setParameterValue(uint32_t index, float value) override
    {
        // A NaN would stick in the smoothing and the DSP: ignored.
        if (isfinite(value))
            values[index] = value;
    }

    // The converters and FIFOs depend on the host's rate and block size,
    // so they are rebuilt here, off the audio thread.
    void activate() override
    {
        const double host_rate = getSampleRate();
        const int host_block = (int)getBufferSize();
        const int max_host = host_block + 64;
        step = PS_RATE / host_rate;
        const int max_mid = (int)(max_host * step) + 64;

        mb_arena_free(&io_arena);
        mb_arena_init(&io_arena, (16 << 20) + 16 * (max_host * 2 + max_mid + 8192) * sizeof(float));
        mb_resampler_init(&down, &io_arena, host_rate, PS_RATE, max_host);
        mb_resampler_init(&up, &io_arena, PS_RATE, host_rate, PS_BLOCK);
        for (int c = 0; c < 2; ++c) {
            mid_tmp[c] = MB_ARENA_NEW(&io_arena, float, max_mid);
            in_tmp[c] = MB_ARENA_NEW(&io_arena, float, max_host);
        }
        mid_tmp_cap = max_mid;
        host_tmp_cap = (int)(PS_BLOCK / step) + 16;
        for (int c = 0; c < 2; ++c)
            host_tmp[c] = MB_ARENA_NEW(&io_arena, float, host_tmp_cap);
        const int in_cap = max_mid + 4096;
        in_fifo = { { MB_ARENA_NEW(&io_arena, float, in_cap), MB_ARENA_NEW(&io_arena, float, in_cap) },
                    0, in_cap };
        const int out_cap = max_host * 2 + 4096;
        out_fifo = { { MB_ARENA_NEW(&io_arena, float, out_cap), MB_ARENA_NEW(&io_arena, float, out_cap) },
                     0, out_cap };

        latency = (int)ceil(mb_resampler_latency(&down) / step)
                + (int)ceil(PS_BLOCK / step)
                + (int)ceil(mb_resampler_latency(&up)) + 2;
        setLatency((uint32_t)latency);

        // Primed with the latency, so the output never runs dry.
        mb_resampler_reset(&down);
        mb_resampler_reset(&up);
        in_fifo.len = 0;
        out_fifo.len = latency;
        for (int c = 0; c < 2; ++c)
            memset(out_fifo.ch[c], 0, sizeof(float) * latency);
        input_gain = powf(10.0f, values[PS_INPUT_GAIN] / 20.0f);
    }

    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent* midi, uint32_t midi_count) override
    {
        configure_voices();

        // The input, as one mono signal, with the gain ramped over the
        // host block.
        const float gain_target = powf(10.0f, values[PS_INPUT_GAIN] / 20.0f);
        const float gain_step = (gain_target - input_gain) / (float)(frames ? frames : 1);
        const uint32_t n_in = std::min(frames, (uint32_t)(getBufferSize() + 64));
        for (uint32_t i = 0; i < n_in; ++i) {
            input_gain += gain_step;
            // Cleaned: a NaN would stay in the DSP's filters for good.
            in_tmp[0][i] = in_tmp[1][i] = 0.5f * (mb_clean(inputs[0][i]) + mb_clean(inputs[1][i])) * input_gain;
        }
        input_gain = gain_target;

        // Bring in the input up to each MIDI event and render what it
        // allows, then apply the event: notes land on the next Elements
        // block (0.5 ms), as on the hardware.
        uint32_t pos = 0;
        for (uint32_t e = 0; e <= midi_count; ++e) {
            const uint32_t at = e < midi_count ? std::min(std::max(midi[e].frame, pos), n_in) : n_in;
            if (at > pos) {
                const float* seg[2] = { in_tmp[0] + pos, in_tmp[1] + pos };
                const int n = mb_resampler_process(&down, seg, (int)(at - pos), mid_tmp, mid_tmp_cap);
                mb_fifo_push(&in_fifo, mid_tmp, n);
            }
            while (in_fifo.len >= PS_BLOCK) {
                render_block(in_fifo.ch[0]);
                mb_fifo_pop(&in_fifo, NULL, PS_BLOCK);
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
        if (values[PS_MIDI_PITCH] < 0.5f && values[PS_MIDI_GATE] < 0.5f
            && values[PS_MIDI_STRENGTH] < 0.5f)
            return;
        if (status == 0x90 && d2 > 0)
            note_on(d1, d2 / 127.0f);
        else if (status == 0x80 || status == 0x90)
            note_off(d1);
        else if (status == 0xE0)
            bend = (float)((d2 << 7 | d1) - 8192) / 8192.0f * PS_BEND_RANGE;
        else if (status == 0xB0 && (d1 == 120 || d1 == 123))
            all_notes_off();
    }

    void note_on(int key, float velocity)
    {
        ps_voice* v;
        if (voice_count == 1) {
            // Last note wins; a note played over another retriggers.
            stack_remove(key);
            if (stack_len < 128)
                stack[stack_len++] = key;
            v = &voices[0];
        } else {
            v = allocate(key);
        }
        // A gate still high must drop for a block to make a new edge.
        v->retrigger = v->sent_high;
        v->key = key;
        v->gate = true;
        v->used = true;
        v->velocity = velocity;
        v->age = ++clock;
        last_voice = (int)(v - voices);
    }

    void note_off(int key)
    {
        if (voice_count == 1) {
            stack_remove(key);
            ps_voice* v = &voices[0];
            if (v->key != key)
                return;
            if (stack_len > 0)
                v->key = stack[stack_len - 1];    // back to the held note, legato
            else
                v->gate = false;
            return;
        }
        for (int i = 0; i < voice_count; ++i) {
            if (voices[i].gate && voices[i].key == key) {
                voices[i].gate = false;
                voices[i].age = ++clock;
            }
        }
    }

    void all_notes_off()
    {
        for (int i = 0; i < PS_MAX_VOICES; ++i)
            voices[i].gate = false;
        stack_len = 0;
    }

    // The voice already on this key, else the longest-released free one,
    // else the oldest playing one.
    ps_voice* allocate(int key)
    {
        ps_voice* best = NULL;
        for (int i = 0; i < voice_count; ++i)
            if (voices[i].used && voices[i].key == key)
                return &voices[i];
        for (int i = 0; i < voice_count; ++i)
            if (!voices[i].gate && (!best || voices[i].age < best->age))
                best = &voices[i];
        if (best)
            return best;
        for (int i = 0; i < voice_count; ++i)
            if (!best || voices[i].age < best->age)
                best = &voices[i];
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
        int n = (int)values[PS_VOICES];
        n = n < 1 ? 1 : (n > PS_MAX_VOICES ? PS_MAX_VOICES : n);
        if (n == voice_count)
            return;
        voice_count = n;
        all_notes_off();
        for (int i = 1; i < PS_MAX_VOICES; ++i)
            voices[i].used = false;
        last_voice = 0;
    }

    // -----------------------------------------------------------------------
    // Knobs and CVs, as cv_scaler.cc: each pot through its law and a
    // one-pole filter, then the CV through the attenuverter.

    enum { PS_POT_COUNT = PS_SPACE_AMT + 1 };

    static ps_law law_of(int pot)
    {
        if (pot == PS_COARSE)
            return PS_QUANTIZED_NOTE;
        if (pot == PS_FM_AMOUNT)
            return PS_QUARTIC_BIPOLAR;
        if (pot == PS_FINE || (pot >= PS_BOW_TIMBRE_AMT && pot <= PS_SPACE_AMT))
            return PS_QUADRATIC_BIPOLAR;
        return PS_LINEAR;
    }

    float pot_law(int pot) const
    {
        const float v = values[pot];
        switch (law_of(pot)) {
        case PS_QUADRATIC_BIPOLAR: {
            const float x = v * 2.0f - 1.0f;
            const float x2 = x * x * 3.3f;
            return x < 0.0f ? -x2 : x2;
        }
        case PS_QUARTIC_BIPOLAR: {
            const float x = v * 2.0f - 1.0f;
            const float x4 = x * x * x * x * 3.3f;
            return x < 0.0f ? -x4 : x4;
        }
        default:
            return v;
        }
    }

    void read_pots()
    {
        for (int i = 0; i < PS_POT_COUNT; ++i)
            if (law_of(i) != PS_QUANTIZED_NOTE)
                pot_lp[i] += 0.01f * (pot_law(i) - pot_lp[i]);

        // Coarse: semitone steps with hysteresis (5 octaves).
        const float note = 60.0f * values[PS_COARSE];
        pot_raw_note += 0.5f * (note - pot_raw_note);
        const float hysteresis = pot_raw_note - pot_quantized > 0.0f ? -0.3f : 0.3f;
        pot_quantized = (float)(int)(pot_raw_note + hysteresis + 0.5f);
    }

    // The modulated parameters (cv_scaler.cc BIND), in Patch order.
    enum {
        PS_B_BOW_TIMBRE, PS_B_BLOW_META, PS_B_BLOW_TIMBRE, PS_B_STRIKE_META,
        PS_B_STRIKE_TIMBRE, PS_B_GEOMETRY, PS_B_BRIGHTNESS, PS_B_DAMPING,
        PS_B_POSITION, PS_B_SPACE, PS_BIND_COUNT
    };

    struct ps_bind { int pot, amount, cv; float lp, max; };

    static const ps_bind& bind_of(int b)
    {
        static const ps_bind binds[PS_BIND_COUNT] = {
            { PS_BOW_TIMBRE,    PS_BOW_TIMBRE_AMT,    PS_BOW_TIMBRE_CV,    1.0f,  0.9995f },
            { PS_FLOW,          PS_FLOW_AMT,          PS_FLOW_CV,          0.05f, 0.9995f },
            { PS_BLOW_TIMBRE,   PS_BLOW_TIMBRE_AMT,   PS_BLOW_TIMBRE_CV,   1.0f,  0.9995f },
            { PS_MALLET,        PS_MALLET_AMT,        PS_MALLET_CV,        0.05f, 0.9995f },
            { PS_STRIKE_TIMBRE, PS_STRIKE_TIMBRE_AMT, PS_STRIKE_TIMBRE_CV, 1.0f,  0.995f },
            { PS_GEOMETRY,      PS_GEOMETRY_AMT,      PS_GEOMETRY_CV,      0.05f, 0.9995f },
            { PS_BRIGHTNESS,    PS_BRIGHTNESS_AMT,    PS_BRIGHTNESS_CV,    1.0f,  0.9995f },
            { PS_DAMPING,       PS_DAMPING_AMT,       PS_DAMPING_CV,       1.0f,  0.9995f },
            { PS_POSITION,      PS_POSITION_AMT,      PS_POSITION_CV,      0.01f, 0.9995f },
            { PS_SPACE,         PS_SPACE_AMT,         PS_SPACE_CV,         0.01f, 2.0f },
        };
        return binds[b];
    }

    float bind_value(int b) const
    {
        const ps_bind& d = bind_of(b);
        float v = pot_lp[d.pot] + pot_lp[d.amount] * values[d.cv] * PS_CV_UNIT;
        CONSTRAIN(v, 0.0f, d.max);
        return v;
    }

    void read_controls(elements::Patch* patch)
    {
        read_pots();
        for (int b = 0; b < PS_BIND_COUNT; ++b) {
            const float v = bind_value(b);
            const float lp = bind_of(b).lp;
            bound[b] = lp == 1.0f ? v : bound[b] + (v - bound[b]) * lp;
        }
        patch->exciter_envelope_shape = pot_lp[PS_CONTOUR];
        patch->exciter_bow_level = pot_lp[PS_BOW_LEVEL];
        patch->exciter_blow_level = pot_lp[PS_BLOW_LEVEL];
        patch->exciter_strike_level = pot_lp[PS_STRIKE_LEVEL];
        patch->exciter_bow_timbre = bound[PS_B_BOW_TIMBRE];
        patch->exciter_blow_meta = bound[PS_B_BLOW_META];
        patch->exciter_blow_timbre = bound[PS_B_BLOW_TIMBRE];
        patch->exciter_strike_meta = bound[PS_B_STRIKE_META];
        patch->exciter_strike_timbre = bound[PS_B_STRIKE_TIMBRE];
        patch->resonator_geometry = bound[PS_B_GEOMETRY];
        patch->resonator_brightness = bound[PS_B_BRIGHTNESS];
        patch->resonator_damping = bound[PS_B_DAMPING];
        patch->resonator_position = bound[PS_B_POSITION];
        patch->space = bound[PS_B_SPACE];

        const float modulation = pot_lp[PS_FM_AMOUNT] * 49.5f * values[PS_FM_CV] * PS_CV_UNIT;
        modulation_lp += 0.5f * (modulation - modulation_lp);
    }

    // -----------------------------------------------------------------------
    // One Elements block for every sounding voice, mixed and resampled.

    void render_block(const float* in)
    {
        // The audio inputs, through the firmware's soft noise gates.
        const bool to_strike = values[PS_INPUT_STRIKE] > 0.5f;
        const bool to_blow = values[PS_INPUT_BLOW] > 0.5f;
        float strike_in[PS_BLOCK], blow_in[PS_BLOCK];
        static const float silence[PS_BLOCK] = {};
        for (int i = 0; i < PS_BLOCK; ++i) {
            const float s = to_strike ? in[i] : 0.0f;
            const float b = to_blow ? in[i] : 0.0f;
            float error = s * s - strike_level;
            strike_level += error * (error > 0.0f ? 0.1f : 0.0001f);
            strike_in[i] = s * (strike_level <= PS_NOISE_GATE ? strike_level / PS_NOISE_GATE : 1.0f);
            error = b * b - blow_level;
            blow_level += error * (error > 0.0f ? 0.1f : 0.0001f);
            blow_in[i] = b * (blow_level <= PS_NOISE_GATE ? blow_level / PS_NOISE_GATE : 1.0f);
        }

        elements::Patch controls;
        read_controls(&controls);
        int model = (int)values[PS_RESONATOR_MODEL];
        CONSTRAIN(model, 0, PS_MODEL_COUNT - 1);
        const bool ominous = values[PS_OMINOUS] > 0.5f;

        // Each MIDI switch on its own: Pitch off, the notes don't reach
        // V/Oct (as if no note had come); Gate and Strength likewise.
        const bool midi_pitch = values[PS_MIDI_PITCH] > 0.5f;
        const bool midi_gate = values[PS_MIDI_GATE] > 0.5f;
        const bool midi_strength = values[PS_MIDI_STRENGTH] > 0.5f;
        if (!midi_pitch && !midi_gate && !midi_strength) {
            for (int i = 0; i < PS_MAX_VOICES; ++i)
                voices[i].gate = false;
            stack_len = 0;
        }
        const bool panel_gate = values[PS_GATE_CV] > PS_GATE_THRESHOLD || values[PS_PLAY] > 0.5f;
        const float fine = pot_lp[PS_FINE] * (2.0f / 3.3f);

        float sum_l[PS_BLOCK] = {};
        float sum_r[PS_BLOCK] = {};
        bool any_gate = false;
        float exciter = 0.0f, resonator = 0.0f;

        for (int i = 0; i < voice_count; ++i) {
            ps_voice* v = &voices[i];
            if (!v->used)
                continue;
            elements::Part* part = v->part;
            elements::Patch* patch = part->mutable_patch();
            // Only what the CV scaler sets: the rest is the part's own
            // (its seeded "signature" values).
            patch->exciter_envelope_shape = controls.exciter_envelope_shape;
            patch->exciter_bow_level = controls.exciter_bow_level;
            patch->exciter_blow_level = controls.exciter_blow_level;
            patch->exciter_strike_level = controls.exciter_strike_level;
            patch->exciter_bow_timbre = controls.exciter_bow_timbre;
            patch->exciter_blow_meta = controls.exciter_blow_meta;
            patch->exciter_blow_timbre = controls.exciter_blow_timbre;
            patch->exciter_strike_meta = controls.exciter_strike_meta;
            patch->exciter_strike_timbre = controls.exciter_strike_timbre;
            patch->resonator_geometry = controls.resonator_geometry;
            patch->resonator_brightness = controls.resonator_brightness;
            patch->resonator_damping = controls.resonator_damping;
            patch->resonator_position = controls.resonator_position;
            patch->space = controls.space;
            part->set_resonator_model((elements::ResonatorModel)model);
            part->set_easter_egg(ominous);

            // V/Oct: the jack (C4 = 0 V) plus the voice's MIDI note and
            // the bend, slewed as cv_scaler.cc; Coarse at noon is the
            // note itself.
            const float target = values[PS_VOCT_CV] * 12.0f + (midi_pitch ? (float)v->key : 60.0f)
                + (midi_pitch ? bend : 0.0f);
            const float interval = target - v->note_lp;
            if (interval < -0.4f || interval > 0.4f)
                v->note_lp = target;
            else
                v->note_lp += 0.1f * interval;

            elements::PerformanceState s;
            s.note = v->note_lp + (pot_quantized - 30.0f) + fine;
            s.modulation = modulation_lp;
            CONSTRAIN(s.modulation, -60.0f, 60.0f);
            const bool held = v->gate && !v->retrigger;
            s.gate = panel_gate || (midi_gate && held);
            v->sent_high = midi_gate && held;
            v->retrigger = false;
            // Strength: 0.5 (unity accent) unpatched; the jack adds 0.1
            // per volt; the velocity moves it from there (64 is unity).
            s.strength = 0.5f + values[PS_STRENGTH_CV] * PS_CV_STRENGTH
                       + (midi_strength ? v->velocity - 0.5f : 0.0f);
            CONSTRAIN(s.strength, 0.0f, 1.0f);

            // The audio inputs go to the voice played last, as Part
            // gives them to its active voice.
            const bool feed = i == last_voice;
            float main[PS_BLOCK], aux[PS_BLOCK];
            part->Process(s, feed ? blow_in : silence, feed ? strike_in : silence,
                          main, aux, PS_BLOCK);
            // elements.cc: OUT R is main, OUT L is aux.
            for (int k = 0; k < PS_BLOCK; ++k) {
                sum_l[k] += aux[k];
                sum_r[k] += main[k];
            }
            any_gate = any_gate || part->gate();
            exciter = std::max(exciter, part->exciter_level());
            resonator = std::max(resonator, part->resonator_level());
        }
        shared.gate.store(any_gate, std::memory_order_relaxed);
        shared.exciter.store(led(exciter), std::memory_order_relaxed);
        shared.resonator.store(led(resonator), std::memory_order_relaxed);

        // Volume: an attenuator with an audio taper, ramped per block.
        const float gain = values[PS_VOLUME] * values[PS_VOLUME];
        for (int k = 0; k < PS_BLOCK; ++k) {
            const float g = out_gain + (gain - out_gain) * (float)(k + 1) / (float)PS_BLOCK;
            sum_l[k] *= g;
            sum_r[k] *= g;
        }
        out_gain = gain;

        float* blk[2] = { sum_l, sum_r };
        const int n = mb_resampler_process(&up, (const float* const*)blk, PS_BLOCK,
                                           host_tmp, host_tmp_cap);
        // Several voices can sum past full scale, and the resonators can
        // ring hard: clip what the host gets, as a safety.
        // Decaying resonators reach subnormal numbers: flush them, as
        // the hardware's 16-bit DAC would.
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < n; ++k) {
                CONSTRAIN(host_tmp[c][k], -1.0f, 1.0f);
                if (fabsf(host_tmp[c][k]) < 1e-20f)
                    host_tmp[c][k] = 0.0f;
            }
        mb_fifo_push(&out_fifo, host_tmp, n);
    }

    // ui.cc: LED brightness through the dB table.
    static float led(float level)
    {
        int i = (int)(level * 512.0f);
        CONSTRAIN(i, 0, LUT_DB_LED_BRIGHTNESS_SIZE - 1);
        return (float)elements::lut_db_led_brightness[i] / 255.0f;
    }

    float values[PS_PARAM_COUNT];
    float pot_lp[PS_POT_COUNT];
    float pot_raw_note = 30.0f;
    float pot_quantized = 30.0f;
    float bound[PS_BIND_COUNT];
    float modulation_lp = 0.0f;
    float strike_level = 0.0f;
    float blow_level = 0.0f;

    ps_voice voices[PS_MAX_VOICES];
    int voice_count = 1;
    int last_voice = 0;
    unsigned clock = 0;
    int stack[128];
    int stack_len = 0;
    float bend = 0.0f;
    float out_gain = 1.0f;
    float input_gain = 1.0f;
    mb_arena dsp_arena;

    mb_arena io_arena;
    mb_resampler down;
    mb_resampler up;
    float* in_tmp[2];
    float* mid_tmp[2];
    int mid_tmp_cap = 0;
    float* host_tmp[2];
    int host_tmp_cap = 0;
    mb_fifo in_fifo;
    mb_fifo out_fifo;
    double step = 1.0;      // Elements frames per host frame
    int latency = 0;

public:
    ps_shared shared;

private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhysicalSynth)
};

Plugin* createPlugin() { return new PhysicalSynth(); }

END_NAMESPACE_DISTRHO

ps_shared* ps_shared_of(void* plugin)
{
    return plugin ? &static_cast<DISTRHO::PhysicalSynth*>((DISTRHO::Plugin*)plugin)->shared : nullptr;
}
