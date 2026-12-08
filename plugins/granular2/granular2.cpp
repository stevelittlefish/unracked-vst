// Granular 2: Mutable Instruments Beads as a plugin.
//
// Beads runs at its own rate (24, 32 or 48 kHz, set by the quality mode;
// always 48 kHz for the oscillator) in blocks of rate / 4000 frames, as
// on the hardware. Host audio is resampled to that rate, run through the
// Beads DSP a block at a time, and resampled back. Knobs go through the
// same response curves and smoothing as the hardware's pots.

#include "DistrhoPlugin.hpp"

#include "beads/dsp/processor.h"
#include "beads/dsp/synth.h"
#include "stmlib/dsp/hysteresis_filter.h"
#include "stmlib/utils/gate_flags.h"

#include "mb_arena.h"

#include <new>
#include "mb_fifo.h"
#include "mb_resample.h"
#include "mb_safe.h"

#include "granular2_params.h"

// Beads sizes its buffers for 3-byte 12-bit stereo items; Windows
// compilers lay the bit-fields out as 4 bytes unless told not to
// (-mno-ms-bitfields, third_party/eurorack/CMakeLists.txt).
static_assert(sizeof(beads::Item<beads::RESOLUTION_12_BIT, 2>) == 3,
              "Beads' 12-bit delay line items must be packed into 3 bytes");

#include <math.h>

START_NAMESPACE_DISTRHO

// ---------------------------------------------------------------------------
// Parameters

// Parameters are listed in granular2_params.h.

// The hardware's pot response curves, from Beads' cv_reader.h.
enum g2_law { G2_LAW_NORMAL, G2_LAW_ATTENUVERTER, G2_LAW_DETUNE };

static float g2_apply_law(g2_law law, float v)
{
    if (law == G2_LAW_ATTENUVERTER) {
        v -= 0.5f;
        return (2.0f / 0.47f) * v * std::max(fabsf(v) - 0.03f, 0.0f);
    }
    if (law == G2_LAW_DETUNE) {
        float detune = 2.0f * v - 1.0f;
        float sign = detune < 0.0f ? -1.0f : 1.0f;
        detune = detune * sign * 6.0f;
        MAKE_INTEGRAL_FRACTIONAL(detune);
        const float intervals[8] = { 0.0f, 1.0f, 3.0f, 4.0f, 7.0f, 12.0f, 24.0f, 24.0f };
        detune_fractional = std::max((detune_fractional - 0.33333333f) * 1.5f, 0.0f);
        float a = intervals[detune_integral];
        float b = intervals[detune_integral + 1];
        return stmlib::Crossfade(a, b, stmlib::SmoothStep(detune_fractional)) * sign;
    }
    return v;
}

// One knob: the law, then the hardware's one-pole smoothing and
// hysteresis, run once per Beads block (4 kHz).
struct g2_pot {
    g2_law law;
    float lp;
    stmlib::HysteresisFilter hysteresis;
};

static void g2_pot_init(g2_pot* p, g2_law law, float hysteresis, float value)
{
    p->law = law;
    p->lp = g2_apply_law(law, value);
    p->hysteresis.Init(hysteresis);
    p->hysteresis.Process(p->lp, 0.0f);
}

static float g2_pot_process(g2_pot* p, float value)
{
    ONE_POLE(p->lp, g2_apply_law(p->law, value), 0.05f);
    return p->hysteresis.Process(p->lp);
}

// ---------------------------------------------------------------------------
// Input clipping, as the hardware's gain control with a manual gain
// (gain_control.cc): dirty tape soft-clips, clean tape fades from hard
// to soft clipping as the gain goes past what its auto-gain would pick
// for the signal, the others clip hard at full scale.

enum g2_clip_mode { G2_CLIP_HARD, G2_CLIP_SOFT, G2_CLIP_DYNAMIC };

struct g2_clipper {
    g2_clip_mode mode;
    float peak;             // input level, before the gain
    float agc_peak;         // the auto-gain's view of it
    float stable_agc_peak;  // ...as learnt in its first seconds
    float amount;           // soft clipping, 0..1
    float one_hertz;
    int time, ignore_time, active_time;     // samples
};

static void g2_clipper_init(g2_clipper* c, float rate, g2_clip_mode mode, bool reset)
{
    if (reset) {
        c->stable_agc_peak = c->agc_peak = c->peak = 0.5f;
        c->amount = 0.0f;
        c->time = 0;
        c->active_time = 0;
    }
    c->mode = mode;
    c->ignore_time = (int)(rate * 1.0f);
    // Once learnt, the level survives a quality change.
    const bool no_readjust = !reset && c->time && c->time >= c->active_time;
    c->active_time = (int)(rate * (1.0f + 5.0f));
    c->time = no_readjust ? c->active_time : 0;
    c->one_hertz = 1.0f / rate;
}

// in: the input before the gain; io: after it, clipped in place.
static void g2_clipper_process(g2_clipper* c, bool active, float gain,
                               const float* const in[2], beads::FloatFrame* io, int n)
{
    const float hz = n * c->one_hertz;
    if (c->time < c->ignore_time) {
        c->agc_peak = 0.5f;
    } else if (c->time < c->active_time) {
        SLOPE(c->agc_peak, c->peak, 10.0f * hz, 2.0f * hz);
        c->stable_agc_peak = c->agc_peak;
    } else {
        SLOPE(c->agc_peak, c->peak, 5.0f * hz,
              (c->peak > c->stable_agc_peak ? 0.5f : 0.01f) * hz);
    }
    if (active) {
        if (c->time > c->ignore_time || c->peak > 0.001f)
            c->time += n;
        if (c->time >= c->active_time)
            c->time = c->active_time;
    }

    float target = 0.0f;
    if (c->mode == G2_CLIP_SOFT) {
        target = 1.0f;
    } else if (c->mode == G2_CLIP_DYNAMIC) {
        const float optimal = std::min(0.9f / std::min(c->agc_peak, 0.9f), 40.0f);
        target = 2.0f * (gain / optimal - 0.75f);
        CONSTRAIN(target, 0.0f, 1.0f);
    }
    const float step = (target - c->amount) / n;

    for (int i = 0; i < n; ++i) {
        if (active) {
            const float x = std::max(fabsf(in[0][i]), fabsf(in[1][i]));
            SLOPE(c->peak, x, 0.1f, 2.0f * c->one_hertz);
        }
        c->amount += step;
        float l = io[i].l, r = io[i].r;
        const float bias = 0.05f;
        const float soft_l = (1.0f - bias) * stmlib::SoftClip(l + bias) - bias;
        const float soft_r = (1.0f - bias) * stmlib::SoftClip(r + bias) - bias;
        CONSTRAIN(l, -1.0f, 1.0f);
        CONSTRAIN(r, -1.0f, 1.0f);
        io[i].l = c->mode == G2_CLIP_HARD ? l : stmlib::Crossfade(l, soft_l, c->amount);
        io[i].r = c->mode == G2_CLIP_HARD ? r : stmlib::Crossfade(r, soft_r, c->amount);
    }
    c->amount = target;
}

// ---------------------------------------------------------------------------
// Engine state

// Beads processes this many frames per call at 48 kHz (rate / 4000).
static const int G2_MAX_BLOCK = 12;
// Rates Beads can run at; a converter pair is built for each.
static const int G2_RATE_COUNT = 3;
static const float g2_rates[G2_RATE_COUNT] = { 24000.0f, 32000.0f, 48000.0f };
// CV jacks (Assign, Time, Size, Shape, Pitch, Density): Beads units per
// volt, the most they reach, and their low-pass (settings.cc,
// cv_reader.cc). The hardware's ADC spans -5..+5 V.
static const int G2_CV_COUNT = 6;
static const float g2_cv_scale[G2_CV_COUNT] = { 0.2f, 0.32f, 0.32f, 0.32f, 12.0f, 0.2f };
static const float g2_cv_limit[G2_CV_COUNT] = { 1.0f, 1.6f, 1.6f, 1.6f, 60.0f, 1.0f };
static const float g2_cv_lp[G2_CV_COUNT] = { 0.1f, 0.5f, 0.5f, 0.5f, 1.0f, 1.0f };
// The hardware delays the seed input by 2.5 ms: 10 blocks.
static const int G2_SEED_DELAY = 10;
// Silence after a mode change, in Beads blocks, as the hardware does.
static const int G2_TRANSITION_BLOCKS = 4000 / 4;

class Granular2 : public Plugin {
public:
    Granular2()
        : Plugin(G2_PARAM_COUNT, 0, 0)
    {
        for (int i = 0; i < G2_PARAM_COUNT; ++i) {
            Parameter p;
            initParameter(i, p);
            values[i] = p.ranges.def;
        }

        // Beads' memory, laid out as on the hardware (beads.cc).
        mb_arena_init(&dsp_arena, 768 * 1024 + 32768 * sizeof(uint16_t)
                                  + sizeof(beads::Processor) + sizeof(beads::Synth) + 512);
        uint8_t* delay = MB_ARENA_NEW(&dsp_arena, uint8_t, 768 * 1024);
        uint16_t* reverb = MB_ARENA_NEW(&dsp_arena, uint16_t, 32768);
        uint8_t* buffers[3] = { delay, delay + 256 * 1024, delay + 512 * 1024 };
        // In zeroed arena memory, as the hardware's globals (and off the
        // heap the host shares).
        processor = new (mb_arena_alloc(&dsp_arena, sizeof(beads::Processor))) beads::Processor();
        synth = new (mb_arena_alloc(&dsp_arena, sizeof(beads::Synth))) beads::Synth();
        processor->Init(buffers, reverb);
        synth->Init(reverb);

        static const g2_law laws[] = {
            G2_LAW_NORMAL, G2_LAW_NORMAL, G2_LAW_NORMAL, G2_LAW_DETUNE,
            G2_LAW_ATTENUVERTER, G2_LAW_ATTENUVERTER,
            G2_LAW_ATTENUVERTER, G2_LAW_ATTENUVERTER,
            G2_LAW_NORMAL,
        };
        for (int i = 0; i <= G2_DENSITY; ++i)
            g2_pot_init(&pots[i], laws[i], i == G2_TIME ? 0.001f : 0.0f, values[i]);

        // Host-dependent buffers are made in activate(), which hosts
        // always call before run().
        mb_arena_init(&io_arena, 0);
    }

    ~Granular2() override
    {
        processor->~Processor();
        synth->~Synth();
        mb_arena_free(&dsp_arena);
        mb_arena_free(&io_arena);
    }

protected:
    const char* getLabel() const override { return "Granular2"; }
    const char* getDescription() const override
    {
        return "Granular texture processor, based on Mutable Instruments Beads.";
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
        case G2_TIME:   p.name = "Time";    p.symbol = "time";    break;
        case G2_SIZE:   p.name = "Size";    p.symbol = "size";    break;
        case G2_SHAPE:  p.name = "Shape";   p.symbol = "shape";   break;
        case G2_PITCH:  p.name = "Pitch";   p.symbol = "pitch";   break;
        case G2_TIME_AMOUNT:  p.name = "Time Amount";  p.symbol = "time_amount";  break;
        case G2_SIZE_AMOUNT:  p.name = "Size Amount";  p.symbol = "size_amount";  break;
        case G2_SHAPE_AMOUNT: p.name = "Shape Amount"; p.symbol = "shape_amount"; break;
        case G2_PITCH_AMOUNT: p.name = "Pitch Amount"; p.symbol = "pitch_amount"; break;
        case G2_DENSITY:
            p.name = "Density"; p.symbol = "density";
            // Noon makes no grains; start where grains flow at a steady rate.
            p.ranges.def = 0.75f;
            break;
        case G2_FEEDBACK: p.name = "Feedback"; p.symbol = "feedback"; p.ranges.def = 0.0f; break;
        case G2_DRY_WET:  p.name = "Dry/Wet";  p.symbol = "dry_wet";  break;
        case G2_REVERB:   p.name = "Reverb";   p.symbol = "reverb";   p.ranges.def = 0.0f; break;
        case G2_FREEZE:
            p.name = "Freeze"; p.symbol = "freeze";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case G2_SEED:
            p.name = "Seed"; p.symbol = "seed";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case G2_SEED_LOCK:
            // The hardware starts latched: grains flow at the Density
            // rate. Unlatched, grains only come while Seed is held.
            p.name = "Seed Lock"; p.symbol = "seed_lock";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case G2_QUALITY: {
            p.name = "Quality"; p.symbol = "quality";
            p.hints |= kParameterIsInteger;
            p.ranges.max = 3.0f;
            p.ranges.def = 3.0f;
            static ParameterEnumerationValue v[4] = {
                // Upstream's media, in its order (beads/dsp/processor.h).
                { 0.0f, "Dirty tape (24 kHz, 8-bit)" },
                { 1.0f, "Clean tape (24 kHz, 12-bit)" },
                { 2.0f, "Vintage digital (32 kHz, 12-bit)" },
                { 3.0f, "Digital (48 kHz, 16-bit)" },
            };
            p.enumValues.count = 4;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case G2_MODE: {
            p.name = "Mode"; p.symbol = "mode";
            p.hints |= kParameterIsInteger;
            p.ranges.max = 1.0f;
            p.ranges.def = 0.0f;
            static ParameterEnumerationValue v[2] = {
                { 0.0f, "Granular" },
                { 1.0f, "Oscillator" },
            };
            p.enumValues.count = 2;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case G2_TIME_SYNC:
            p.name = "Time Sync"; p.symbol = "time_sync";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case G2_MIDI_PITCH:
            p.name = "MIDI Pitch"; p.symbol = "midi_pitch";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case G2_MIDI_SEED:
            p.name = "MIDI Seed"; p.symbol = "midi_seed";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case G2_ASSIGN_CV:   jack(p, "Assign CV", "assign_cv");     break;
        case G2_TIME_CV:     jack(p, "Time CV", "time_cv");         break;
        case G2_SIZE_CV:     jack(p, "Size CV", "size_cv");         break;
        case G2_SHAPE_CV:    jack(p, "Shape CV", "shape_cv");       break;
        case G2_PITCH_CV:    jack(p, "Pitch CV", "pitch_cv");       break;
        case G2_DENSITY_CV:  jack(p, "Density CV", "density_cv");   break;
        case G2_FREEZE_GATE: jack(p, "Freeze Gate", "freeze_gate"); break;
        case G2_SEED_GATE:   jack(p, "Seed Gate", "seed_gate");     break;
        case G2_ASSIGN: {
            // The hardware's default destination is feedback.
            p.name = "Assign"; p.symbol = "assign";
            p.hints |= kParameterIsInteger;
            p.ranges.max = 2.0f;
            p.ranges.def = 0.0f;
            static ParameterEnumerationValue v[3] = {
                { 0.0f, "Feedback" }, { 1.0f, "Dry/Wet" }, { 2.0f, "Reverb" },
            };
            p.enumValues.count = 3;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case G2_INPUT_GAIN:
            p.name = "Input Gain"; p.symbol = "input_gain"; p.unit = "dB";
            p.ranges.min = G2_INPUT_GAIN_MIN;
            p.ranges.max = G2_INPUT_GAIN_MAX;
            p.ranges.def = 0.0f;
            break;
        }
    }

    static void jack(Parameter& p, const char* name, const char* symbol)
    {
        p.name = name;
        p.symbol = symbol;
        p.unit = "V";
        p.ranges.min = G2_CV_MIN;
        p.ranges.max = G2_CV_MAX;
        p.ranges.def = 0.0f;
    }

    float getParameterValue(uint32_t index) const override { return values[index]; }
    void setParameterValue(uint32_t index, float value) override
    {
        // A NaN would stick in the smoothing and the DSP: ignored.
        if (isfinite(value))
            values[index] = value;
    }

    // Converters and FIFOs depend on the host's rate and block size, so
    // they are rebuilt here, off the audio thread.
    void activate() override
    {
        const double host_rate = getSampleRate();
        const int host_block = (int)getBufferSize();
        // Most Beads frames one host block can make (at 48 kHz), plus slack.
        const int max_mid = (int)(host_block * 48000.0 / host_rate) + 64;
        const int max_host = host_block + 64;
        in_clean_cap = max_host;

        mb_arena_free(&io_arena);
        size_t need = 2 * G2_RATE_COUNT * (4 << 20) + 16 * (max_mid + max_host + 4096) * sizeof(float);
        mb_arena_init(&io_arena, need);

        for (int r = 0; r < G2_RATE_COUNT; ++r) {
            mb_resampler_init(&down[r], &io_arena, host_rate, g2_rates[r], host_block);
            mb_resampler_init(&up[r], &io_arena, g2_rates[r], host_rate, max_mid + G2_MAX_BLOCK);
        }
        mid_cap = max_mid + G2_MAX_BLOCK;
        for (int c = 0; c < 2; ++c) {
            mid[c] = MB_ARENA_NEW(&io_arena, float, mid_cap);
            in_clean[c] = MB_ARENA_NEW(&io_arena, float, max_host);
            host_tmp[c] = MB_ARENA_NEW(&io_arena, float, max_host * 2 + 4096);
        }
        in_fifo = { { MB_ARENA_NEW(&io_arena, float, max_mid + 4096),
                      MB_ARENA_NEW(&io_arena, float, max_mid + 4096) },
                    0, max_mid + 4096 };
        out_fifo = { { MB_ARENA_NEW(&io_arena, float, max_host * 2 + 4096),
                       MB_ARENA_NEW(&io_arena, float, max_host * 2 + 4096) },
                     0, max_host * 2 + 4096 };
        host_tmp_cap = max_host * 2 + 4096;

        // One latency for every mode, the largest, so switching modes
        // never changes it (CLAP only allows changes in activate).
        latency = 0;
        for (int r = 0; r < G2_RATE_COUNT; ++r) {
            const bool same = fabs(host_rate - g2_rates[r]) < 0.5;
            const int block = (int)(g2_rates[r] / 4000.0f);
            int l = (int)ceil(block * host_rate / g2_rates[r]) + 2;
            if (!same)
                l += (int)ceil(mb_resampler_latency(&down[r]) * host_rate / g2_rates[r]
                               + mb_resampler_latency(&up[r])) + 2;
            latency = std::max(latency, l);
        }
        setLatency((uint32_t)latency);

        configured_media = -1;
        configured_mode = -1;
    }

    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent* midi, uint32_t midi_count) override
    {
        const bool midi_pitch = values[G2_MIDI_PITCH] > 0.5f;
        if (midi_pitch || values[G2_MIDI_SEED] > 0.5f) {
            read_midi(midi, midi_count);
        } else {
            // Both off: as if no note had ever come.
            for (int n = 0; n < 128; ++n)
                held[n] = false;
            seed_pulse = seed_retrigger = false;
        }
        // MIDI Pitch off: the notes don't reach the pitch.
        if (!midi_pitch)
            has_note = false;
        const TimePosition& tp = getTimePosition();
        if (tp.bbt.valid && tp.bbt.beatsPerMinute > 0.0)
            shared.bpm.store((float)tp.bbt.beatsPerMinute, std::memory_order_relaxed);
        configure_if_changed();

        const int r = rate_index;
        const bool resample = !same_rate[r];

        // Host audio into Beads' rate.
        // A cleaned copy: a NaN from the host would stay in the DSP's
        // filters for good. (The host never sends more than its block.)
        const uint32_t n_in = std::min(frames, (uint32_t)in_clean_cap);
        for (int c = 0; c < 2; ++c)
            for (uint32_t i = 0; i < n_in; ++i)
                in_clean[c][i] = mb_clean(inputs[c][i]);
        float* in_ptrs[2] = { in_clean[0], in_clean[1] };
        if (resample) {
            int n = mb_resampler_process(&down[r], (const float* const*)in_ptrs,
                                         (int)n_in, mid, mid_cap);
            mb_fifo_push(&in_fifo, mid, n);
        } else {
            mb_fifo_push(&in_fifo, in_ptrs, (int)n_in);
        }

        // Beads, a hardware-sized block at a time.
        while (in_fifo.len >= block_size) {
            float* blk[2];
            float l[G2_MAX_BLOCK], rr[G2_MAX_BLOCK];
            blk[0] = l;
            blk[1] = rr;
            process_block(in_fifo.ch, blk);
            mb_fifo_pop(&in_fifo, NULL, block_size);
            if (resample) {
                int n = mb_resampler_process(&up[r], (const float* const*)blk,
                                             block_size, host_tmp, host_tmp_cap);
                mb_fifo_push(&out_fifo, host_tmp, n);
            } else {
                mb_fifo_push(&out_fifo, blk, block_size);
            }
        }

        // Back to the host. The FIFO was primed with the latency, so it
        // only runs short if something has gone wrong; pad with silence.
        int have = std::min((int)frames, out_fifo.len);
        mb_fifo_pop(&out_fifo, outputs, have);
        for (int c = 0; c < 2; ++c)
            for (uint32_t i = have; i < frames; ++i)
                outputs[c][i] = 0.0f;
        // Never hand the host a NaN (mb_safe.h).
        for (int c = 0; c < 2; ++c)
            mb_clean_block(outputs[c], (int)frames);
    }

private:
    void read_midi(const MidiEvent* midi, uint32_t count)
    {
        for (uint32_t i = 0; i < count; ++i) {
            if (midi[i].size < 3)
                continue;
            const uint8_t status = midi[i].data[0] & 0xF0;
            const uint8_t note = midi[i].data[1];
            const uint8_t velocity = midi[i].data[2];
            if (status == 0x90 && velocity > 0) {
                // Last note wins; the pitch stays after release, as a CV would.
                held[note] = true;
                last_note = note;
                has_note = true;
                // The Seed gate: high while a note is held; a new note
                // makes an edge even over a held one (low for a block).
                seed_pulse = true;
                seed_retrigger = seed_retrigger || seed_sent_high;
            } else if (status == 0x80 || (status == 0x90 && velocity == 0)) {
                held[note] = false;
                if (note == last_note)
                    for (int n = 127; n >= 0; --n)
                        if (held[n]) { last_note = n; break; }
            }
        }
    }

    void configure_if_changed()
    {
        const int media = (int)values[G2_QUALITY];
        const int mode = (int)values[G2_MODE];
        if (media == configured_media && mode == configured_mode)
            return;

        beads_media = beads::Processor::Media(media);
        processor->Configure(beads_media, false);

        const float rate = mode == G2_MODE_OSCILLATOR ? 48000.0f : processor->sample_rate();
        rate_index = rate == 24000.0f ? 0 : (rate == 32000.0f ? 1 : 2);
        block_size = (int)(rate / 4000.0f);
        for (int i = 0; i < G2_RATE_COUNT; ++i)
            same_rate[i] = fabs(getSampleRate() - g2_rates[i]) < 0.5;

        // Start the round trip over at the new rate, primed with the
        // latency so the output never runs dry.
        mb_resampler_reset(&down[rate_index]);
        mb_resampler_reset(&up[rate_index]);
        in_fifo.len = 0;
        out_fifo.len = 0;
        float* zero[2] = { host_tmp[0], host_tmp[1] };
        for (int c = 0; c < 2; ++c)
            memset(host_tmp[c], 0, sizeof(float) * latency);
        mb_fifo_push(&out_fifo, zero, latency);

        // The hardware restarts its gain control's learning when the
        // source changes, and keeps it across quality changes.
        const g2_clip_mode clip = media == beads::Processor::MEDIA_DIRTY_TAPE ? G2_CLIP_SOFT
            : (media == beads::Processor::MEDIA_CLEAN_TAPE ? G2_CLIP_DYNAMIC : G2_CLIP_HARD);
        g2_clipper_init(&clipper, rate, clip, mode != configured_mode);

        transition_blocks = G2_TRANSITION_BLOCKS;
        configured_media = media;
        configured_mode = mode;
    }

    void process_block(float* const in[2], float* const out[2])
    {
        const int n = block_size;

        // Knobs, at the hardware's 4 kHz block rate.
        // Time Sync in granular mode (the delay mode is clocked instead,
        // below): the knob picks a note value, held at the host's tempo.
        float knobs[G2_DENSITY + 1];
        for (int i = 0; i <= G2_DENSITY; ++i)
            knobs[i] = values[i];
        if (values[G2_TIME_SYNC] > 0.5f && configured_mode == G2_MODE_GRANULAR
            && values[G2_SIZE] <= G2_SIZE_DELAY) {
            float bpm = shared.bpm.load(std::memory_order_relaxed);
            knobs[G2_TIME] = g2_synced_time(configured_media, values[G2_TIME],
                                            bpm > 0.0f ? bpm : 120.0f);
        }
        float pot[G2_DENSITY + 1];
        for (int i = 0; i <= G2_DENSITY; ++i)
            pot[i] = g2_pot_process(&pots[i], knobs[i]);

        // CV inputs: volts to Beads' units, as the hardware's calibration
        // defaults map its -5..+5 V range (settings.cc), with the same
        // low-pass (cv_reader.cc). 0 V means nothing is patched.
        float cv[G2_CV_COUNT];
        for (int i = 0; i < G2_CV_COUNT; ++i) {
            const float v = values[G2_ASSIGN_CV + i];
            ONE_POLE(cv_lp[i], v * g2_cv_scale[i], g2_cv_lp[i]);
            cv[i] = cv_lp[i];
            CONSTRAIN(cv[i], -g2_cv_limit[i], g2_cv_limit[i]);
        }

        beads::Parameters p;
        beads::RandomizedParameter* rp[4] = { &p.time, &p.size, &p.shape, &p.pitch };
        for (int i = 0; i < 4; ++i) {
            rp[i]->base = pot[G2_TIME + i];
            rp[i]->attenuverter = pot[G2_TIME_AMOUNT + i];
            rp[i]->cv = cv[1 + i];
            rp[i]->has_cv = values[G2_TIME_CV + i] != 0.0f;
        }
        p.monophonic_mode = false;

        const bool oscillator = configured_mode == G2_MODE_OSCILLATOR;
        if (oscillator && has_note) {
            // MIDI is a 1 V/octave source too, C4 = 0 V, summed with the jack.
            p.pitch.cv = std::min(std::max(p.pitch.cv + (float)(last_note - 60), -60.0f), 60.0f);
            p.pitch.has_cv = true;
        } else if (has_note) {
            // Granular: a transposition, C4 = none, added to the knob. Not
            // through the Pitch jack: its attenurandomizer scales a patched
            // CV, so at noon a note would do nothing.
            p.pitch.base = std::min(std::max(p.pitch.base + (float)(last_note - 60), -60.0f), 60.0f);
        }

        beads::ModulatedParameter density;
        density.base = pot[G2_DENSITY];
        density.cv = values[G2_DENSITY_CV] != 0.0f ? cv[5] : 0.0f;

        // The assignable CV adds to one of the mix knobs (beads.cc).
        float mix[3] = { values[G2_FEEDBACK], values[G2_DRY_WET], values[G2_REVERB] };
        const int assign = (int)values[G2_ASSIGN];
        for (int i = 0; i < 3; ++i) {
            mix[i] = mix[i] * 1.005f + (i == assign ? cv[0] : 0.0f);
            CONSTRAIN(mix[i], 0.0f, 1.0f);
        }
        beads::Processor::MixParameters m;
        m.feedback = mix[0];
        m.dry_wet = mix[1];
        m.reverb_amount = mix[2];
        m.output_gate = false;

        const beads::SeedButtonState seed = values[G2_SEED_LOCK] > 0.5f
            ? beads::SEED_BUTTON_STATE_LOCKED
            : (values[G2_SEED] > 0.5f ? beads::SEED_BUTTON_STATE_ON
                                      : beads::SEED_BUTTON_STATE_OFF);
        bool freeze[G2_MAX_BLOCK];
        const bool freeze_gate = values[G2_FREEZE_GATE] > G2_GATE_THRESHOLD;
        for (int i = 0; i < n; ++i)
            freeze[i] = values[G2_FREEZE] > 0.5f || freeze_gate;

        // Seed jack: patched (non-zero), its gate goes to the trigger
        // generator 10 blocks (2.5 ms) late, as on the hardware, so CVs
        // that change with the gate have settled.
        // MIDI Seed: held notes are the gate, as a sequencer's patched
        // into the jack (so the jack counts as patched while it is on).
        const bool midi_seed = values[G2_MIDI_SEED] > 0.5f;
        bool midi_seed_high = false;
        if (midi_seed) {
            bool any = seed_pulse;
            for (int k = 0; k < 128 && !any; ++k)
                any = held[k];
            midi_seed_high = any && !seed_retrigger;
        }
        seed_pulse = seed_retrigger = false;
        seed_sent_high = midi_seed_high;
        seed_delay[seed_delay_pos] = values[G2_SEED_GATE] > G2_GATE_THRESHOLD || midi_seed_high;
        seed_delay_pos = (seed_delay_pos + 1) % G2_SEED_DELAY;
        const bool seed_high = seed_delay[seed_delay_pos];
        stmlib::GateFlags seed_flags[G2_MAX_BLOCK];
        const stmlib::GateFlags* seed_input = NULL;
        // Time Sync in the delay mode: the host's tempo clocks the delay
        // in place of the Seed jack, as a clock patched there would, but
        // set directly (DelayClock::Set) so it is right from the start.
        // Beads' own hysteresis: in above 0.99, out below 0.98.
        if (values[G2_SIZE] > 0.99f)
            delay_mode = true;
        else if (values[G2_SIZE] < 0.98f)
            delay_mode = false;
        const bool delay_synced = values[G2_TIME_SYNC] > 0.5f
            && configured_mode == G2_MODE_GRANULAR && delay_mode;
        if (delay_synced) {
            float bpm = shared.bpm.load(std::memory_order_relaxed);
            if (bpm <= 0.0f)
                bpm = 120.0f;
            processor->set_delay_clock(g2_delay_clock_beats(bpm) * 60.0f / bpm);
            for (int i = 0; i < n; ++i)
                seed_flags[i] = stmlib::GATE_FLAG_LOW;
            previous_seed = stmlib::GATE_FLAG_LOW;
            seed_input = seed_flags;
        } else if (values[G2_SEED_GATE] != 0.0f || midi_seed) {
            for (int i = 0; i < n; ++i)
                previous_seed = seed_flags[i] = stmlib::ExtractGateFlags(previous_seed, seed_high);
            seed_input = seed_flags;
        } else {
            previous_seed = stmlib::GATE_FLAG_LOW;
        }

        // Input gain, ramped across the block so changes don't click.
        const float gain_target = powf(10.0f, values[G2_INPUT_GAIN] / 20.0f);
        const float gain_step = (gain_target - input_gain) / n;
        beads::FloatFrame fin[G2_MAX_BLOCK], fout[G2_MAX_BLOCK];
        for (int i = 0; i < n; ++i) {
            input_gain += gain_step;
            fin[i].l = in[0][i] * input_gain;
            fin[i].r = in[1][i] * input_gain;
        }
        input_gain = gain_target;

        // Input meter, as the hardware's gain control: fast attack,
        // 2 Hz release (SLOPE in gain_control.cc).
        const float release = 2.0f / (n * 4000.0f);
        for (int i = 0; i < n; ++i) {
            const float x = std::max(fabsf(fin[i].l), fabsf(fin[i].r));
            meter_peak += (x - meter_peak) * (x > meter_peak ? 0.1f : release);
        }
        shared.input_peak.store(oscillator ? 0.0f : meter_peak, std::memory_order_relaxed);

        if (!oscillator)
            g2_clipper_process(&clipper, transition_blocks == 0, gain_target, in, fin, n);

        if (oscillator)
            synth->Render(seed, seed_input, freeze, beads::Synth::Resolution(beads_media),
                          density, p, m, fout, n);
        else
            processor->Process(seed, seed_input, freeze, density, p, m, fin, fout, n);

        shared.reserve.store(oscillator ? 1.0f : processor->overwrite_reserve(),
                             std::memory_order_relaxed);

        const bool silent = transition_blocks > 0;
        if (silent)
            --transition_blocks;
        for (int i = 0; i < n; ++i) {
            float l = fout[i].l, r = fout[i].r;
            CONSTRAIN(l, -1.0f, 1.0f);
            CONSTRAIN(r, -1.0f, 1.0f);
            out[0][i] = silent ? 0.0f : l;
            out[1][i] = silent ? 0.0f : r;
        }
    }

    float values[G2_PARAM_COUNT];
    g2_pot pots[G2_DENSITY + 1];
    float cv_lp[G2_CV_COUNT] = {};
    bool seed_delay[G2_SEED_DELAY] = {};
    int seed_delay_pos = 0;
    stmlib::GateFlags previous_seed = stmlib::GATE_FLAG_LOW;
    bool delay_mode = false;

    beads::Processor* processor;
    beads::Synth* synth;
    beads::Processor::Media beads_media = beads::Processor::MEDIA_DIGITAL;
    mb_arena dsp_arena;

    mb_arena io_arena;
    mb_resampler down[G2_RATE_COUNT];
    mb_resampler up[G2_RATE_COUNT];
    bool same_rate[G2_RATE_COUNT] = {};
    float* mid[2];
    int mid_cap = 0;
    float* host_tmp[2];
    float* in_clean[2] = { NULL, NULL };     // the host's input, cleaned (mb_safe.h)
    int in_clean_cap = 0;
    int host_tmp_cap = 0;
    mb_fifo in_fifo;
    mb_fifo out_fifo;

    int configured_media = -1;
    int configured_mode = -1;
    int rate_index = 2;
    int block_size = 12;
    int transition_blocks = 0;
    float meter_peak = 0.0f;
    g2_clipper clipper = {};
    int latency = 0;

public:
    g2_shared shared;

private:
    float input_gain = 1.0f;

    bool held[128] = {};
    bool seed_pulse = false;        // a note came since the last block
    bool seed_retrigger = false;    // ... while the gate was high
    bool seed_sent_high = false;    // MIDI's Seed gate in the last block
    int last_note = 60;
    bool has_note = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Granular2)
};

Plugin* createPlugin() { return new Granular2(); }

END_NAMESPACE_DISTRHO

g2_shared* g2_shared_of(void* plugin)
{
    return plugin ? &static_cast<DISTRHO::Granular2*>((DISTRHO::Plugin*)plugin)->shared : nullptr;
}

START_NAMESPACE_DISTRHO

END_NAMESPACE_DISTRHO
