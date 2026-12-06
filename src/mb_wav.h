// WAV files: read PCM (8, 16, 24, 32-bit) and float (32, 64-bit), mono or
// more channels; write 16-bit PCM. Not real-time safe (file I/O and
// malloc): call from the UI or other non-audio threads only.

#pragma once

#include <stdint.h>

struct mb_wav {
    int channels;       // in the file
    int rate;
    int frames;         // read (at most max_frames)
    float* data[2];     // planar, -1..1; a mono file has data[1] == data[0]
};

// Reads up to max_frames frames. Files with more than two channels keep
// the first two. On failure returns false with a message in err.
bool mb_wav_read(const char* path, int max_frames, mb_wav* out, char* err, int err_len);
void mb_wav_free(mb_wav* w);

// Writes interleaved 16-bit samples.
bool mb_wav_write16(const char* path, const int16_t* interleaved, int channels,
                    int frames, int rate, char* err, int err_len);
