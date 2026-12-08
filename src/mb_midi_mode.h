// MIDI modes in a plugin's settings (cog) menu: a second way to set its
// MIDI switches all at once. On sets them all, Gate only the gate-like
// ones (trigger, gate, strum or seed, and velocity), Pitch only MIDI
// Pitch, Off none. The switches stay the truth: the menu ticks the mode
// that MIDI Pitch and the first gate-like switch make.

#pragma once

#include "mb_menu.h"

#include <stdio.h>

enum mb_midi_mode {
    MB_MIDI_ON,
    MB_MIDI_GATE_ONLY,
    MB_MIDI_PITCH_ONLY,
    MB_MIDI_OFF,
    MB_MIDI_MODE_COUNT
};

// Menu values for the modes: this plus the mode (clear of parameter
// indices and the plugins' own menu values).
static const float MB_MENU_MIDI_MODE = 3000.0f;

struct mb_midi_switches {
    int pitch;              // the MIDI Pitch parameter
    int gate[3];            // gate-like switches, the first the main one; -1 ends
    int off_too;            // also off in Off (Macro 1's MIDI VCA), or -1
    const char* gate_name;  // the gate-like input, for the menu: "Trigger"
};

static inline bool mb_midi_mode_pitch(int mode) { return mode == MB_MIDI_ON || mode == MB_MIDI_PITCH_ONLY; }
static inline bool mb_midi_mode_gate(int mode) { return mode == MB_MIDI_ON || mode == MB_MIDI_GATE_ONLY; }

static inline int mb_midi_mode_of(const mb_midi_switches* s, const float* values)
{
    const bool pitch = values[s->pitch] > 0.5f;
    const bool gate = values[s->gate[0]] > 0.5f;
    return pitch ? (gate ? MB_MIDI_ON : MB_MIDI_PITCH_ONLY) : (gate ? MB_MIDI_GATE_ONLY : MB_MIDI_OFF);
}

// Adds a separator (if the menu has items) and the four modes, ticking
// the current one. labels holds the item text, so must outlive the menu.
static inline void mb_midi_mode_add(mb_menu* m, const mb_midi_switches* s, const float* values,
                                    char labels[MB_MIDI_MODE_COUNT][48])
{
    if (m->count > 0)
        mb_menu_add(m, NULL, 0.0f);
    snprintf(labels[MB_MIDI_ON], 48, "MIDI: on (pitch and %s)", s->gate_name);
    snprintf(labels[MB_MIDI_GATE_ONLY], 48, "MIDI: gate only (%s)", s->gate_name);
    snprintf(labels[MB_MIDI_PITCH_ONLY], 48, "MIDI: pitch only");
    snprintf(labels[MB_MIDI_OFF], 48, "MIDI: off");
    const int current = mb_midi_mode_of(s, values);
    for (int i = 0; i < MB_MIDI_MODE_COUNT; ++i) {
        if (i == current && m->count < MB_MENU_MAX)
            m->ticked[m->count] = true;
        mb_menu_add(m, labels[i], MB_MENU_MIDI_MODE + i);
    }
}

// Whether a menu value is a MIDI mode, and which.
static inline int mb_midi_mode_item(float value)
{
    const int i = (int)(value - MB_MENU_MIDI_MODE + 0.5f);
    return value >= MB_MENU_MIDI_MODE - 0.5f && i < MB_MIDI_MODE_COUNT ? i : -1;
}

// The switch values a mode sets, as (parameter, value) pairs; returns
// how many.
static inline int mb_midi_mode_values(const mb_midi_switches* s, int mode, int params[5], float vals[5])
{
    int n = 0;
    params[n] = s->pitch;
    vals[n++] = mb_midi_mode_pitch(mode) ? 1.0f : 0.0f;
    for (int i = 0; i < 3 && s->gate[i] >= 0; ++i) {
        params[n] = s->gate[i];
        vals[n++] = mb_midi_mode_gate(mode) ? 1.0f : 0.0f;
    }
    if (mode == MB_MIDI_OFF && s->off_too >= 0) {
        params[n] = s->off_too;
        vals[n++] = 0.0f;
    }
    return n;
}
