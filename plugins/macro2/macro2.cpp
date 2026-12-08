// Macro 2: Mutable Instruments Plaits as a plugin.
//
// Plaits renders in blocks of 12 frames at the hardware's real sample
// rate, 47872.34 Hz (dsp.h: its tuning is computed for that rate), and
// reads its knobs and CVs once per block, as the firmware does. The
// output is resampled to the host's rate. Each voice is a whole Plaits
// voice with its own trigger, level and pitch; the knobs are shared.
// One voice (the default) is the hardware; more is a plugin extra.

#include "DistrhoPlugin.hpp"

#include "plaits/dsp/voice.h"
#include "stmlib/dsp/hysteresis_quantizer.h"
#include "stmlib/utils/buffer_allocator.h"

#include "mb_arena.h"

#include <new>
#include "mb_fifo.h"
#include "mb_resample.h"
#include "mb_safe.h"

#include "macro2_params.h"

#include <math.h>

START_NAMESPACE_DISTRHO

// The rate Plaits runs at, and its block size.
static const double M2_RATE = plaits::kCorrectedSampleRate;
static const int M2_BLOCK = (int)plaits::kBlockSize;
// Each voice's engines share this much RAM, as on the hardware (plaits.cc).
static const int M2_VOICE_RAM = 16384;

// CV inputs: Plaits units per volt, from the hardware's calibration
// defaults (settings.cc) with its ADC reading -5..+5 V as -1..+1.
static const float M2_CV_MODEL = 0.206f;     // -1.03 / -5
static const float M2_CV_FM = 12.0f;         // semitones
static const float M2_CV_HARMONICS = 0.2f;
static const float M2_CV_TIMBRE = 0.32f;     // -1.6 / -5, also Morph
static const float M2_CV_LEVEL = 0.12f;      // -0.6 / -5
// Trigger: high above 1 V (the firmware's threshold is 0.3, low again
// below 0.1).
static const float M2_CV_TRIGGER = 0.3f;
static const float M2_BEND_RANGE = 2.0f;     // semitones

struct m2_voice {
    plaits::Voice* voice;
    int key;
    bool gate;
    bool retrigger;     // hold the trigger low for one block (legato or steal)
    bool sent_high;     // the trigger the voice got last block
    bool used;          // has had a note (voice 0 always sounds, as the module)
    float velocity;
    float pitch_lp;
    unsigned age;       // when it was last started or released
};

class Macro2 : public Plugin {
public:
    Macro2()
        : Plugin(M2_PARAM_COUNT, 0, 0)
    {
        for (int i = 0; i < M2_PARAM_COUNT; ++i) {
            Parameter p;
            initParameter(i, p);
            values[i] = p.ranges.def;
        }

        // Each voice and its RAM in zeroed arena memory, as the hardware's
        // globals (and off the heap the host shares).
        mb_arena_init(&dsp_arena, M2_MAX_VOICES * (M2_VOICE_RAM + sizeof(plaits::Voice) + 128));
        for (int i = 0; i < M2_MAX_VOICES; ++i) {
            m2_voice* v = &voices[i];
            char* ram = MB_ARENA_NEW(&dsp_arena, char, M2_VOICE_RAM);
            stmlib::BufferAllocator allocator(ram, M2_VOICE_RAM);
            v->voice = new (mb_arena_alloc(&dsp_arena, sizeof(plaits::Voice))) plaits::Voice();
            v->voice->Init(&allocator);
            v->key = 60;
            v->gate = v->retrigger = v->sent_high = false;
            v->used = i == 0;
            v->velocity = 0.0f;
            v->pitch_lp = 0.0f;
            v->age = 0;
        }
        octave_quantizer.Init(9, 0.01f, false);
        for (int i = 0; i < M2_POT_COUNT; ++i)
            pot_lp[i] = pot_value(i);

        // Host-dependent buffers are made in activate().
        mb_arena_init(&io_arena, 0);
    }

    ~Macro2() override
    {
        for (int i = 0; i < M2_MAX_VOICES; ++i)
            voices[i].voice->~Voice();
        mb_arena_free(&dsp_arena);
        mb_arena_free(&io_arena);
    }

protected:
    const char* getLabel() const override { return "Macro2"; }
    const char* getDescription() const override
    {
        return "Macro oscillator, based on Mutable Instruments Plaits.";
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

        switch (index) {
        case M2_MODEL: {
            // The hardware's first start: the first green model.
            p.name = "Model"; p.symbol = "model";
            p.hints |= kParameterIsInteger;
            p.ranges.max = M2_MODEL_COUNT - 1;
            p.ranges.def = 8.0f;
            static ParameterEnumerationValue v[M2_MODEL_COUNT];
            for (int i = 0; i < M2_MODEL_COUNT; ++i) {
                v[i].value = (float)i;
                v[i].label = m2_model_names[i];
            }
            p.enumValues.count = M2_MODEL_COUNT;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case M2_FREQUENCY: p.name = "Frequency"; p.symbol = "frequency"; break;
        case M2_HARMONICS: p.name = "Harmonics"; p.symbol = "harmonics"; break;
        case M2_TIMBRE:    p.name = "Timbre";    p.symbol = "timbre";    break;
        case M2_MORPH:     p.name = "Morph";     p.symbol = "morph";     break;
        case M2_TIMBRE_AMOUNT: p.name = "Timbre Amount"; p.symbol = "timbre_amount"; break;
        case M2_FM_AMOUNT:     p.name = "FM Amount";     p.symbol = "fm_amount";     break;
        case M2_MORPH_AMOUNT:  p.name = "Morph Amount";  p.symbol = "morph_amount";  break;
        case M2_DECAY:      p.name = "Decay";      p.symbol = "decay";      break;
        case M2_LPG_COLOUR: p.name = "LPG Colour"; p.symbol = "lpg_colour"; p.ranges.def = 0.0f; break;
        case M2_RANGE: {
            p.name = "Range"; p.symbol = "range";
            p.hints |= kParameterIsInteger | kParameterIsHidden;
            p.ranges.max = M2_RANGE_COUNT - 1;
            p.ranges.def = M2_RANGE_DEFAULT;
            static ParameterEnumerationValue v[M2_RANGE_COUNT];
            for (int i = 0; i < M2_RANGE_COUNT; ++i) {
                v[i].value = (float)i;
                v[i].label = m2_range_names[i];
            }
            p.enumValues.count = M2_RANGE_COUNT;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case M2_FINE_TUNE:
            p.name = "Fine Tune"; p.symbol = "fine_tune";
            p.hints |= kParameterIsHidden;
            break;
        case M2_NAVIGATION:
            p.name = "Step All Models"; p.symbol = "navigation";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case M2_VOICES:
            p.name = "Voices"; p.symbol = "voices";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 1.0f;
            p.ranges.max = M2_MAX_VOICES;
            p.ranges.def = 1.0f;
            break;
        case M2_OUT_AUX: p.name = "Out/Aux Mix"; p.symbol = "out_aux"; p.ranges.def = 0.0f; break;
        case M2_MIDI_PITCH:
            p.name = "MIDI Pitch"; p.symbol = "midi_pitch";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case M2_MIDI_TRIGGER:
            p.name = "MIDI Trigger"; p.symbol = "midi_trigger";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case M2_MIDI_LEVEL:
            p.name = "MIDI Level"; p.symbol = "midi_level";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case M2_MODEL_CV:     jack(p, "Model CV", "model_cv");         break;
        case M2_TIMBRE_CV:    jack(p, "Timbre CV", "timbre_cv");       break;
        case M2_FM_CV:        jack(p, "FM CV", "fm_cv");               break;
        case M2_MORPH_CV:     jack(p, "Morph CV", "morph_cv");         break;
        case M2_HARMONICS_CV: jack(p, "Harmonics CV", "harmonics_cv"); break;
        case M2_TRIGGER_CV:   jack(p, "Trigger", "trigger_cv");        break;
        case M2_LEVEL_CV:     jack(p, "Level CV", "level_cv");         break;
        case M2_VOCT_CV:      jack(p, "V/Oct CV", "voct_cv");          break;
        case M2_SPREAD: p.name = "Stereo"; p.symbol = "spread"; p.ranges.def = 0.0f; break;
        case M2_OUTPUT_LEVEL: p.name = "Volume"; p.symbol = "output_level"; p.ranges.def = 1.0f; break;
        }
    }

    static void jack(Parameter& p, const char* name, const char* symbol)
    {
        p.name = name;
        p.symbol = symbol;
        p.unit = "V";
        p.ranges.min = M2_CV_MIN;
        p.ranges.max = M2_CV_MAX;
        p.ranges.def = 0.0f;
    }

    float getParameterValue(uint32_t index) const override { return values[index]; }
    void setParameterValue(uint32_t index, float value) override
    {
        // A NaN would stick in the smoothing and the DSP: ignored.
        if (isfinite(value))
            values[index] = value;
    }

    // The converter and FIFO depend on the host's rate and block size,
    // so they are rebuilt here, off the audio thread.
    void activate() override
    {
        const double host_rate = getSampleRate();
        const int host_block = (int)getBufferSize();
        const int max_host = host_block + 64;

        mb_arena_free(&io_arena);
        mb_arena_init(&io_arena, (8 << 20) + 8 * (max_host * 2 + 4096) * sizeof(float));
        mb_resampler_init(&up, &io_arena, M2_RATE, host_rate, M2_BLOCK);
        host_tmp_cap = (int)(M2_BLOCK * host_rate / M2_RATE) + 16;
        for (int c = 0; c < 2; ++c)
            host_tmp[c] = MB_ARENA_NEW(&io_arena, float, host_tmp_cap);
        const int cap = max_host * 2 + 4096;
        out_fifo = { { MB_ARENA_NEW(&io_arena, float, cap), MB_ARENA_NEW(&io_arena, float, cap) },
                     0, cap };
        step = M2_RATE / host_rate;

        latency = (int)ceil(M2_BLOCK / step) + (int)ceil(mb_resampler_latency(&up)) + 2;
        setLatency((uint32_t)latency);

        // Primed with the latency, so the output never runs dry.
        mb_resampler_reset(&up);
        out_fifo.len = latency;
        pending = 0.0;
    }

    void run(const float**, float** outputs, uint32_t frames,
             const MidiEvent* midi, uint32_t midi_count) override
    {
        configure_voices();

        // Render up to each MIDI event, then apply it: notes land on the
        // next Plaits block (0.25 ms), as on the hardware.
        uint32_t pos = 0;
        for (uint32_t e = 0; e <= midi_count; ++e) {
            const uint32_t at = e < midi_count ? std::min(std::max(midi[e].frame, pos), frames) : frames;
            pending += (at - pos) * step;
            while (pending >= M2_BLOCK) {
                render_block();
                pending -= M2_BLOCK;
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
        if (values[M2_MIDI_PITCH] < 0.5f && values[M2_MIDI_TRIGGER] < 0.5f
            && values[M2_MIDI_LEVEL] < 0.5f)
            return;
        if (status == 0x90 && d2 > 0)
            note_on(d1, d2 / 127.0f);
        else if (status == 0x80 || status == 0x90)
            note_off(d1);
        else if (status == 0xE0)
            bend = (float)((d2 << 7 | d1) - 8192) / 8192.0f * M2_BEND_RANGE;
        else if (status == 0xB0 && (d1 == 120 || d1 == 123))
            all_notes_off();
    }

    void note_on(int key, float velocity)
    {
        m2_voice* v;
        if (voice_count == 1) {
            // Last note wins; a note played over another retriggers.
            stack_remove(key);
            if (stack_len < 128)
                stack[stack_len++] = key;
            v = &voices[0];
        } else {
            v = allocate(key);
        }
        // A trigger still high (from a note this block replaced, or
        // still held) must drop for a block to make a new edge.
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
            m2_voice* v = &voices[0];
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
        for (int i = 0; i < M2_MAX_VOICES; ++i)
            voices[i].gate = false;
        stack_len = 0;
    }

    // The voice already on this key, else the longest-released free one,
    // else the oldest playing one.
    m2_voice* allocate(int key)
    {
        m2_voice* best = NULL;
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
        int n = (int)values[M2_VOICES];
        n = n < 1 ? 1 : (n > M2_MAX_VOICES ? M2_MAX_VOICES : n);
        if (n == voice_count)
            return;
        voice_count = n;
        all_notes_off();
        for (int i = 1; i < M2_MAX_VOICES; ++i)
            voices[i].used = false;
        last_voice = 0;
    }

    // -----------------------------------------------------------------------
    // Knobs, as the hardware's pot controllers (ui.cc): a one-pole filter
    // per block, then scale and offset.

    enum { M2_POT_COUNT = M2_MORPH_AMOUNT + 1 };

    float pot_value(int i) const { return values[i]; }

    void read_pots(plaits::Patch* patch)
    {
        static const float lp[M2_POT_COUNT] = {
            0.0f, 0.005f, 0.005f, 0.01f, 0.01f, 0.005f, 0.005f, 0.005f,
        };
        for (int i = M2_FREQUENCY; i < M2_POT_COUNT; ++i)
            ONE_POLE(pot_lp[i], values[i], lp[i]);

        const float transposition = pot_lp[M2_FREQUENCY] * 2.0f - 1.0f;
        // Always the full range: the hardware's Range and Fine Tune
        // settings are hidden parameters, kept so the order holds.
        const int range = M2_RANGE_DEFAULT;
        if (range == 0) {
            patch->note = -48.37f + transposition * 60.0f;
        } else if (range == M2_RANGE_QUANTIZED) {
            patch->note = 53.0f + values[M2_FINE_TUNE] * 14.0f + 12.0f * (float)(
                octave_quantizer.Process(0.5f * transposition + 0.5f) - 4);
        } else if (range == M2_RANGE_DEFAULT) {
            patch->note = 60.0f + transposition * 48.0f;
        } else {
            patch->note = transposition * 7.0f + (float)range * 12.0f;
        }
        patch->harmonics = pot_lp[M2_HARMONICS];
        patch->timbre = pot_lp[M2_TIMBRE];
        patch->morph = pot_lp[M2_MORPH];
        patch->timbre_modulation_amount = pot_lp[M2_TIMBRE_AMOUNT] * 2.0f - 1.0f;
        patch->frequency_modulation_amount = pot_lp[M2_FM_AMOUNT] * 2.0f - 1.0f;
        patch->morph_modulation_amount = pot_lp[M2_MORPH_AMOUNT] * 2.0f - 1.0f;
        int model = (int)values[M2_MODEL];
        CONSTRAIN(model, 0, M2_MODEL_COUNT - 1);
        patch->engine = model;
        patch->decay = values[M2_DECAY];
        patch->lpg_colour = values[M2_LPG_COLOUR];
    }

    // -----------------------------------------------------------------------
    // One Plaits block for every sounding voice, mixed and resampled.

    void render_block()
    {
        plaits::Patch patch;
        read_pots(&patch);

        const bool midi_trigger = values[M2_MIDI_TRIGGER] > 0.5f;
        const bool midi_level = values[M2_MIDI_LEVEL] > 0.5f;
        const bool midi_pitch = values[M2_MIDI_PITCH] > 0.5f;
        const float trigger_jack = values[M2_TRIGGER_CV] * M2_CV_TRIGGER;
        const float level_jack = values[M2_LEVEL_CV] * M2_CV_LEVEL;

        float sum_out[M2_BLOCK] = {};
        float sum_aux[M2_BLOCK] = {};

        for (int i = 0; i < voice_count; ++i) {
            m2_voice* v = &voices[i];
            if (!v->used)
                continue;

            plaits::Modulations m;
            m.engine = values[M2_MODEL_CV] * M2_CV_MODEL;
            m.frequency = values[M2_FM_CV] * M2_CV_FM;
            m.harmonics = values[M2_HARMONICS_CV] * M2_CV_HARMONICS;
            m.timbre = values[M2_TIMBRE_CV] * M2_CV_TIMBRE;
            m.morph = values[M2_MORPH_CV] * M2_CV_TIMBRE;

            // V/Oct: the jack (C4 = 0 V) plus the voice's MIDI note and
            // the pitch bend (MIDI Pitch off: as if no note had come),
            // smoothed as ui.cc does.
            const float note = values[M2_VOCT_CV] * 12.0f
                + (midi_pitch ? (float)(v->key - 60) : 0.0f) + (midi_pitch ? bend : 0.0f);
            ONE_POLE(v->pitch_lp, note, 0.7f);
            m.note = v->pitch_lp;

            const bool held = v->gate && !v->retrigger;
            m.trigger = std::max(trigger_jack, midi_trigger && held ? 1.0f : 0.0f);
            v->sent_high = midi_trigger && held;
            m.level = level_jack + (midi_level && v->gate ? v->velocity : 0.0f);
            v->retrigger = false;

            m.frequency_patched = values[M2_FM_CV] != 0.0f;
            m.timbre_patched = values[M2_TIMBRE_CV] != 0.0f;
            m.morph_patched = values[M2_MORPH_CV] != 0.0f;
            m.trigger_patched = values[M2_TRIGGER_CV] != 0.0f || midi_trigger;
            m.level_patched = values[M2_LEVEL_CV] != 0.0f || midi_level;

            plaits::Voice::Frame frames[M2_BLOCK];
            v->voice->Render(patch, m, frames, M2_BLOCK);

            // The DAC inverts: Plaits writes its output negated (voice.h).
            for (int s = 0; s < M2_BLOCK; ++s) {
                sum_out[s] += frames[s].out / -32768.0f;
                sum_aux[s] += frames[s].aux / -32768.0f;
            }
        }
        shared.active_model.store(voices[last_voice].voice->active_engine(),
                                  std::memory_order_relaxed);

        // Output section: each channel sits somewhere between OUT and
        // AUX. Mix is the centre; Spread moves left towards OUT and
        // right towards AUX (full: left OUT, right AUX, as patching both
        // jacks). Level is an attenuator with an audio taper, ramped
        // over the block.
        const float mix = values[M2_OUT_AUX];
        const float spread = values[M2_SPREAD];
        const float pos_l = mix * (1.0f - spread);
        const float pos_r = mix + (1.0f - mix) * spread;
        const float gain = values[M2_OUTPUT_LEVEL] * values[M2_OUTPUT_LEVEL];
        float out_l[M2_BLOCK], out_r[M2_BLOCK];
        for (int s = 0; s < M2_BLOCK; ++s) {
            const float g = out_gain + (gain - out_gain) * (float)(s + 1) / (float)M2_BLOCK;
            const float o = sum_out[s], a = sum_aux[s];
            out_l[s] = (o + (a - o) * pos_l) * g;
            out_r[s] = (o + (a - o) * pos_r) * g;
        }
        out_gain = gain;

        float* blk[2] = { out_l, out_r };
        const int n = mb_resampler_process(&up, (const float* const*)blk, M2_BLOCK,
                                           host_tmp, host_tmp_cap);
        // Several voices can sum past full scale, and the resampler can
        // overshoot on full-scale spikes: clip what the host gets, as a
        // safety.
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < n; ++s)
                CONSTRAIN(host_tmp[c][s], -1.0f, 1.0f);
        mb_fifo_push(&out_fifo, host_tmp, n);
    }

    float values[M2_PARAM_COUNT];
    float pot_lp[M2_POT_COUNT];
    stmlib::HysteresisQuantizer2 octave_quantizer;

    m2_voice voices[M2_MAX_VOICES];
    int voice_count = 1;
    int last_voice = 0;
    unsigned clock = 0;
    int stack[128];
    int stack_len = 0;
    float bend = 0.0f;
    float out_gain = 1.0f;     // Output Level gain at the end of the last block
    mb_arena dsp_arena;

    mb_arena io_arena;
    mb_resampler up;
    float* host_tmp[2];
    int host_tmp_cap = 0;
    mb_fifo out_fifo;
    double step = 1.0;      // Plaits frames per host frame
    double pending = 0.0;   // Plaits frames owed
    int latency = 0;

public:
    m2_shared shared;

private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Macro2)
};

Plugin* createPlugin() { return new Macro2(); }

END_NAMESPACE_DISTRHO

m2_shared* m2_shared_of(void* plugin)
{
    return plugin ? &static_cast<DISTRHO::Macro2*>((DISTRHO::Plugin*)plugin)->shared : nullptr;
}
