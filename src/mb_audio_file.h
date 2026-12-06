// Audio files: read WAV, FLAC, MP3 and Ogg Vorbis (dr_libs, stb_vorbis);
// write 16-bit WAV. Not real-time safe (file I/O and malloc): call from
// the UI or other non-audio threads only.

#pragma once

#include <stdint.h>

struct mb_audio {
    int channels;       // in the file
    int rate;
    int frames;         // read (at most max_frames)
    float* data[2];     // planar, -1..1; a mono file has data[1] == data[0]
};

// Reads up to max_frames frames from the start of the file. Files with
// more than two channels keep the first two. On failure returns false
// with a message in err.
bool mb_audio_read(const char* path, int max_frames, mb_audio* out, char* err, int err_len);
void mb_audio_free(mb_audio* a);

// The file's sample rate without decoding it, or 0 on failure.
int mb_audio_rate(const char* path);

// Writes interleaved 16-bit samples as WAV.
bool mb_wav_write16(const char* path, const int16_t* interleaved, int channels,
                    int frames, int rate, char* err, int err_len);
