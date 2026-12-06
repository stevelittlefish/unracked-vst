#include "mb_wav.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t mb_le32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t mb_le16(const uint8_t* p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static bool mb_wav_fail(char* err, int err_len, const char* msg)
{
    if (err && err_len > 0)
        snprintf(err, (size_t)err_len, "%s", msg);
    return false;
}

void mb_wav_free(mb_wav* w)
{
    if (w->data[1] != w->data[0])
        free(w->data[1]);
    free(w->data[0]);
    w->data[0] = w->data[1] = NULL;
    w->frames = 0;
}

// One sample of the given format to float.
static float mb_wav_sample(const uint8_t* p, int format, int bits)
{
    if (format == 3) {
        if (bits == 32) {
            float f;
            memcpy(&f, p, 4);
            return f;
        }
        double d;
        memcpy(&d, p, 8);
        return (float)d;
    }
    switch (bits) {
    case 8: return ((int)p[0] - 128) / 128.0f;
    case 16: return (int16_t)mb_le16(p) / 32768.0f;
    case 24: {
        int32_t v = (int32_t)(((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24));
        return (float)(v / 2147483648.0);
    }
    default: return (float)((int32_t)mb_le32(p) / 2147483648.0);
    }
}

bool mb_wav_read(const char* path, int max_frames, mb_wav* out, char* err, int err_len)
{
    memset(out, 0, sizeof(*out));
    FILE* f = fopen(path, "rb");
    if (!f)
        return mb_wav_fail(err, err_len, "Can't open the file");

    uint8_t hdr[12];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        fclose(f);
        return mb_wav_fail(err, err_len, "Not a WAV file");
    }

    int format = 0, channels = 0, rate = 0, bits = 0, block = 0;
    bool have_fmt = false;
    for (;;) {
        uint8_t ch[8];
        if (fread(ch, 1, 8, f) != 8) {
            fclose(f);
            return mb_wav_fail(err, err_len, have_fmt ? "The WAV file has no audio" : "Broken WAV file");
        }
        const uint32_t size = mb_le32(ch + 4);
        if (memcmp(ch, "fmt ", 4) == 0) {
            uint8_t fmt[40];
            memset(fmt, 0, sizeof(fmt));
            const uint32_t n = size < sizeof(fmt) ? size : (uint32_t)sizeof(fmt);
            if (size < 16 || fread(fmt, 1, n, f) != n) {
                fclose(f);
                return mb_wav_fail(err, err_len, "Broken WAV file");
            }
            fseek(f, (long)(size - n + (size & 1)), SEEK_CUR);
            format = mb_le16(fmt);
            channels = mb_le16(fmt + 2);
            rate = (int)mb_le32(fmt + 4);
            block = mb_le16(fmt + 12);
            bits = mb_le16(fmt + 14);
            if (format == 0xFFFE && size >= 26)     // WAVE_FORMAT_EXTENSIBLE
                format = mb_le16(fmt + 24);
            have_fmt = true;
        } else if (memcmp(ch, "data", 4) == 0) {
            if (!have_fmt) {
                fclose(f);
                return mb_wav_fail(err, err_len, "Broken WAV file");
            }
            const bool ok_pcm = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
            const bool ok_float = format == 3 && (bits == 32 || bits == 64);
            if ((!ok_pcm && !ok_float) || channels < 1 || rate < 1000 || block < channels * bits / 8) {
                fclose(f);
                return mb_wav_fail(err, err_len, "Unsupported WAV format (use PCM or float)");
            }
            long frames = (long)(size / (uint32_t)block);
            if (frames > max_frames)
                frames = max_frames;
            uint8_t* raw = (uint8_t*)malloc((size_t)frames * block + 1);
            float* l = (float*)malloc(sizeof(float) * (size_t)(frames + 1));
            float* r = channels > 1 ? (float*)malloc(sizeof(float) * (size_t)(frames + 1)) : l;
            if (!raw || !l || !r) {
                free(raw);
                free(l);
                if (r != l)
                    free(r);
                fclose(f);
                return mb_wav_fail(err, err_len, "Out of memory");
            }
            frames = (long)(fread(raw, 1, (size_t)frames * block, f) / (size_t)block);
            fclose(f);
            const int bytes = bits / 8;
            for (long i = 0; i < frames; ++i) {
                const uint8_t* p = raw + i * block;
                l[i] = mb_wav_sample(p, format, bits);
                if (channels > 1)
                    r[i] = mb_wav_sample(p + bytes, format, bits);
            }
            free(raw);
            out->channels = channels;
            out->rate = rate;
            out->frames = (int)frames;
            out->data[0] = l;
            out->data[1] = r;
            if (frames == 0) {
                mb_wav_free(out);
                return mb_wav_fail(err, err_len, "The WAV file has no audio");
            }
            return true;
        } else {
            fseek(f, (long)(size + (size & 1)), SEEK_CUR);
        }
    }
}

static void mb_put32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void mb_put16(uint8_t* p, uint16_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}

bool mb_wav_write16(const char* path, const int16_t* interleaved, int channels,
                    int frames, int rate, char* err, int err_len)
{
    FILE* f = fopen(path, "wb");
    if (!f)
        return mb_wav_fail(err, err_len, "Can't write the file");
    const uint32_t data_size = (uint32_t)frames * (uint32_t)channels * 2;
    uint8_t h[44];
    memcpy(h, "RIFF", 4);
    mb_put32(h + 4, 36 + data_size);
    memcpy(h + 8, "WAVEfmt ", 8);
    mb_put32(h + 16, 16);
    mb_put16(h + 20, 1);
    mb_put16(h + 22, (uint16_t)channels);
    mb_put32(h + 24, (uint32_t)rate);
    mb_put32(h + 28, (uint32_t)(rate * channels * 2));
    mb_put16(h + 32, (uint16_t)(channels * 2));
    mb_put16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    mb_put32(h + 40, data_size);
    bool ok = fwrite(h, 1, 44, f) == 44;
    // Little-endian on disk, whatever the machine.
    uint8_t buf[4096];
    const long n = (long)frames * channels;
    for (long i = 0; i < n && ok; i += 2048) {
        const long m = n - i < 2048 ? n - i : 2048;
        for (long k = 0; k < m; ++k)
            mb_put16(buf + 2 * k, (uint16_t)interleaved[i + k]);
        ok = fwrite(buf, 2, (size_t)m, f) == (size_t)m;
    }
    ok = fclose(f) == 0 && ok;
    return ok ? true : mb_wav_fail(err, err_len, "Can't write the file (disk full?)");
}
