// mb_wav: a 16-bit file written and read back gives the same samples.

#include "mb_wav.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char** argv)
{
    const char* path = argc > 1 ? argv[1] : "test_wav.wav";
    enum { FRAMES = 1000 };
    static int16_t s[FRAMES * 2];
    for (int i = 0; i < FRAMES * 2; ++i)
        s[i] = (int16_t)((i * 7919) % 65536 - 32768);
    char err[128];
    if (!mb_wav_write16(path, s, 2, FRAMES, 32000, err, sizeof(err))) {
        fprintf(stderr, "write: %s\n", err);
        return 1;
    }
    mb_wav w;
    if (!mb_wav_read(path, 1 << 20, &w, err, sizeof(err))) {
        fprintf(stderr, "read: %s\n", err);
        return 1;
    }
    int bad = w.channels != 2 || w.rate != 32000 || w.frames != FRAMES;
    for (int i = 0; i < FRAMES && !bad; ++i)
        for (int c = 0; c < 2; ++c)
            if ((int)(w.data[c][i] * 32768.0f) != s[i * 2 + c])
                bad = 1;
    mb_wav_free(&w);
    remove(path);
    if (bad) {
        fprintf(stderr, "samples differ\n");
        return 1;
    }
    printf("wav ok\n");
    return 0;
}
