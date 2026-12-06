#include "mb_audio_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The decoders' implementations live here, once.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

static bool mb_audio_fail(char* err, int err_len, const char* msg)
{
    if (err && err_len > 0)
        snprintf(err, (size_t)err_len, "%s", msg);
    return false;
}

void mb_audio_free(mb_audio* a)
{
    if (a->data[1] != a->data[0])
        free(a->data[1]);
    free(a->data[0]);
    a->data[0] = a->data[1] = NULL;
    a->frames = 0;
}

// One open file, whichever decoder took it.
enum mb_decoder { MB_DEC_NONE, MB_DEC_WAV, MB_DEC_FLAC, MB_DEC_OGG, MB_DEC_MP3 };

struct mb_open_file {
    mb_decoder kind;
    int channels;
    int rate;
    drwav wav;
    drflac* flac;
    stb_vorbis* ogg;
    drmp3 mp3;
};

// MP3 last: its decoder can mistake other data for frames.
static bool mb_open(const char* path, mb_open_file* f)
{
    memset(f, 0, sizeof(*f));
    if (drwav_init_file(&f->wav, path, NULL)) {
        f->kind = MB_DEC_WAV;
        f->channels = (int)f->wav.channels;
        f->rate = (int)f->wav.sampleRate;
    } else if ((f->flac = drflac_open_file(path, NULL)) != NULL) {
        f->kind = MB_DEC_FLAC;
        f->channels = (int)f->flac->channels;
        f->rate = (int)f->flac->sampleRate;
    } else if ((f->ogg = stb_vorbis_open_filename(path, NULL, NULL)) != NULL) {
        const stb_vorbis_info info = stb_vorbis_get_info(f->ogg);
        f->kind = MB_DEC_OGG;
        f->channels = info.channels;
        f->rate = (int)info.sample_rate;
    } else if (drmp3_init_file(&f->mp3, path, NULL)) {
        f->kind = MB_DEC_MP3;
        f->channels = (int)f->mp3.channels;
        f->rate = (int)f->mp3.sampleRate;
    }
    return f->kind != MB_DEC_NONE;
}

static void mb_close(mb_open_file* f)
{
    switch (f->kind) {
    case MB_DEC_WAV: drwav_uninit(&f->wav); break;
    case MB_DEC_FLAC: drflac_close(f->flac); break;
    case MB_DEC_OGG: stb_vorbis_close(f->ogg); break;
    case MB_DEC_MP3: drmp3_uninit(&f->mp3); break;
    default: break;
    }
    f->kind = MB_DEC_NONE;
}

// Up to n interleaved frames; returns how many were read.
static long mb_read(mb_open_file* f, float* out, long n)
{
    switch (f->kind) {
    case MB_DEC_WAV: return (long)drwav_read_pcm_frames_f32(&f->wav, (drwav_uint64)n, out);
    case MB_DEC_FLAC: return (long)drflac_read_pcm_frames_f32(f->flac, (drflac_uint64)n, out);
    case MB_DEC_MP3: return (long)drmp3_read_pcm_frames_f32(&f->mp3, (drmp3_uint64)n, out);
    case MB_DEC_OGG: {
        long done = 0;
        while (done < n) {
            const int got = stb_vorbis_get_samples_float_interleaved(
                f->ogg, f->channels, out + done * f->channels,
                (int)((n - done) * f->channels));
            if (got <= 0)
                break;
            done += got;
        }
        return done;
    }
    default: return 0;
    }
}

int mb_audio_rate(const char* path)
{
    mb_open_file f;
    if (!mb_open(path, &f))
        return 0;
    const int rate = f.rate;
    mb_close(&f);
    return rate;
}

bool mb_audio_read(const char* path, int max_frames, mb_audio* out, char* err, int err_len)
{
    memset(out, 0, sizeof(*out));
    FILE* probe = fopen(path, "rb");
    if (!probe)
        return mb_audio_fail(err, err_len, "Can't open the file");
    fclose(probe);

    mb_open_file f;
    if (!mb_open(path, &f))
        return mb_audio_fail(err, err_len, "Not a supported audio file (WAV, FLAC, MP3 or Ogg)");
    const int ch = f.channels;
    if (ch < 1 || f.rate < 1000) {
        mb_close(&f);
        return mb_audio_fail(err, err_len, "Unsupported audio format");
    }

    float* inter = (float*)malloc(sizeof(float) * (size_t)max_frames * (size_t)ch);
    float* l = (float*)malloc(sizeof(float) * (size_t)(max_frames + 1));
    float* r = ch > 1 ? (float*)malloc(sizeof(float) * (size_t)(max_frames + 1)) : l;
    if (!inter || !l || !r) {
        free(inter);
        free(l);
        if (r != l)
            free(r);
        mb_close(&f);
        return mb_audio_fail(err, err_len, "Out of memory");
    }
    const long frames = mb_read(&f, inter, max_frames);
    mb_close(&f);
    for (long i = 0; i < frames; ++i) {
        l[i] = inter[i * ch];
        if (ch > 1)
            r[i] = inter[i * ch + 1];
    }
    free(inter);

    out->channels = ch;
    out->rate = f.rate;
    out->frames = (int)frames;
    out->data[0] = l;
    out->data[1] = r;
    if (frames <= 0) {
        mb_audio_free(out);
        return mb_audio_fail(err, err_len, "The file has no audio");
    }
    return true;
}

bool mb_wav_write16(const char* path, const int16_t* interleaved, int channels,
                    int frames, int rate, char* err, int err_len)
{
    drwav_data_format fmt;
    fmt.container = drwav_container_riff;
    fmt.format = DR_WAVE_FORMAT_PCM;
    fmt.channels = (drwav_uint32)channels;
    fmt.sampleRate = (drwav_uint32)rate;
    fmt.bitsPerSample = 16;
    drwav wav;
    if (!drwav_init_file_write(&wav, path, &fmt, NULL))
        return mb_audio_fail(err, err_len, "Can't write the file");
    const drwav_uint64 written = drwav_write_pcm_frames(&wav, (drwav_uint64)frames, interleaved);
    const bool ok = drwav_uninit(&wav) == DRWAV_SUCCESS && written == (drwav_uint64)frames;
    return ok ? true : mb_audio_fail(err, err_len, "Can't write the file (disk full?)");
}
