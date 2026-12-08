// Granular 2 parameters, shared by the DSP and the panel.
//
// The order is the host's parameter order. Once a build is released,
// only append: hosts may store parameters by index.

#pragma once

#include <atomic>
#include <cmath>
#include <cstdio>

enum g2_param {
    G2_TIME,
    G2_SIZE,
    G2_SHAPE,
    G2_PITCH,
    G2_TIME_AMOUNT,
    G2_SIZE_AMOUNT,
    G2_SHAPE_AMOUNT,
    G2_PITCH_AMOUNT,
    G2_DENSITY,
    G2_FEEDBACK,
    G2_DRY_WET,
    G2_REVERB,
    G2_FREEZE,
    G2_SEED,
    G2_SEED_LOCK,
    G2_QUALITY,
    G2_MODE,
    G2_INPUT_GAIN,      // dB, before Beads (the hardware has a level control)
    G2_TIME_SYNC,       // Time steps through note values at the host tempo
    // Input jacks, in volts (-5..+5). 0 V exactly is "nothing patched",
    // which matters on the hardware: a patched Time/Size/Shape/Pitch
    // jack turns its attenurandomizer's right half from random walk into
    // CV depth, and a patched Seed jack makes Density a clock divider.
    G2_ASSIGN_CV,
    G2_TIME_CV,
    G2_SIZE_CV,
    G2_SHAPE_CV,
    G2_PITCH_CV,
    G2_DENSITY_CV,
    G2_FREEZE_GATE,
    G2_SEED_GATE,
    G2_ASSIGN,          // what the assignable CV drives: feedback, dry/wet, reverb
    // Plugin-only, added in 1.0.2, each switched under its jack and off
    // by default (usually the plugin sits after a synth whose notes are
    // not meant for it): MIDI notes transpose (granular mode) or set the
    // oscillator's pitch, and held notes are the Seed gate.
    G2_MIDI_PITCH,
    G2_MIDI_SEED,
    G2_PARAM_COUNT
};

static const float G2_CV_MIN = -5.0f;
static const float G2_CV_MAX = 5.0f;
// Gates read high above this.
static const float G2_GATE_THRESHOLD = 1.0f;

static inline bool g2_is_jack(int param)
{
    return param >= G2_ASSIGN_CV && param <= G2_SEED_GATE;
}

enum g2_mode { G2_MODE_GRANULAR, G2_MODE_OSCILLATOR };

// Input gain range, in dB.
static const float G2_INPUT_GAIN_MIN = -24.0f;
static const float G2_INPUT_GAIN_MAX = 12.0f;

// How far back the recording goes, by quality (index = the Quality
// parameter): Beads' delay line length over its rate (processor.h, with
// ENABLE_HARDWARE_24K): dirty tape 384000 at 24 kHz, clean tape 256000
// at 24 kHz (48 kHz run, 2x decimated), vintage 256000 at 32 kHz,
// digital 192000 at 48 kHz.
static const float g2_line_samples[4] = { 384000.0f, 256000.0f, 256000.0f, 192000.0f };
static const float g2_line_rate[4] = { 24000.0f, 24000.0f, 32000.0f, 48000.0f };
// delay_granular_player.h: start = time * (length - 2 * safety) + safety,
// safety = 257 samples.
static const float G2_TIME_SAFETY = 257.0f;

static inline float g2_time_seconds(int quality, float knob)
{
    quality &= 3;
    return (knob * (g2_line_samples[quality] - 2.0f * G2_TIME_SAFETY) + G2_TIME_SAFETY)
        / g2_line_rate[quality];
}

// The knob position for a start this many seconds back, or -1 if the
// recording is too short.
static inline float g2_time_knob(int quality, float seconds)
{
    quality &= 3;
    const float k = (seconds * g2_line_rate[quality] - G2_TIME_SAFETY)
        / (g2_line_samples[quality] - 2.0f * G2_TIME_SAFETY);
    return k < 0.0f || k > 1.0f ? -1.0f : k;
}

// Note values for Time Sync, shortest first. With sync on, the Time
// knob picks one of these (evenly spread over its travel) and the DSP
// turns it into a start point at the host's tempo.
struct g2_division { const char* name; float beats; };
static const g2_division g2_divisions[] = {
    { "1/32", 0.125f }, { "1/16", 0.25f }, { "1/8 triplet", 1.0f / 3.0f },
    { "1/16 dotted", 0.375f }, { "1/8", 0.5f }, { "1/4 triplet", 2.0f / 3.0f },
    { "1/8 dotted", 0.75f }, { "1/4", 1.0f }, { "1/2 triplet", 4.0f / 3.0f },
    { "1/4 dotted", 1.5f }, { "1/2", 2.0f }, { "1/2 dotted", 3.0f },
    { "1 bar", 4.0f }, { "2 bars", 8.0f }, { "4 bars", 16.0f },
};
static const int G2_DIVISION_COUNT = (int)(sizeof(g2_divisions) / sizeof(g2_divisions[0]));

static inline int g2_division_index(float knob)
{
    int i = (int)(knob * (G2_DIVISION_COUNT - 1) + 0.5f);
    return i < 0 ? 0 : (i >= G2_DIVISION_COUNT ? G2_DIVISION_COUNT - 1 : i);
}

static inline float g2_division_knob(int i)
{
    return (float)i / (G2_DIVISION_COUNT - 1);
}

// The Time knob position Beads gets for a synced division: as far back
// as the note value, or the whole recording if that is shorter.
static inline float g2_synced_time(int quality, float knob, float bpm)
{
    const float sec = g2_divisions[g2_division_index(knob)].beats * 60.0f / bpm;
    const float k = g2_time_knob(quality, sec);
    return k < 0.0f ? (sec > 0.1f ? 1.0f : 0.0f) : k;
}

// Time Sync in the delay mode: the host's tempo clocks the delay, as a
// clock patched into SEED does on the hardware. One pulse a whole note
// (halved while longer than Beads' 4 s clock limit), so Density's clock
// ratios (delay_controller.cc, kRatio) land on note values.
static inline float g2_delay_clock_beats(float bpm)
{
    float beats = 4.0f;
    while (beats > 0.25f && beats * 60.0f / bpm > 3.9f)
        beats *= 0.5f;
    return beats;
}

// Density in the clocked delay: the hardware's clock ratios
// (delay_controller.cc, kRatio, the louder of the two it crossfades).
static inline float g2_delay_ratio_at(float density)
{
    static const float k[22] = {
        1.0f / 16, 1.0f / 16, 1.0f / 8, 1.0f / 8, 1.0f / 4, 1.0f / 4, 1.0f / 2, 1.0f / 2, 1.0f, 1.0f,
        1.0f, 1.0f, 1.0f / 2, 1.0f / 3, 1.0f / 4, 1.0f / 6, 1.0f / 8, 1.0f / 10, 1.0f / 12,
        1.0f / 16, 1.0f / 16, 1.0f / 16,
    };
    density = density < 0.0f ? 0.0f : (density > 1.0f ? 1.0f : density);
    const float r = density * 20.0f;
    int i = (int)r;
    float f = (r - i - 0.5f) * (density < 0.5f ? 4.0f : 1.5f) + 0.5f;
    return k[f > 0.5f ? i + 1 : i];
}

// Its notches with Time Sync: each a point where only one ratio sounds
// (no crossfade), each ratio once a side, mirrored as on the hardware.
// Left of noon: 1/16 .. 1/2 of the clock; noon: the whole clock; right:
// 1/2, 1/3 .. 1/16 (with triplets).
static const int G2_DELAY_NOTCH_COUNT = 13;
static const float g2_delay_notches[G2_DELAY_NOTCH_COUNT] = {
    0.08f / 20, 2.08f / 20, 4.08f / 20, 6.08f / 20, 0.5f,
    12.08f / 20, 13.08f / 20, 14.08f / 20, 15.08f / 20,
    16.08f / 20, 17.08f / 20, 18.08f / 20, 19.08f / 20,
};
static inline int g2_delay_notch_index(float density)
{
    int best = 0;
    for (int i = 1; i < G2_DELAY_NOTCH_COUNT; ++i)
        if (fabsf(density - g2_delay_notches[i]) < fabsf(density - g2_delay_notches[best]))
            best = i;
    return best;
}

// Time in the delay mode multiplies the delay time by 1..16, crossfading
// two neighbours in between (delay_controller.cc). Its knob position for
// a whole multiple, and the multiple a position gives (0 when between two).
static inline float g2_delay_multiple_knob(int n)
{
    return (n - 1) / (15.0f * 1.005f);
}
static inline int g2_delay_multiple_at(float time)
{
    float m = 1.005f * time * 15.0f + 1.0f;
    m = m < 1.0f ? 1.0f : (m > 16.0f ? 16.0f : m);
    const int i = (int)m;
    const float f = 0.5f + 8.0f * (m - i - 0.5f);
    return f <= 0.0f ? i : (f >= 1.0f ? i + 1 : 0);
}

// The note value a number of beats is, e.g. "1/8 triplet", else the
// fraction of a bar, e.g. "5/16".
static inline const char* g2_note_name(float beats, char* buf, int size)
{
    static const char* kinds[3] = { "", " dotted", " triplet" };
    static const float scale[3] = { 1.0f, 1.5f, 2.0f / 3.0f };
    for (int n = 1; n <= 64; n *= 2)
        for (int k = 0; k < 3; ++k)
            if (fabsf(beats - 4.0f / n * scale[k]) < 0.001f) {
                if (n == 1)
                    snprintf(buf, size, k == 0 ? "1 bar" : (k == 1 ? "1.5 bars" : "2/3 bar"));
                else
                    snprintf(buf, size, "1/%d%s", n, kinds[k]);
                return buf;
            }
    for (int n = 4; n <= 64; n *= 2)
        if (fabsf(beats - 4.0f / n * 0.8f) < 0.001f) {
            snprintf(buf, size, "1/%d quintuplet", n);
            return buf;
        }
    const float bars = beats / 4.0f;
    for (int d = 1; d <= 192; ++d) {
        const float num = bars * d;
        if (fabsf(num - roundf(num)) < 0.002f) {
            if (d == 1)
                snprintf(buf, size, "%d bars", (int)roundf(num));
            else
                snprintf(buf, size, "%d/%d", (int)roundf(num), d);
            return buf;
        }
    }
    snprintf(buf, size, "%.2f beats", beats);
    return buf;
}

// Size above this is the delay mode (processor.cc).
static const float G2_SIZE_DELAY = 0.99f;   // leaving it: below 0.98

// What the DSP shares with the panel (DPF direct access). Written by the
// audio thread, read by the panel; plain atomics, no locks.
struct g2_shared {
    std::atomic<float> bpm { 0.0f };    // host tempo, 0 if unknown
    std::atomic<float> input_peak { 0.0f };  // input level after the gain, as the VU LED's peak
    std::atomic<float> reserve { 1.0f };     // Beads' overwrite reserve (quality LED brightness)
};

// The shared block of a plugin instance (from getPluginInstancePointer).
g2_shared* g2_shared_of(void* plugin);
