// mb_audio_file: a 16-bit WAV written and read back gives the same samples.

#include "mb_audio_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

int main(int argc, char** argv)
{
    // --info FILE: read a file and describe it (for checking decoders).
    if (argc > 2 && strcmp(argv[1], "--info") == 0) {
        mb_audio a;
        char err[128];
        if (!mb_audio_read(argv[2], 1 << 22, &a, err, sizeof(err))) {
            fprintf(stderr, "%s: %s\n", argv[2], err);
            return 1;
        }
        double peak = 0.0;
        for (int i = 0; i < a.frames; ++i)
            for (int c = 0; c < 2; ++c)
                if (fabs(a.data[c][i]) > peak)
                    peak = fabs(a.data[c][i]);
        printf("%s: %d ch, %d Hz, %d frames, peak %.3f\n", argv[2], a.channels, a.rate, a.frames, peak);
        mb_audio_free(&a);
        return 0;
    }
    const char* path = argc > 1 ? argv[1] : "test_audio_file.wav";
    enum { FRAMES = 1000 };
    static int16_t s[FRAMES * 2];
    for (int i = 0; i < FRAMES * 2; ++i)
        s[i] = (int16_t)((i * 7919) % 65536 - 32768);
    char err[128];
    if (!mb_wav_write16(path, s, 2, FRAMES, 32000, err, sizeof(err))) {
        fprintf(stderr, "write: %s\n", err);
        return 1;
    }
    if (mb_audio_rate(path) != 32000) {
        fprintf(stderr, "rate\n");
        return 1;
    }
    mb_audio a;
    if (!mb_audio_read(path, 1 << 20, &a, err, sizeof(err))) {
        fprintf(stderr, "read: %s\n", err);
        return 1;
    }
    int bad = a.channels != 2 || a.rate != 32000 || a.frames != FRAMES;
    for (int i = 0; i < FRAMES && !bad; ++i)
        for (int c = 0; c < 2; ++c)
            if ((int)(a.data[c][i] * 32768.0f) != s[i * 2 + c])
                bad = 1;
    mb_audio_free(&a);
    remove(path);
    if (bad) {
        fprintf(stderr, "samples differ\n");
        return 1;
    }
    printf("audio file ok\n");
    return 0;
}
