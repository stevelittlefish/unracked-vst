// Resampler check: sines through 48k -> r -> 48k keep their level, and a
// tone above the lower rate's Nyquist is removed. Exits non-zero on failure.

#include "../src/mb_resample.h"

#include <math.h>
#include <stdio.h>

static double rms_after_roundtrip(double mid_rate, double freq)
{
    mb_arena arena;
    mb_arena_init(&arena, 16 << 20);
    const int block = 512, total = 48000;
    mb_resampler down, up;
    mb_resampler_init(&down, &arena, 48000, mid_rate, block);
    mb_resampler_init(&up, &arena, mid_rate, 48000, block * 2);

    static float in[2][512], mid[2][1100], out[2][2300];
    float* inp[2] = { in[0], in[1] };
    float* midp[2] = { mid[0], mid[1] };
    float* outp[2] = { out[0], out[1] };
    double sum = 0.0;
    long count = 0, n = 0;
    for (int b = 0; b < total / block; ++b) {
        for (int i = 0; i < block; ++i, ++n)
            in[0][i] = in[1][i] = (float)sin(2.0 * M_PI * freq * n / 48000.0);
        int m = mb_resampler_process(&down, inp, block, midp, 1100);
        int o = mb_resampler_process(&up, midp, m, outp, 2300);
        for (int i = 0; i < o; ++i)
            if (b > 10) { sum += out[0][i] * out[0][i]; ++count; }
    }
    mb_arena_free(&arena);
    return sqrt(sum / count) * sqrt(2.0);
}

int main()
{
    int fail = 0;
    const double rates[] = { 24000, 32000, 48000, 44100 };
    for (double r : rates) {
        double pass = rms_after_roundtrip(r, 1000.0);
        double stop = rms_after_roundtrip(r, r * 0.5 * 1.15);
        bool ok = fabs(pass - 1.0) < 0.01 && (r >= 48000 || stop < 0.01);
        printf("%6.0f Hz: 1 kHz level %.4f, above-Nyquist level %.5f  %s\n",
               r, pass, stop, ok ? "ok" : "FAIL");
        fail |= !ok;
    }
    return fail;
}
