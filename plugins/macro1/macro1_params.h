// Macro 1 parameters, shared by the DSP and the panel.
//
// The order is the host's parameter order. Once a build is released,
// only append: hosts may store parameters by index.

#pragma once

#include <atomic>

enum m1_param {
    M1_SHAPE,           // 0..46, as the hardware's MacroOscillatorShape
    // Knobs
    M1_FINE,
    M1_COARSE,
    M1_FM_AMOUNT,       // attenuverter on the FM jack
    M1_TIMBRE,
    M1_MODULATION,      // attenuverter on the Timbre jack
    M1_COLOR,
    // The hardware's menu settings (settings.cc), as plain parameters.
    M1_META,            // META: the FM jack picks the shape
    M1_BITS,            // BITS: 0..6, 2 to 16 bits
    M1_RATE,            // RATE: 0..6, 4 to 96 kHz
    M1_TRIG_SOURCE,     // TSRC: 0 external, 1 auto (a pitch change triggers)
    M1_TRIG_DELAY,      // TDLY: 0..6
    M1_AD_ATTACK,       // the internal AD envelope, 0..15
    M1_AD_DECAY,
    M1_AD_FM,           // envelope amounts, 0..15
    M1_AD_TIMBRE,
    M1_AD_COLOR,
    M1_AD_VCA,          // the envelope is a VCA on the output
    M1_OCTAVE,          // OCTV: 0..4, -2..+2 octaves
    M1_QUANTIZER,       // QNTZ: 0..48, see m1_scale_names
    M1_ROOT,            // ROOT: 0..11, C..B
    M1_FLATTEN,         // FLAT: detunes the high notes, as a badly trimmed VCO
    M1_DRIFT,           // DRFT: 0..4
    M1_SIGNATURE,       // SIGN: 0..4, waveform impurities
    // Plugin-only.
    M1_VOICES,          // 1..M1_MAX_VOICES
    M1_MIDI_TRIGGER,    // MIDI notes fire the trigger input
    M1_MIDI_GATE,       // a note held opens a VCA, at its velocity
    M1_VOLUME,          // where the OUT jack is: gain = v^2
    // Input jacks, in volts (-5..+5). 0 V exactly is "nothing patched".
    M1_TRIG_CV,
    M1_VOCT_CV,
    M1_FM_CV,
    M1_TIMBRE_CV,
    M1_COLOR_CV,
    M1_DISPLAY_STYLE,   // hidden: the panel's display (m1_display_style)
    // Plugin-only, added in 1.0.2.
    M1_MIDI_PITCH,      // MIDI notes and pitch bend set the pitch (V/Oct)
    M1_PARAM_COUNT
};

static const float M1_CV_MIN = -5.0f;
static const float M1_CV_MAX = 5.0f;
// The trigger input reads high above this, low again below a third of it.
static const float M1_GATE_THRESHOLD = 1.0f;

// The display: the module's 14-segment characters (default), or plain
// text in a font. Chosen with the settings cog.
enum m1_display_style { M1_DISPLAY_SEGMENTS, M1_DISPLAY_TEXT };

static inline bool m1_is_jack(int param)
{
    return param >= M1_TRIG_CV && param <= M1_COLOR_CV;
}

static const int M1_SHAPE_COUNT = 47;
static const int M1_MAX_VOICES = 8;

// The shapes as the module's display spells them (settings.cc
// algo_values), with its own glyphs (0x80 and up) for waveforms: used
// by the segment display, whose character table has them.
static const char* const m1_shape_segments[] = {
    "CSAW", "^\x88\x8D_", "\x88\x8A\x8C\x8D", "FOLD", "\x8E\x8E\x8E\x8E",
    "SUB\x8C", "SUB\x88", "SYN\x8C", "SYN\x88", "\x88\x88x3", "\x8C_x3",
    "/\\x3", "SIx3", "RING", "\x88\x89\x88\x89", "\x88\x88\x8E\x8E", "TOY*",
    "ZLPF", "ZPKF", "ZBPF", "ZHPF", "VOSM", "VOWL", "VFOF", "HARM", "FM  ",
    "FBFM", "WTFM", "PLUK", "BOWD", "BLOW", "FLUT", "BELL", "DRUM", "KICK",
    "CYMB", "SNAR", "WTBL", "WMAP", "WLIN", "WTx4", "NOIS", "TWNQ", "CLKN",
    "CLOU", "PRTC", "QPSK",
};

// The shapes, by index: the display's four letters (spelt in plain
// ASCII where the module uses its own waveform glyphs) and a name.
static const char* const m1_shape_short[M1_SHAPE_COUNT] = {
    "CSAW", "MRPH", "S/SQ", "FOLD", "BUZZ", "SUBQ", "SUBS", "SYNQ",
    "SYNS", "SAW3", "SQR3", "TRI3", "SIN3", "RING", "SWRM", "COMB",
    "TOY*", "ZLPF", "ZPKF", "ZBPF", "ZHPF", "VOSM", "VOWL", "VFOF",
    "HARM", "FM",   "FBFM", "WTFM", "PLUK", "BOWD", "BLOW", "FLUT",
    "BELL", "DRUM", "KICK", "CYMB", "SNAR", "WTBL", "WMAP", "WLIN",
    "WTX4", "NOIS", "TWNQ", "CLKN", "CLOU", "PRTC", "QPSK",
};

static const char* const m1_shape_names[M1_SHAPE_COUNT] = {
    "CS-80 sawtooth",
    "Morphing triangle, saw, square",
    "Saw and square",
    "Wavefolded sine and triangle",
    "Buzz (comb of cosines)",
    "Square with sub-oscillator",
    "Saw with sub-oscillator",
    "Hard-synced squares",
    "Hard-synced saws",
    "Three saws",
    "Three squares",
    "Three triangles",
    "Three sines",
    "Ring-modulated sines",
    "Saw swarm",
    "Saw through a comb filter",
    "Toy: circuit-bent sound",
    "Digital filter, low-pass",
    "Digital filter, peaking",
    "Digital filter, band-pass",
    "Digital filter, high-pass",
    "VOSIM formants",
    "Vowels (speech)",
    "Vowels (FOF)",
    "Harmonics (additive)",
    "Two-operator FM",
    "FM with feedback",
    "Chaotic feedback FM",
    "Plucked string",
    "Bowed string",
    "Blown reed",
    "Flute",
    "Struck bell",
    "Struck drum",
    "Kick (808 style)",
    "Cymbal",
    "Snare",
    "Wavetables",
    "Wave map (2D wavetable)",
    "Wave line (wavetable scanning)",
    "Paraphonic wavetables (chords)",
    "Filtered noise",
    "Twin peaks noise (two resonances)",
    "Clocked noise",
    "Granular cloud",
    "Particle noise",
    "Digital modulation (QPSK)",
};

// What Timbre and Color do, by shape (from the manual's descriptions).
struct m1_shape_help { const char* timbre; const char* color; };
// From the manual (firmware 1.8); the two sub-oscillator shapes, added
// in 1.9, from macro_oscillator.cc.
static const m1_shape_help m1_help[M1_SHAPE_COUNT] = {
    { "notch width", "notch depth and polarity" },
    { "triangle, saw, square, pulse", "filter and waveshaper" },
    { "dephasing or pulse width", "saw to square" },
    { "wavefolding amount", "sine to triangle" },
    { "sine to comb of harmonics", "detuning of a second comb" },
    { "pulse width", "sub level (left: 2 octaves down; right: 1)" },
    { "saw shape", "sub level (left: 2 octaves down; right: 1)" },
    { "interval of the synced oscillator", "balance of the two" },
    { "interval of the synced oscillator", "balance of the two" },
    { "interval of the second", "interval of the third" },
    { "interval of the second", "interval of the third" },
    { "interval of the second", "interval of the third" },
    { "interval of the second", "interval of the third" },
    { "frequency of the second", "frequency of the third" },
    { "detune", "high-pass filter" },
    { "comb delay (transposition)", "comb feedback (none at noon; right +, left -)" },
    { "clock rate", "data line glitches" },
    { "cutoff", "saw to square to triangle" },
    { "cutoff", "saw to square to triangle" },
    { "cutoff", "saw to square to triangle" },
    { "cutoff", "saw to square to triangle" },
    { "formant 1", "formant 2" },
    { "vowel (a, e, i, o, u)", "formant shift" },
    { "vowel (a, e, i, o, u)", "formant shift" },
    { "harmonic centre", "spread of the harmonics" },
    { "modulation index", "frequency ratio" },
    { "modulation index", "frequency ratio" },
    { "modulation index", "frequency ratio" },
    { "damping", "plucking position" },
    { "friction", "bowing position" },
    { "breath pressure", "instrument geometry" },
    { "breath pressure", "instrument geometry" },
    { "damping", "inharmonicity" },
    { "damping", "brightness" },
    { "decay", "tone" },
    { "band-pass cutoff", "squares to noise" },
    { "tone balance", "snappiness" },
    { "position in the wavetable", "which wavetable (of 20)" },
    { "x position", "y position" },
    { "scan position", "interpolation" },
    { "wave", "chord" },
    { "resonance", "low-pass to high-pass" },
    { "resonance (Q)", "spacing of the peaks" },
    { "periodicity (loop length)", "quantization (2 to 32 levels)" },
    { "grain density", "grain pitch spread" },
    { "particle density", "pitch randomness" },
    { "data rate", "data" },
};

// The menu settings as the display shows them (settings.cc), in the
// order the hardware's menu lists them.
struct m1_setting {
    int param;
    const char* name;       // four letters, as the display
    const char* title;      // a longer name, for menus and hints
    int max;
    const char* const* values;  // NULL: plain numbers
};

static const char* const m1_off_on[] = { "OFF", "ON" };
static const char* const m1_bits_values[] = { "2BIT", "3BIT", "4BIT", "6BIT", "8BIT", "12B", "16B" };
static const char* const m1_rate_values[] = { "4KHZ", "8KHZ", "16K", "24K", "32K", "48K", "96K" };
static const char* const m1_tsrc_values[] = { "EXT.", "AUTO" };
static const char* const m1_tdly_values[] = { "NONE", "125u", "250u", "500u", "1ms", "2ms", "4ms" };
static const char* const m1_octave_values[] = { "-2", "-1", "0", "1", "2" };
static const char* const m1_intensity_values[] = { "OFF", "1", "2", "3", "FULL" };
static const char* const m1_note_values[] = {
    "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B",
};

static const int M1_SCALE_COUNT = 49;
static const char* const m1_scale_short[M1_SCALE_COUNT] = {
    "OFF", "SEMI", "IONI", "DORI", "PHRY", "LYDI", "MIXO", "AEOL", "LOCR",
    "BLU+", "BLU-", "PEN+", "PEN-", "FOLK", "JAPA", "GAME", "GYPS", "ARAB",
    "FLAM", "WHOL", "PYTH", "EB/4", "E /4", "EA/4", "BHAI", "GUNA", "MARW",
    "SHRI", "PURV", "BILA", "YAMA", "KAFI", "BHIM", "DARB", "RAGE", "KHAM",
    "MIMA", "PARA", "RANG", "GANG", "KAME", "PAKA", "NATB", "KAUN", "BAIR",
    "BTOD", "CHAN", "KTOD", "JOGE",
};
static const char* const m1_scale_names[M1_SCALE_COUNT] = {
    "Off", "Semitones", "Ionian (major)", "Dorian", "Phrygian", "Lydian",
    "Mixolydian", "Aeolian (minor)", "Locrian", "Blues major", "Blues minor",
    "Pentatonic major", "Pentatonic minor", "Folk", "Japanese", "Gamelan",
    "Gypsy", "Arabian", "Flamenco", "Whole tone", "Pythagorean",
    "1/4 tone E-flat", "1/4 tone E", "1/4 tone E and A", "Raga Bhairav",
    "Raga Gunakri", "Raga Marwa", "Raga Shree", "Raga Purvi", "Raga Bilawal",
    "Raga Yaman", "Raga Kafi", "Raga Bhimpalasree", "Raga Darbari",
    "Raga Rageshree", "Raga Khamaj", "Raga Mimal", "Raga Parameshwari",
    "Raga Rangeshwari", "Raga Gangeshwari", "Raga Kameshwari",
    "Raga Pa Khafi", "Raga Natbhairav", "Raga M.Kauns", "Raga Bairagi",
    "Raga B.Todi", "Raga Chandradeep", "Raga Kaushik Todi", "Raga Jogeshwari",
};

static const m1_setting m1_settings[] = {
    { M1_SHAPE,        "WAVE", "Shape",                   M1_SHAPE_COUNT - 1, m1_shape_short },
    { M1_META,         "META", "Meta: FM jack picks the shape", 1, m1_off_on },
    { M1_BITS,         "BITS", "Bit depth",               6, m1_bits_values },
    { M1_RATE,         "RATE", "Sample rate",             6, m1_rate_values },
    { M1_TRIG_SOURCE,  "TSRC", "Trigger source",          1, m1_tsrc_values },
    { M1_TRIG_DELAY,   "TDLY", "Trigger delay",           6, m1_tdly_values },
    { M1_AD_ATTACK,    "\xe2\x86\x97" "ATT", "Envelope attack",   15, NULL },
    { M1_AD_DECAY,     "\xe2\x86\x97" "DEC", "Envelope decay",    15, NULL },
    { M1_AD_FM,        "\xe2\x86\x97" "FM",  "Envelope to FM",    15, NULL },
    { M1_AD_TIMBRE,    "\xe2\x86\x97" "TIM", "Envelope to Timbre", 15, NULL },
    { M1_AD_COLOR,     "\xe2\x86\x97" "COL", "Envelope to Color", 15, NULL },
    { M1_AD_VCA,       "\xe2\x86\x97" "VCA", "Envelope to VCA",   1, m1_off_on },
    { M1_OCTAVE,       "OCTV", "Octave",                  4, m1_octave_values },
    { M1_QUANTIZER,    "QNTZ", "Quantizer scale",         M1_SCALE_COUNT - 1, m1_scale_short },
    { M1_ROOT,         "ROOT", "Quantizer root",          11, m1_note_values },
    { M1_FLATTEN,      "FLAT", "Flatten (VCO detuning)",  1, m1_off_on },
    { M1_DRIFT,        "DRFT", "Drift",                   4, m1_intensity_values },
    { M1_SIGNATURE,    "SIGN", "Signature (impurities)",  4, m1_intensity_values },
};
static const int M1_SETTING_COUNT = (int)(sizeof(m1_settings) / sizeof(m1_settings[0]));

// What the DSP shares with the panel (DPF direct access). Written by the
// audio thread, read by the panel; plain atomics, no locks.
struct m1_shared {
    // The shape the last triggered voice plays, with Meta applied: what
    // the hardware's display shows.
    std::atomic<int> active_shape { -1 };
};

// The shared block of a plugin instance (from getPluginInstancePointer).
m1_shared* m1_shared_of(void* plugin);
