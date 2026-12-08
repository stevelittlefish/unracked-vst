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

#include "clouds/dsp/mu_law.h"
#include "extra/Base64.hpp"

#include "mb_arena.h"
#include "mb_fifo.h"
#include "mb_resample.h"
#include "mb_safe.h"
#include "mb_audio_file.h"

#include "granular1_params.h"

#include <math.h>
#include <stdio.h>
#include <atomic>
#include <chrono>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

START_NAMESPACE_DISTRHO

// Clouds' rate and block size (clouds.cc: codec at 32 kHz, 32 frames).
static const float G1_RATE = 32000.0f;
static const int G1_BLOCK = 32;

// Clouds' memory (clouds.cc): a large block in main RAM and a small one
// in the core-coupled RAM.
static const size_t G1_LARGE_MEM = 118784;
static const size_t G1_SMALL_MEM = 65536 - 128;

// ---------------------------------------------------------------------------
// The recording buffer, as Clouds lays it out for each quality
// (granular_processor.cc Prepare): stereo uses the small block for each
// channel, mono the large one; 16-bit at 32 kHz, or 8-bit mu-law at
// 16 kHz in the low-fidelity qualities; each channel ends with a copy
// of its first samples for interpolation (audio_buffer.h).

static const int G1_TAIL = 8;       // kInterpolationTail

static int g1_q_channels(int q) { return q & 1 ? 1 : 2; }
static bool g1_q_lofi(int q) { return (q & 2) != 0; }
static int g1_q_rate(int q) { return g1_q_lofi(q) ? 16000 : 32000; }
static int g1_q_bytes(int q) { return g1_q_channels(q) == 1 ? (int)G1_LARGE_MEM : (int)G1_SMALL_MEM; }
// Samples per channel the buffer holds (AudioBuffer::size()).
static int g1_q_len(int q) { return (g1_q_lofi(q) ? g1_q_bytes(q) : g1_q_bytes(q) / 2) - G1_TAIL; }
// A buffer image as LoadPersistentData reads it: the state block, then
// one block per channel, each a tag and a size in bytes before the data.
static int g1_q_words(int q)
{
    return 2 + (int)sizeof(clouds::PersistentState) / 4 + g1_q_channels(q) * (2 + g1_q_bytes(q) / 4);
}

static_assert(sizeof(clouds::PersistentState) == 12, "PersistentState layout");
static_assert(G1_SMALL_MEM % 4 == 0 && G1_LARGE_MEM % 4 == 0, "buffer sizes");

// Images are built off the audio thread into one of three slots: the
// one the audio thread uses, one waiting for it, and one being written.
static const int G1_SLOTS = 3;
// The largest decoded buffer: 8-bit stereo, 65400 frames of two.
static const int G1_SNAP_SAMPLES = 2 * (int)G1_SMALL_MEM;
// After a load, the buffer stays frozen this many blocks (1 s) while
// the panel's Freeze reaches the host and comes back.
static const int G1_HOLD_BLOCKS = 1000;

// Audio to load: planar, mono files with data[1] == data[0].
struct g1_audio {
    int channels;
    int rate;
    int frames;
    const float* data[2];
};

// The buffer's contents, oldest first: interleaved 16-bit.
struct g1_snap {
    int quality;
    int channels;
    int len;
    int rate;
    int16_t* data;
};

// State format: "G1BF", version, quality, frames, then the snapshot's
// samples as 16-bit little-endian.
static const uint32_t G1_STATE_MAGIC = stmlib::FourCC<'G', '1', 'B', 'F'>::value;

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
        : Plugin(G1_PARAM_COUNT, 0, 1)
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
        large = MB_ARENA_NEW(&dsp_arena, uint8_t, G1_LARGE_MEM);
        small = MB_ARENA_NEW(&dsp_arena, uint8_t, G1_SMALL_MEM);
        processor->Init(large, G1_LARGE_MEM, small, G1_SMALL_MEM);
        processor->set_silence(false);
        configure_if_changed();

        mb_arena_init(&io_arena, 0);

        // Buffer images and snapshots (loading and saving the buffer).
        image_words = 0;
        for (int q = 0; q < 4; ++q)
            image_words = std::max(image_words, g1_q_words(q));
        mb_arena_init(&buffer_arena, sizeof(uint32_t) * (size_t)(G1_SLOTS * 4 * image_words)
                      + G1_SNAP_SAMPLES * 3 + 64 * (G1_SLOTS * 4 + 4));
        for (int i = 0; i < G1_SLOTS; ++i)
            for (int q = 0; q < 4; ++q)
                images[i][q] = MB_ARENA_NEW(&buffer_arena, uint32_t, image_words);
        raw_snap = MB_ARENA_NEW(&buffer_arena, uint8_t, G1_SNAP_SAMPLES);
        snap.data = MB_ARENA_NEW(&buffer_arena, int16_t, G1_SNAP_SAMPLES);
        buffer_ready = snap.data != NULL;
    }

    ~Granular1() override
    {
        processor->~GranularProcessor();
        mb_arena_free(&dsp_arena);
        mb_arena_free(&io_arena);
        mb_arena_free(&buffer_arena);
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
        case G1_MIDI_PITCH:
            p.name = "MIDI Pitch"; p.symbol = "midi_pitch";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case G1_MIDI_TRIGGER:
            p.name = "MIDI Trigger"; p.symbol = "midi_trigger";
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
        case G1_DRY_WET_CV:   jack(p, "Dry/Wet CV", "dry_wet_cv");     break;
        case G1_SPREAD_CV:    jack(p, "Spread CV", "spread_cv");       break;
        case G1_FEEDBACK_CV:  jack(p, "Feedback CV", "feedback_cv");   break;
        case G1_REVERB_CV:    jack(p, "Reverb CV", "reverb_cv");       break;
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

    // The recording buffer, saved with the project while frozen (a live
    // buffer changes every moment: there is nothing worth keeping).
    void initState(uint32_t, State& state) override
    {
        state.key = "buffer";
        state.label = "Recording buffer";
        state.defaultValue = "";
        state.hints = kStateIsOnlyForDSP | kStateIsBase64Blob;
    }

    String getState(const char* key) const override
    {
        if (strcmp(key, "buffer") != 0)
            return String();
        return const_cast<Granular1*>(this)->buffer_state();
    }

    void setState(const char* key, const char* value) override
    {
        if (strcmp(key, "buffer") == 0)
            restore_buffer(value);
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
        const int max_mid = (int)(host_block * G1_RATE / host_rate) + 64;
        const int max_host = host_block + 64;
        in_clean_cap = max_host;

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
            in_clean[c] = MB_ARENA_NEW(&io_arena, float, max_host);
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
        take_pending_load();
        if (configure_if_changed() && sample_valid && freeze_now())
            load_active();      // the quality changed: the sample in the new format
        if (snap_request.load(std::memory_order_acquire) == 1)
            copy_snapshot();

        // A cleaned copy: a NaN from the host would stay in the DSP's
        // filters for good. (The host never sends more than its block.)
        const uint32_t n_in = std::min(frames, (uint32_t)in_clean_cap);
        for (int c = 0; c < 2; ++c)
            for (uint32_t i = 0; i < n_in; ++i)
                in_clean[c][i] = mb_clean(inputs[c][i]);
        float* in_ptrs[2] = { in_clean[0], in_clean[1] };
        if (!same_rate) {
            int n = mb_resampler_process(&down, (const float* const*)in_ptrs,
                                         (int)n_in, mid, mid_cap);
            mb_fifo_push(&in_fifo, mid, n);
        } else {
            mb_fifo_push(&in_fifo, in_ptrs, (int)n_in);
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

        publish_buffer();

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
    // MIDI is the trigger and V/oct inputs, each with its own switch: a
    // note fires a grain (or restarts the loop) with MIDI Trigger, and
    // sets the pitch relative to C4 with MIDI Pitch, held after release
    // as a CV would be.
    void read_midi(const MidiEvent* midi, uint32_t count)
    {
        const bool pitch = values[G1_MIDI_PITCH] > 0.5f;
        const bool trig = values[G1_MIDI_TRIGGER] > 0.5f;
        if (!pitch)
            note = 0.0f;
        for (uint32_t i = 0; i < count; ++i) {
            if (midi[i].size < 3)
                continue;
            const uint8_t status = midi[i].data[0] & 0xF0;
            if (status == 0x90 && midi[i].data[2] > 0) {
                if (pitch)
                    note = (float)midi[i].data[1] - 60.0f;
                if (trig)
                    trigger = true;
            }
        }
    }

    // Returns true if the mode or quality changed (which may have
    // cleared the buffer).
    bool configure_if_changed()
    {
        const int mode = (int)values[G1_MODE] & 3;
        const int quality = (int)values[G1_QUALITY] & 3;
        if (mode == configured_mode && quality == configured_quality)
            return false;
        buffer_gen.fetch_add(1, std::memory_order_acq_rel);
        processor->set_playback_mode(clouds::PlaybackMode(mode));
        processor->set_quality(quality);
        // The hardware does this in its main loop; Process outputs
        // silence until it has.
        processor->Prepare();
        configured_mode = mode;
        configured_quality = quality;
        buffer_gen.fetch_add(1, std::memory_order_acq_rel);
        return true;
    }

    bool freeze_now() const
    {
        return values[G1_FREEZE] > 0.5f || values[G1_FREEZE_GATE] > G1_GATE_THRESHOLD
            || hold_freeze > 0;
    }

    // -----------------------------------------------------------------------
    // Loading and saving the buffer: the audio thread's side. No locks:
    // a slot is handed over through `pending`, and `active` (stored
    // before `pending` is cleared) keeps the loader off the slot in use.

    void take_pending_load()
    {
        if (clear_request.exchange(false, std::memory_order_acq_rel))
            sample_valid = false;
        int p = pending.load(std::memory_order_acquire);
        if (p < 0)
            return;
        active.store(p, std::memory_order_release);
        pending.compare_exchange_strong(p, -1, std::memory_order_acq_rel);
        sample_valid = true;
        hold_freeze = G1_HOLD_BLOCKS;
        load_active();
    }

    void load_active()
    {
        const int a = active.load(std::memory_order_acquire);
        if (a < 0 || configured_mode == G1_MODE_SPECTRAL)
            return;
        buffer_gen.fetch_add(1, std::memory_order_acq_rel);
        processor->LoadPersistentData(images[a][configured_quality]);
        buffer_gen.fetch_add(1, std::memory_order_acq_rel);
    }

    // The buffer's write head, for snapshots taken off the audio thread.
    int current_head()
    {
        processor->PreparePersistentData();
        clouds::PersistentBlock b[4];
        size_t n = 0;
        processor->GetPersistentData(b, &n);
        return ((const clouds::PersistentState*)b[0].data)->write_head[0];
    }

    void copy_snapshot()
    {
        const int q = configured_quality;
        snap_quality = q;
        snap_spectral = configured_mode == G1_MODE_SPECTRAL;
        if (!snap_spectral) {
            snap_head = current_head();
            const int bytes = g1_q_bytes(q);
            memcpy(raw_snap, large, (size_t)bytes);
            if (g1_q_channels(q) == 2)
                memcpy(raw_snap + bytes, small, (size_t)bytes);
        }
        snap_request.store(2, std::memory_order_release);
    }

    void publish_buffer()
    {
        pub_mode.store(configured_mode, std::memory_order_relaxed);
        pub_quality.store(configured_quality, std::memory_order_relaxed);
        pub_frozen.store(last_freeze, std::memory_order_relaxed);
        if (configured_mode != G1_MODE_SPECTRAL)
            pub_head.store(current_head(), std::memory_order_release);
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
            // Each setting's own jack, smoothed as the Blend jack.
            own_cv[i] += 0.2f * (values[G1_DRY_WET_CV + i] * 0.2f - own_cv[i]);
        }

        clouds::Parameters* p = processor->mutable_parameters();
        p->position = clamp01(smoothed[G1_POSITION]);
        p->size = clamp01(smoothed[G1_SIZE] + size_cv);
        p->density = clamp01(smoothed[G1_DENSITY]);
        p->texture = clamp01(smoothed[G1_TEXTURE] + texture_cv);
        float dry_wet = (smoothed[G1_DRY_WET] + blend_mod[0] + own_cv[0]) * 1.05f - 0.025f;
        // Just under 1: at exactly 1 Clouds reads one past the end of
        // its crossfade tables (granular_processor.cc).
        CONSTRAIN(dry_wet, 0.0f, 0.99999f);
        p->dry_wet = dry_wet;
        p->stereo_spread = clamp01(smoothed[G1_SPREAD] + blend_mod[1] + own_cv[1]);
        p->feedback = clamp01(smoothed[G1_FEEDBACK] + blend_mod[2] + own_cv[2]);
        p->reverb = clamp01(smoothed[G1_REVERB] + blend_mod[3] + own_cv[3]);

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
        if (hold_freeze > 0 && (values[G1_FREEZE] > 0.5f || --hold_freeze == 0))
            hold_freeze = 0;
        p->freeze = freeze_now();
        // Recording again: the buffer no longer holds the loaded sample.
        if (!p->freeze)
            sample_valid = false;
        last_freeze = p->freeze;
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

public:
    // -----------------------------------------------------------------------
    // Loading and saving the buffer: the other threads' side (panel,
    // host state). Serialized by load_mutex; never on the audio thread.

    bool load_file(const char* path, char* err, int err_len)
    {
        if (!buffer_ready) {
            snprintf(err, (size_t)err_len, "Out of memory");
            return false;
        }
        // Enough for the longest buffer (8-bit mono, 7.4 s), with room.
        const int rate = mb_audio_rate(path);
        mb_audio w;
        if (!mb_audio_read(path, (int)((rate > 0 ? rate : 48000) * 7.5) + 4096, &w, err, err_len))
            return false;
        g1_audio a = { w.channels > 1 ? 2 : 1, w.rate, w.frames, { w.data[0], w.data[1] } };
        bool ok;
        {
            std::lock_guard<std::mutex> lock(load_mutex);
            ok = queue_load(&a, err, err_len);
            if (ok)
                last_state = String();
        }
        mb_audio_free(&w);
        return ok;
    }

    bool save_file(const char* path, char* err, int err_len)
    {
        if (!buffer_ready) {
            snprintf(err, (size_t)err_len, "Out of memory");
            return false;
        }
        std::lock_guard<std::mutex> lock(load_mutex);
        if (!take_snapshot(false, err, err_len))
            return false;
        return mb_wav_write16(path, snap.data, snap.channels, snap.len, snap.rate, err, err_len);
    }

private:
    String buffer_state()
    {
        if (!buffer_ready)
            return String();
        std::lock_guard<std::mutex> lock(load_mutex);
        // A restored buffer the audio thread hasn't taken yet.
        if (pending.load(std::memory_order_acquire) >= 0 && last_state.length() > 0)
            return last_state;
        if (!pub_frozen.load(std::memory_order_relaxed))
            return String();
        char err[64];
        if (!take_snapshot(true, err, sizeof(err)))
            return String();
        const size_t n = (size_t)snap.len * snap.channels;
        std::vector<uint8_t> bytes(16 + n * 2);
        put32(&bytes[0], G1_STATE_MAGIC);
        put32(&bytes[4], 1);
        put32(&bytes[8], (uint32_t)snap.quality);
        put32(&bytes[12], (uint32_t)snap.len);
        for (size_t i = 0; i < n; ++i) {
            bytes[16 + 2 * i] = (uint8_t)snap.data[i];
            bytes[17 + 2 * i] = (uint8_t)((uint16_t)snap.data[i] >> 8);
        }
        return String::asBase64(bytes.data(), bytes.size());
    }

    void restore_buffer(const char* value)
    {
        if (!buffer_ready)
            return;
        std::lock_guard<std::mutex> lock(load_mutex);
        if (!value || !*value) {
            // No buffer saved: forget any loaded sample.
            last_state = String();
            clear_request.store(true, std::memory_order_release);
            return;
        }
        const std::vector<uint8_t> bytes = d_getChunkFromBase64String(value);
        if (bytes.size() < 16 || get32(&bytes[0]) != G1_STATE_MAGIC || get32(&bytes[4]) != 1)
            return;
        const int q = (int)get32(&bytes[8]) & 3;
        const int len = (int)get32(&bytes[12]);
        const int ch = g1_q_channels(q);
        if (len <= 0 || len > g1_q_len(q) || bytes.size() < 16 + (size_t)len * ch * 2)
            return;
        std::vector<float> l((size_t)len), r((size_t)len);
        for (int i = 0; i < len; ++i) {
            for (int c = 0; c < ch; ++c) {
                const size_t k = 16 + 2 * ((size_t)i * ch + c);
                const int16_t v = (int16_t)(bytes[k] | (bytes[k + 1] << 8));
                (c ? r : l)[(size_t)i] = v / 32768.0f;
            }
        }
        g1_audio a = { ch, g1_q_rate(q), len, { l.data(), ch == 2 ? r.data() : l.data() } };
        char err[64];
        if (queue_load(&a, err, sizeof(err)))
            last_state = String(value);
    }

    // Builds the sample's image for every quality into a free slot and
    // hands it to the audio thread. Caller holds load_mutex.
    bool queue_load(const g1_audio* a, char* err, int err_len)
    {
        const int p = pending.load(std::memory_order_acquire);
        const int act = active.load(std::memory_order_acquire);
        int slot = 0;
        while (slot == p || slot == act)
            ++slot;

        // At each of the buffer's rates: the audio itself if it is
        // already there (so a saved buffer reloads exactly), else
        // resampled; then each quality at that rate takes what it holds.
        for (int lofi = 0; lofi < 2; ++lofi) {
            const int rate = lofi ? 16000 : 32000;
            const int need = g1_q_len(lofi ? 3 : 1);    // the mono buffer is the longer
            std::vector<float> tmp[2];
            const float* d[2] = { a->data[0], a->data[1] };
            int n = std::min(a->frames, need);
            if (a->rate != rate) {
                n = resample(a, rate, need, tmp);
                if (n < 0) {
                    snprintf(err, (size_t)err_len, "Out of memory");
                    return false;
                }
                d[0] = tmp[0].data();
                d[1] = a->channels > 1 ? tmp[1].data() : tmp[0].data();
            }
            for (int q = 0; q < 4; ++q)
                if (g1_q_lofi(q) == (lofi != 0))
                    write_image(images[slot][q], q, d, a->channels, n);
        }
        pending.store(slot, std::memory_order_release);
        return true;
    }

    // The start of the audio at another rate, up to need frames.
    // Returns the frame count, or -1.
    static int resample(const g1_audio* a, int rate, int need, std::vector<float> out[2])
    {
        const int chunk = 4096;
        mb_arena arena;
        if (!mb_arena_init(&arena, 8 << 20))
            return -1;
        mb_resampler r;
        if (!mb_resampler_init(&r, &arena, a->rate, rate, chunk)) {
            mb_arena_free(&arena);
            return -1;
        }
        const double ratio = (double)rate / a->rate;
        const int lat = (int)lrint(mb_resampler_latency(&r));
        const int cap = need + lat + (int)(chunk * ratio) + 64;
        out[0].assign((size_t)cap, 0.0f);
        out[1].assign((size_t)cap, 0.0f);
        std::vector<float> zeros((size_t)chunk, 0.0f);
        int produced = 0, pos = 0, zeros_fed = 0;
        const int zeros_needed = (int)((lat + 8) / ratio) + chunk;
        while (produced < need + lat) {
            const float* in[2];
            int n;
            if (pos < a->frames) {
                n = std::min(chunk, a->frames - pos);
                in[0] = a->data[0] + pos;
                in[1] = a->data[1] + pos;
                pos += n;
            } else if (zeros_fed < zeros_needed) {
                n = chunk;
                in[0] = in[1] = zeros.data();
                zeros_fed += n;
            } else {
                break;
            }
            float* o[2] = { out[0].data() + produced, out[1].data() + produced };
            produced += mb_resampler_process(&r, in, n, o, cap - produced);
        }
        mb_arena_free(&arena);
        const int valid = std::min(std::min(need, produced - lat), (int)(a->frames * ratio));
        for (int c = 0; c < 2; ++c)
            out[c].erase(out[c].begin(), out[c].begin() + lat);
        return std::max(0, valid);
    }

    // One quality's image: the audio from the buffer's start, silence
    // after it, the write head just past it.
    static void write_image(uint32_t* w, int q, const float* const d[2], int in_ch, int n)
    {
        const int ch = g1_q_channels(q), len = g1_q_len(q), bytes = g1_q_bytes(q);
        const bool lofi = g1_q_lofi(q);
        n = std::min(n, len);
        *w++ = stmlib::FourCC<'s', 't', 'a', 't'>::value;
        *w++ = sizeof(clouds::PersistentState);
        clouds::PersistentState st;
        memset(&st, 0, sizeof(st));
        st.write_head[0] = st.write_head[1] = n % len;
        st.quality = (uint8_t)q;
        st.spectral = 0;
        memcpy(w, &st, sizeof(st));
        w += sizeof(st) / 4;
        for (int c = 0; c < ch; ++c) {
            *w++ = stmlib::FourCC<'b', 'u', 'f', 'f'>::value;
            *w++ = (uint32_t)bytes;
            uint8_t* b8 = (uint8_t*)w;
            int16_t* b16 = (int16_t*)w;
            for (int i = 0; i < len + G1_TAIL; ++i) {
                const int k = i < len ? i : i - len;
                float x = 0.0f;
                if (k < n)
                    x = ch == 1 && in_ch == 2 ? 0.5f * (d[0][k] + d[1][k]) : d[ch == 1 ? 0 : c][k];
                float v = x * 32768.0f;
                CONSTRAIN(v, -32768.0f, 32767.0f);
                const int16_t s16 = (int16_t)lrintf(v);
                if (lofi)
                    b8[i] = clouds::Lin2MuLaw(s16);
                else
                    b16[i] = s16;
            }
            w += bytes / 4;
        }
    }

    // The buffer, oldest first, into snap. Frozen, the buffer is still,
    // so it is read in place (checking no load or reset ran meanwhile);
    // otherwise the audio thread copies it between blocks, or, if it
    // isn't running, it is read in place. Caller holds load_mutex.
    bool take_snapshot(bool frozen_only, char* err, int err_len)
    {
        if (pub_mode.load(std::memory_order_relaxed) == G1_MODE_SPECTRAL) {
            snprintf(err, (size_t)err_len, "The spectral mode's buffer can't be saved");
            return false;
        }
        if (!frozen_only && !pub_frozen.load(std::memory_order_relaxed)) {
            snap_request.store(1, std::memory_order_release);
            for (int i = 0; i < 100 && snap_request.load(std::memory_order_acquire) != 2; ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            int expected = 1;
            if (!snap_request.compare_exchange_strong(expected, 0, std::memory_order_acq_rel)) {
                // The audio thread made a copy.
                snap_request.store(0, std::memory_order_release);
                if (snap_spectral) {
                    snprintf(err, (size_t)err_len, "The spectral mode's buffer can't be saved");
                    return false;
                }
                const int bytes = g1_q_bytes(snap_quality);
                const uint8_t* ch[2] = { raw_snap, raw_snap + bytes };
                decode(snap_quality, snap_head, ch);
                return true;
            }
        }
        for (int attempt = 0; attempt < 20; ++attempt) {
            const unsigned g = buffer_gen.load(std::memory_order_acquire);
            if (g & 1) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            const uint8_t* ch[2] = { large, small };
            decode(pub_quality.load(std::memory_order_relaxed),
                   pub_head.load(std::memory_order_acquire), ch);
            if (buffer_gen.load(std::memory_order_acquire) == g)
                return true;
        }
        snprintf(err, (size_t)err_len, "The buffer is busy; try again");
        return false;
    }

    void decode(int q, int head, const uint8_t* const ch_buf[2])
    {
        const int ch = g1_q_channels(q), len = g1_q_len(q);
        snap.quality = q;
        snap.channels = ch;
        snap.len = len;
        snap.rate = g1_q_rate(q);
        if (head < 0 || head >= len)
            head = 0;
        for (int i = 0; i < len; ++i) {
            int k = head + i;
            if (k >= len)
                k -= len;
            for (int c = 0; c < ch; ++c)
                snap.data[i * ch + c] = g1_q_lofi(q)
                    ? clouds::MuLaw2Lin(ch_buf[c][k])
                    : ((const int16_t*)ch_buf[c])[k];
        }
    }

    static void put32(uint8_t* p, uint32_t v)
    {
        p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
    }

    static uint32_t get32(const uint8_t* p)
    {
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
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
    uint8_t* large = NULL;      // Clouds' two memory blocks
    uint8_t* small = NULL;
    int configured_mode = -1;
    int configured_quality = -1;

    mb_arena io_arena;
    mb_resampler down;
    mb_resampler up;
    bool same_rate = false;
    float* mid[2];
    int mid_cap = 0;
    float* host_tmp[2];
    float* in_clean[2] = { NULL, NULL };     // the host's input, cleaned (mb_safe.h)
    int in_clean_cap = 0;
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
    float own_cv[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    // Loading and saving the buffer.
    mb_arena buffer_arena;
    int image_words = 0;
    uint32_t* images[G1_SLOTS][4];
    std::atomic<int> pending { -1 };    // slot waiting for the audio thread
    std::atomic<int> active { -1 };     // slot the audio thread loads from
    std::atomic<bool> clear_request { false };
    bool sample_valid = false;          // the buffer holds the active slot's sample
    int hold_freeze = 0;
    bool last_freeze = false;
    // Odd while the audio thread rewrites the buffer (load, reset).
    std::atomic<unsigned> buffer_gen { 0 };
    std::atomic<int> pub_mode { 0 };
    std::atomic<int> pub_quality { 0 };
    std::atomic<int> pub_head { 0 };
    std::atomic<bool> pub_frozen { false };
    // 0 idle, 1 asked, 2 copied (audio thread).
    std::atomic<int> snap_request { 0 };
    uint8_t* raw_snap = NULL;
    int snap_quality = 0;
    int snap_head = 0;
    bool snap_spectral = false;
    g1_snap snap = {};
    bool buffer_ready = false;          // its memory was allocated
    std::mutex load_mutex;
    String last_state;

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

bool g1_load_file(void* plugin, const char* path, char* err, int err_len)
{
    if (!plugin) {
        snprintf(err, (size_t)err_len, "No plugin");
        return false;
    }
    return static_cast<DISTRHO::Granular1*>((DISTRHO::Plugin*)plugin)->load_file(path, err, err_len);
}

bool g1_save_file(void* plugin, const char* path, char* err, int err_len)
{
    if (!plugin) {
        snprintf(err, (size_t)err_len, "No plugin");
        return false;
    }
    return static_cast<DISTRHO::Granular1*>((DISTRHO::Plugin*)plugin)->save_file(path, err, err_len);
}
