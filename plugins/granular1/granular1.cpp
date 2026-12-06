// Granular 1: Mutable Instruments Clouds as a plugin.
//
// Clouds runs at 32 kHz in blocks of 32 frames, as on the hardware (its
// low-fidelity modes halve the rate inside the processor). Host audio is
// resampled to 32 kHz, converted to the codec's 16-bit samples, run
// through the Clouds DSP a block at a time, and resampled back. Knobs go
// through the same smoothing and response as the hardware's (cv_scaler).

#include "DistrhoPlugin.hpp"

#include "clouds/dsp/granular_processor.h"
#include "clouds/resources.h"
#include "stmlib/dsp/dsp.h"

#include "mb_arena.h"
#include "mb_fifo.h"
#include "mb_resample.h"

#include "granular1_params.h"

#include <math.h>
#include <new>

START_NAMESPACE_DISTRHO

// Clouds' rate and block size (clouds.cc: codec at 32 kHz, 32 frames).
static const float G1_RATE = 32000.0f;
static const int G1_BLOCK = 32;

// Clouds' memory (clouds.cc): a large block in main RAM and a small one
// in the core-coupled RAM.
static const size_t G1_LARGE_MEM = 118784;
static const size_t G1_SMALL_MEM = 65536 - 128;

// Each knob's smoothing per block, from cv_scaler.cc's transformations.
static const float g1_smoothing[G1_REVERB + 1] = {
    0.05f,  // position
    0.01f,  // size
    0.01f,  // pitch
    0.01f,  // density
    0.01f,  // texture
    0.05f, 0.05f, 0.05f, 0.05f,     // the blend knob, for all four
};

class Granular1 : public Plugin {
public:
    Granular1()
        : Plugin(G1_PARAM_COUNT, 0, 0)
    {
        for (int i = 0; i < G1_PARAM_COUNT; ++i) {
            Parameter p;
            initParameter(i, p);
            values[i] = p.ranges.def;
        }
        for (int i = 0; i <= G1_REVERB; ++i)
            smoothed[i] = values[i];

        // On the hardware the processor is a global, so it starts zeroed;
        // build it in zeroed memory to start the same way.
        mb_arena_init(&dsp_arena, sizeof(clouds::GranularProcessor) + G1_LARGE_MEM + G1_SMALL_MEM + 256);
        void* mem = mb_arena_alloc(&dsp_arena, sizeof(clouds::GranularProcessor));
        processor = new (mem) clouds::GranularProcessor();
        uint8_t* large = MB_ARENA_NEW(&dsp_arena, uint8_t, G1_LARGE_MEM);
        uint8_t* small = MB_ARENA_NEW(&dsp_arena, uint8_t, G1_SMALL_MEM);
        processor->Init(large, G1_LARGE_MEM, small, G1_SMALL_MEM);
        processor->set_silence(false);
        configure_if_changed();

        mb_arena_init(&io_arena, 0);
    }

    ~Granular1() override
    {
        processor->~GranularProcessor();
        mb_arena_free(&dsp_arena);
        mb_arena_free(&io_arena);
    }

protected:
    const char* getLabel() const override { return "Granular1"; }
    const char* getDescription() const override
    {
        return "Granular texture synthesizer, based on Mutable Instruments Clouds.";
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
        case G1_POSITION: p.name = "Position"; p.symbol = "position"; p.ranges.def = 0.0f; break;
        case G1_SIZE:     p.name = "Size";     p.symbol = "size";     break;
        case G1_PITCH:    p.name = "Pitch";    p.symbol = "pitch";    break;
        case G1_DENSITY:
            p.name = "Density"; p.symbol = "density";
            // Noon makes no grains; start where they flow at random.
            p.ranges.def = 0.7f;
            break;
        case G1_TEXTURE:  p.name = "Texture";  p.symbol = "texture";  break;
        case G1_DRY_WET:  p.name = "Dry/Wet";  p.symbol = "dry_wet";  break;
        case G1_SPREAD:   p.name = "Stereo Spread"; p.symbol = "spread"; p.ranges.def = 0.0f; break;
        case G1_FEEDBACK: p.name = "Feedback"; p.symbol = "feedback"; p.ranges.def = 0.0f; break;
        case G1_REVERB:   p.name = "Reverb";   p.symbol = "reverb";   p.ranges.def = 0.0f; break;
        case G1_FREEZE:
            p.name = "Freeze"; p.symbol = "freeze";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case G1_MODE: {
            p.name = "Mode"; p.symbol = "mode";
            p.hints |= kParameterIsInteger;
            p.ranges.max = 3.0f;
            p.ranges.def = 0.0f;
            static ParameterEnumerationValue v[4] = {
                { 0.0f, g1_mode_names[0] }, { 1.0f, g1_mode_names[1] },
                { 2.0f, g1_mode_names[2] }, { 3.0f, g1_mode_names[3] },
            };
            p.enumValues.count = 4;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case G1_QUALITY: {
            p.name = "Quality"; p.symbol = "quality";
            p.hints |= kParameterIsInteger;
            p.ranges.max = 3.0f;
            p.ranges.def = 0.0f;
            static ParameterEnumerationValue v[4] = {
                { 0.0f, g1_quality_names[0] }, { 1.0f, g1_quality_names[1] },
                { 2.0f, g1_quality_names[2] }, { 3.0f, g1_quality_names[3] },
            };
            p.enumValues.count = 4;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case G1_INPUT_GAIN:
            p.name = "Input Gain"; p.symbol = "input_gain"; p.unit = "dB";
            p.ranges.min = G1_INPUT_GAIN_MIN;
            p.ranges.max = G1_INPUT_GAIN_MAX;
            p.ranges.def = 0.0f;
            break;
        case G1_BLEND_SELECT: {
            // Which parameter the panel's Blend knob shows: saved with
            // the project, but not something to automate.
            p.name = "Blend Knob"; p.symbol = "blend_select";
            p.hints = kParameterIsInteger;
            p.ranges.max = 3.0f;
            p.ranges.def = 0.0f;
            static ParameterEnumerationValue v[4] = {
                { 0.0f, "Dry/Wet" }, { 1.0f, "Stereo Spread" },
                { 2.0f, "Feedback" }, { 3.0f, "Reverb" },
            };
            p.enumValues.count = 4;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case G1_FREEZE_GATE:  jack(p, "Freeze Gate", "freeze_gate");   break;
        case G1_TRIGGER_GATE: jack(p, "Trigger Gate", "trigger_gate"); break;
        case G1_POSITION_CV:  jack(p, "Position CV", "position_cv");   break;
        case G1_SIZE_CV:      jack(p, "Size CV", "size_cv");           break;
        case G1_VOCT_CV:      jack(p, "V/Oct CV", "voct_cv");          break;
        case G1_BLEND_CV:     jack(p, "Blend CV", "blend_cv");         break;
        case G1_DENSITY_CV:   jack(p, "Density CV", "density_cv");     break;
        case G1_TEXTURE_CV:   jack(p, "Texture CV", "texture_cv");     break;
        }
    }

    // An input jack: volts, 0 (unplugged) by default.
    static void jack(Parameter& p, const char* name, const char* symbol)
    {
        p.name = name;
        p.symbol = symbol;
        p.unit = "V";
        p.ranges.min = G1_CV_MIN;
        p.ranges.max = G1_CV_MAX;
        p.ranges.def = 0.0f;
    }

    float getParameterValue(uint32_t index) const override { return values[index]; }
    void setParameterValue(uint32_t index, float value) override { values[index] = value; }

    // Converters and FIFOs depend on the host's rate and block size, so
    // they are rebuilt here, off the audio thread.
    void activate() override
    {
        const double host_rate = getSampleRate();
        const int host_block = (int)getBufferSize();
        const int max_mid = (int)(host_block * G1_RATE / host_rate) + 64;
        const int max_host = host_block + 64;

        mb_arena_free(&io_arena);
        size_t need = 2 * (4 << 20) + 16 * (max_mid + max_host + 4096) * sizeof(float);
        mb_arena_init(&io_arena, need);

        same_rate = fabs(host_rate - G1_RATE) < 0.5;
        mb_resampler_init(&down, &io_arena, host_rate, G1_RATE, host_block);
        mb_resampler_init(&up, &io_arena, G1_RATE, host_rate, max_mid + G1_BLOCK);
        mid_cap = max_mid + G1_BLOCK;
        host_tmp_cap = max_host * 2 + 4096;
        for (int c = 0; c < 2; ++c) {
            mid[c] = MB_ARENA_NEW(&io_arena, float, mid_cap);
            host_tmp[c] = MB_ARENA_NEW(&io_arena, float, host_tmp_cap);
        }
        in_fifo = { { MB_ARENA_NEW(&io_arena, float, max_mid + 4096),
                      MB_ARENA_NEW(&io_arena, float, max_mid + 4096) },
                    0, max_mid + 4096 };
        out_fifo = { { MB_ARENA_NEW(&io_arena, float, host_tmp_cap),
                       MB_ARENA_NEW(&io_arena, float, host_tmp_cap) },
                     0, host_tmp_cap };

        latency = (int)ceil(G1_BLOCK * host_rate / G1_RATE) + 2;
        if (!same_rate)
            latency += (int)ceil(mb_resampler_latency(&down) * host_rate / G1_RATE
                                 + mb_resampler_latency(&up)) + 2;
        setLatency((uint32_t)latency);

        // Start the round trip primed with the latency, so the output
        // never runs dry.
        mb_resampler_reset(&down);
        mb_resampler_reset(&up);
        in_fifo.len = 0;
        out_fifo.len = 0;
        for (int c = 0; c < 2; ++c)
            memset(host_tmp[c], 0, sizeof(float) * latency);
        mb_fifo_push(&out_fifo, host_tmp, latency);
    }

    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent* midi, uint32_t midi_count) override
    {
        read_midi(midi, midi_count);
        configure_if_changed();

        float* in_ptrs[2] = { (float*)inputs[0], (float*)inputs[1] };
        if (!same_rate) {
            int n = mb_resampler_process(&down, (const float* const*)in_ptrs,
                                         (int)frames, mid, mid_cap);
            mb_fifo_push(&in_fifo, mid, n);
        } else {
            mb_fifo_push(&in_fifo, in_ptrs, (int)frames);
        }

        while (in_fifo.len >= G1_BLOCK) {
            float l[G1_BLOCK], r[G1_BLOCK];
            float* blk[2] = { l, r };
            process_block(in_fifo.ch, blk);
            mb_fifo_pop(&in_fifo, NULL, G1_BLOCK);
            if (!same_rate) {
                int n = mb_resampler_process(&up, (const float* const*)blk,
                                             G1_BLOCK, host_tmp, host_tmp_cap);
                mb_fifo_push(&out_fifo, host_tmp, n);
            } else {
                mb_fifo_push(&out_fifo, blk, G1_BLOCK);
            }
        }

        int have = std::min((int)frames, out_fifo.len);
        mb_fifo_pop(&out_fifo, outputs, have);
        for (int c = 0; c < 2; ++c)
            for (uint32_t i = have; i < frames; ++i)
                outputs[c][i] = 0.0f;
    }

private:
    // MIDI is the trigger and V/oct inputs: a note fires a grain (or
    // restarts the loop), and sets the pitch relative to C4, held after
    // release as a CV would be.
    void read_midi(const MidiEvent* midi, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i) {
            if (midi[i].size < 3)
                continue;
            const uint8_t status = midi[i].data[0] & 0xF0;
            if (status == 0x90 && midi[i].data[2] > 0) {
                note = (float)midi[i].data[1] - 60.0f;
                trigger = true;
            }
        }
    }

    void configure_if_changed()
    {
        const int mode = (int)values[G1_MODE] & 3;
        const int quality = (int)values[G1_QUALITY] & 3;
        if (mode == configured_mode && quality == configured_quality)
            return;
        processor->set_playback_mode(clouds::PlaybackMode(mode));
        processor->set_quality(quality);
        // The hardware does this in its main loop; Process outputs
        // silence until it has.
        processor->Prepare();
        configured_mode = mode;
        configured_quality = quality;
    }

    void process_block(float* const in[2], float* const out[2])
    {
        // Knobs and jacks, as cv_scaler reads them once per block. The
        // Position and Density jacks are summed with their knobs before
        // the converter, so they share the knob's smoothing; the others
        // have their own (cv_scaler.cc's transformations).
        float target[G1_REVERB + 1];
        for (int i = 0; i <= G1_REVERB; ++i)
            target[i] = values[i];
        target[G1_POSITION] += values[G1_POSITION_CV] * 0.1f;
        target[G1_DENSITY] += values[G1_DENSITY_CV] * 0.1f;
        for (int i = 0; i <= G1_REVERB; ++i)
            smoothed[i] += g1_smoothing[i] * (target[i] - smoothed[i]);
        size_cv += 0.1f * (values[G1_SIZE_CV] * 0.1f - size_cv);
        texture_cv += 0.01f * (values[G1_TEXTURE_CV] * 0.2f - texture_cv);
        blend_cv += 0.2f * (values[G1_BLEND_CV] * 0.2f - blend_cv);

        // Blend CV modulates the parameter Blend sets; the others' share
        // fades out slowly (UpdateBlendParameters).
        const int blend_sel = (int)values[G1_BLEND_SELECT] & 3;
        for (int i = 0; i < 4; ++i) {
            const bool sel = i == blend_sel;
            blend_mod[i] += (sel ? 0.1f : 0.002f) * ((sel ? blend_cv : 0.0f) - blend_mod[i]);
        }

        clouds::Parameters* p = processor->mutable_parameters();
        p->position = clamp01(smoothed[G1_POSITION]);
        p->size = clamp01(smoothed[G1_SIZE] + size_cv);
        p->density = clamp01(smoothed[G1_DENSITY]);
        p->texture = clamp01(smoothed[G1_TEXTURE] + texture_cv);
        float dry_wet = (smoothed[G1_DRY_WET] + blend_mod[0]) * 1.05f - 0.025f;
        // Just under 1: at exactly 1 Clouds reads one past the end of
        // its crossfade tables (granular_processor.cc).
        CONSTRAIN(dry_wet, 0.0f, 0.99999f);
        p->dry_wet = dry_wet;
        p->stereo_spread = clamp01(smoothed[G1_SPREAD] + blend_mod[1]);
        p->feedback = clamp01(smoothed[G1_FEEDBACK] + blend_mod[2]);
        p->reverb = clamp01(smoothed[G1_REVERB] + blend_mod[3]);

        // V/oct: the MIDI note plus the jack. Jumps of more than half a
        // semitone are taken at once, smaller changes glide (cv_scaler.cc).
        const float voct = note + values[G1_VOCT_CV] * 12.0f;
        if (fabsf(voct - note_lp) > 0.5f)
            note_lp = voct;
        else
            ONE_POLE(note_lp, voct, 0.2f);
        float pitch = stmlib::Interpolate(clouds::lut_quantized_pitch,
                                          smoothed[G1_PITCH], 1024.0f) + note_lp;
        CONSTRAIN(pitch, -48.0f, 48.0f);
        p->pitch = pitch;

        // Freeze: the button, or the gate while it is high. Trigger: a
        // MIDI note or the gate's rising edge.
        p->freeze = values[G1_FREEZE] > 0.5f || values[G1_FREEZE_GATE] > G1_GATE_THRESHOLD;
        const bool trig_high = values[G1_TRIGGER_GATE] > G1_GATE_THRESHOLD;
        p->trigger = trigger || (trig_high && !trig_was_high);
        p->gate = trigger || trig_high;
        trig_was_high = trig_high;
        trigger = false;

        // Into the codec's 16-bit samples, with the input gain ramped
        // across the block so changes don't click.
        const float gain_target = powf(10.0f, values[G1_INPUT_GAIN] / 20.0f);
        const float gain_step = (gain_target - input_gain) / G1_BLOCK;
        clouds::ShortFrame sin[G1_BLOCK], sout[G1_BLOCK];
        for (int i = 0; i < G1_BLOCK; ++i) {
            input_gain += gain_step;
            sin[i].l = to_short(in[0][i] * input_gain);
            sin[i].r = to_short(in[1][i] * input_gain);
        }
        input_gain = gain_target;

        processor->Process(sin, sout, G1_BLOCK);
        // The hardware's main loop runs this between blocks, many times
        // over: it finishes the stretch mode's correlation search (four
        // calls) and the spectral mode's FFT frames (one per call).
        for (int i = 0; i < 4; ++i)
            processor->Prepare();

        // The meter (meter.h): the input, or the output while frozen.
        const clouds::ShortFrame* m = p->freeze ? sout : sin;
        for (int i = 0; i < G1_BLOCK; ++i) {
            const float x = std::max(fabsf((float)m[i].l), fabsf((float)m[i].r)) / 32768.0f;
            meter_peak += (x - meter_peak) * (x > meter_peak ? 100.0f / G1_RATE : 4.0f / G1_RATE);
        }
        shared.peak.store(meter_peak, std::memory_order_relaxed);

        for (int i = 0; i < G1_BLOCK; ++i) {
            out[0][i] = sout[i].l / 32768.0f;
            out[1][i] = sout[i].r / 32768.0f;
        }
    }

    static float clamp01(float x)
    {
        CONSTRAIN(x, 0.0f, 1.0f);
        return x;
    }

    static short to_short(float x)
    {
        // The codec clips at full scale.
        x *= 32768.0f;
        CONSTRAIN(x, -32768.0f, 32767.0f);
        return (short)lrintf(x);
    }

    float values[G1_PARAM_COUNT];
    float smoothed[G1_REVERB + 1];

    clouds::GranularProcessor* processor;
    mb_arena dsp_arena;
    int configured_mode = -1;
    int configured_quality = -1;

    mb_arena io_arena;
    mb_resampler down;
    mb_resampler up;
    bool same_rate = false;
    float* mid[2];
    int mid_cap = 0;
    float* host_tmp[2];
    int host_tmp_cap = 0;
    mb_fifo in_fifo;
    mb_fifo out_fifo;
    int latency = 0;

    float input_gain = 1.0f;
    float meter_peak = 0.0f;
    float note = 0.0f;
    float note_lp = 0.0f;
    bool trigger = false;
    bool trig_was_high = false;
    float size_cv = 0.0f;
    float texture_cv = 0.0f;
    float blend_cv = 0.0f;
    float blend_mod[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

public:
    g1_shared shared;

private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Granular1)
};

Plugin* createPlugin() { return new Granular1(); }

END_NAMESPACE_DISTRHO

g1_shared* g1_shared_of(void* plugin)
{
    return plugin ? &static_cast<DISTRHO::Granular1*>((DISTRHO::Plugin*)plugin)->shared : nullptr;
}
