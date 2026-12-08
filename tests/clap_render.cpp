// clap_render: a tiny offline CLAP host for testing our plugins without a
// DAW and without playing sound.
//
//   clap_render PLUGIN.clap OUT.wav [options] [Param=value ...]
//
//   --input sine:HZ | noise | silence | click:T
//                                       what to feed in (default sine:220);
//                                       click: one 1 ms click at T seconds
//   --bpm B                             a playing transport at B BPM, 4/4,
//                                       from bar 1 (default: no transport)
//   --seconds S                         length (default 4)
//   --nan T                             one NaN input sample at T seconds
//                                       (output must recover from it)
//   --rate R                            sample rate (default 48000)
//   --block N                           frames per process call (default 256)
//   --note N                            hold MIDI note N from the start
//   --notes K:START:LEN[:VEL],...       play notes (seconds; velocity 0..1)
//   --state-in FILE                     load the plugin's state before rendering
//   --state-out FILE                    save the plugin's state after rendering
//
// Parameters are set by name (as the plugin lists them) before the first
// block, e.g. "Dry/Wet=1" "Mode=1", or at a time in seconds with
// "Name@T=value", e.g. "Freeze@2=1". Prints the parameter list, the
// reported latency, and the output's peak and RMS in dBFS.

#include "clap/entry.h"
#include "clap/plugin-factory.h"
#include "clap/ext/audio-ports.h"
#include "clap/ext/latency.h"
#include "clap/ext/params.h"
#include "clap/ext/state.h"
#include "clap/events.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Loading the plugin's shared library

// On macOS a .clap is a bundle: the library is Contents/MacOS/<name>.
static std::string library_path(const char* plugin_path)
{
    std::string p = plugin_path;
#ifdef __APPLE__
    while (!p.empty() && p.back() == '/')
        p.pop_back();
    size_t slash = p.find_last_of('/');
    std::string base = p.substr(slash == std::string::npos ? 0 : slash + 1);
    size_t dot = base.rfind('.');
    if (dot != std::string::npos)
        base = base.substr(0, dot);
    p += "/Contents/MacOS/" + base;
#endif
    return p;
}

static const clap_plugin_entry_t* load_entry(const char* plugin_path)
{
    std::string lib_path = library_path(plugin_path);
#ifdef _WIN32
    HMODULE lib = LoadLibraryA(lib_path.c_str());
    if (!lib) {
        fprintf(stderr, "LoadLibrary failed: error %lu\n", (unsigned long)GetLastError());
        return NULL;
    }
    return (const clap_plugin_entry_t*)(void*)GetProcAddress(lib, "clap_entry");
#else
    void* lib = dlopen(lib_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return NULL;
    }
    return (const clap_plugin_entry_t*)dlsym(lib, "clap_entry");
#endif
}

// ---------------------------------------------------------------------------
// Host

static const void* host_get_extension(const clap_host_t*, const char*) { return NULL; }
static void host_request(const clap_host_t*) {}

static clap_host_t host = {
    CLAP_VERSION, NULL, "clap_render", "Little Fish Audio", "", "0.1",
    host_get_extension, host_request, host_request, host_request,
};

// ---------------------------------------------------------------------------
// Event lists

struct event_list {
    std::vector<std::vector<uint8_t>> events;
};

static uint32_t in_size(const clap_input_events_t* l)
{
    return (uint32_t)((event_list*)l->ctx)->events.size();
}

static const clap_event_header_t* in_get(const clap_input_events_t* l, uint32_t i)
{
    return (const clap_event_header_t*)((event_list*)l->ctx)->events[i].data();
}

static bool out_push(const clap_output_events_t*, const clap_event_header_t*) { return true; }

template <typename T>
static void add_event(event_list* l, const T& e)
{
    std::vector<uint8_t> bytes(sizeof(T));
    memcpy(bytes.data(), &e, sizeof(T));
    l->events.push_back(bytes);
}

// ---------------------------------------------------------------------------

static void write_wav(const char* path, const std::vector<float>& interleaved, int rate)
{
    FILE* f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    uint32_t data_bytes = (uint32_t)(interleaved.size() * sizeof(float));
    uint32_t u32;
    uint16_t u16;
    fwrite("RIFF", 1, 4, f);
    u32 = 36 + data_bytes; fwrite(&u32, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    u32 = 16; fwrite(&u32, 4, 1, f);
    u16 = 3; fwrite(&u16, 2, 1, f);              // IEEE float
    u16 = 2; fwrite(&u16, 2, 1, f);
    u32 = (uint32_t)rate; fwrite(&u32, 4, 1, f);
    u32 = (uint32_t)rate * 8; fwrite(&u32, 4, 1, f);
    u16 = 8; fwrite(&u16, 2, 1, f);
    u16 = 32; fwrite(&u16, 2, 1, f);
    fwrite("data", 1, 4, f);
    fwrite(&data_bytes, 4, 1, f);
    fwrite(interleaved.data(), sizeof(float), interleaved.size(), f);
    fclose(f);
}

static double to_db(double x) { return x > 0 ? 20.0 * log10(x) : -999.0; }

int main(int argc, char** argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: clap_render PLUGIN.clap OUT.wav [options] [Param=value ...]\n");
        return 2;
    }
    const char* plugin_path = argv[1];
    const char* out_path = argv[2];
    std::string input = "sine:220";
    double seconds = 4.0, rate = 48000.0, bpm = 0.0, nan_at_s = -1.0;
    int block = 256, note = -1;
    struct timed_note { long frame; bool on; int key; double velocity; };
    std::vector<timed_note> notes;
    std::string notes_arg;
    struct setting { std::string name; double value; long frame; };
    std::vector<setting> settings;
    std::vector<std::pair<long, clap_event_param_value_t>> timed_params;
    const char* state_in = NULL;
    const char* state_out = NULL;

    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--input" && i + 1 < argc) input = argv[++i];
        else if (a == "--seconds" && i + 1 < argc) seconds = atof(argv[++i]);
        else if (a == "--nan" && i + 1 < argc) nan_at_s = atof(argv[++i]);
        else if (a == "--rate" && i + 1 < argc) rate = atof(argv[++i]);
        else if (a == "--bpm" && i + 1 < argc) bpm = atof(argv[++i]);
        else if (a == "--block" && i + 1 < argc) block = atoi(argv[++i]);
        else if (a == "--note" && i + 1 < argc) note = atoi(argv[++i]);
        else if (a == "--notes" && i + 1 < argc) notes_arg = argv[++i];
        else if (a == "--state-in" && i + 1 < argc) state_in = argv[++i];
        else if (a == "--state-out" && i + 1 < argc) state_out = argv[++i];
        else {
            size_t eq = a.find('=');
            if (eq == std::string::npos) {
                fprintf(stderr, "unknown argument: %s\n", a.c_str());
                return 2;
            }
            std::string name = a.substr(0, eq);
            double at = 0.0;
            size_t amp = name.find('@');
            if (amp != std::string::npos) {
                at = atof(name.c_str() + amp + 1);
                name = name.substr(0, amp);
            }
            settings.push_back({ name, atof(a.c_str() + eq + 1), (long)(at * rate) });
        }
    }

    // Note list, now that the rate is known.
    for (size_t pos = 0; pos < notes_arg.size();) {
        size_t end = notes_arg.find(',', pos);
        if (end == std::string::npos) end = notes_arg.size();
        int key = 60;
        double start = 0, len = 1, vel = 1;
        if (sscanf(notes_arg.substr(pos, end - pos).c_str(), "%d:%lf:%lf:%lf", &key, &start, &len, &vel) < 3) {
            fprintf(stderr, "bad --notes entry\n");
            return 2;
        }
        notes.push_back({ (long)(start * rate), true, key, vel });
        notes.push_back({ (long)((start + len) * rate), false, key, 0.0 });
        pos = end + 1;
    }
    std::stable_sort(notes.begin(), notes.end(),
                     [](const timed_note& a, const timed_note& b) { return a.frame < b.frame; });

    const clap_plugin_entry_t* entry = load_entry(plugin_path);
    if (!entry || !entry->init(plugin_path)) {
        fprintf(stderr, "no usable clap_entry\n");
        return 1;
    }
    const clap_plugin_factory_t* factory =
        (const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    const clap_plugin_descriptor_t* desc = factory->get_plugin_descriptor(factory, 0);
    printf("plugin: %s (%s) by %s\n", desc->name, desc->id, desc->vendor);

    const clap_plugin_t* plugin = factory->create_plugin(factory, &host, desc->id);
    if (!plugin || !plugin->init(plugin)) {
        fprintf(stderr, "plugin init failed\n");
        return 1;
    }

    // Parameters, by name.
    const clap_plugin_params_t* params =
        (const clap_plugin_params_t*)plugin->get_extension(plugin, CLAP_EXT_PARAMS);
    event_list in_events;
    if (params) {
        uint32_t count = params->count(plugin);
        printf("parameters:\n");
        for (uint32_t i = 0; i < count; ++i) {
            clap_param_info_t info;
            params->get_info(plugin, i, &info);
            printf("  %-14s %g .. %g (default %g)\n", info.name,
                   info.min_value, info.max_value, info.default_value);
            for (auto& s : settings) {
                if (s.name != info.name)
                    continue;
                clap_event_param_value_t e = {};
                e.header.size = sizeof(e);
                e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
                e.header.type = CLAP_EVENT_PARAM_VALUE;
                e.param_id = info.id;
                e.note_id = e.port_index = e.channel = e.key = -1;
                e.value = s.value;
                if (s.frame > 0)
                    timed_params.push_back({ s.frame, e });
                else
                    add_event(&in_events, e);
                s.name = "";    // mark used
            }
        }
    }
    for (auto& s : settings)
        if (!s.name.empty()) {
            fprintf(stderr, "no parameter named \"%s\"\n", s.name.c_str());
            return 2;
        }
    if (note >= 0) {
        clap_event_note_t e = {};
        e.header.size = sizeof(e);
        e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
        e.header.type = CLAP_EVENT_NOTE_ON;
        e.note_id = -1;
        e.port_index = 0;
        e.channel = 0;
        e.key = (int16_t)note;
        e.velocity = 1.0;
        add_event(&in_events, e);
    }

    const clap_plugin_state_t* state =
        (const clap_plugin_state_t*)plugin->get_extension(plugin, CLAP_EXT_STATE);
    if (state_in) {
        FILE* f = fopen(state_in, "rb");
        if (!f || !state) {
            fprintf(stderr, "can't load state from %s\n", state_in);
            return 1;
        }
        clap_istream_t is = { f, [](const clap_istream_t* s, void* buf, uint64_t size) -> int64_t {
            return (int64_t)fread(buf, 1, (size_t)size, (FILE*)s->ctx);
        } };
        const bool ok = state->load(plugin, &is);
        fclose(f);
        if (!ok) {
            fprintf(stderr, "plugin refused the state\n");
            return 1;
        }
        printf("state loaded from %s\n", state_in);
    }

    if (!plugin->activate(plugin, rate, 1, (uint32_t)block) || !plugin->start_processing(plugin)) {
        fprintf(stderr, "activate failed\n");
        return 1;
    }

    const long total = (long)(seconds * rate);
    std::vector<float> in_l(block), in_r(block), out_l(block), out_r(block);
    std::vector<float> rendered;
    rendered.reserve(total * 2);
    uint32_t seed = 1;
    double peak = 0.0, sum = 0.0;
    double sine_hz = input.rfind("sine:", 0) == 0 ? atof(input.c_str() + 5) : 0.0;
    const long click_at = input.rfind("click", 0) == 0
        ? (long)((input.size() > 6 ? atof(input.c_str() + 6) : 0.0) * rate) : -1;

    const long nan_at = nan_at_s >= 0.0 ? (long)(nan_at_s * rate) : -1;
    long nonfinite = 0, last_nonfinite = -1;
    event_list empty;
    clap_input_events_t in_list = { NULL, in_size, in_get };
    clap_output_events_t out_list = { NULL, out_push };

    for (long done = 0; done < total; done += block) {
        uint32_t n = (uint32_t)std::min<long>(block, total - done);
        for (uint32_t i = 0; i < n; ++i) {
            float v = 0.0f;
            if (sine_hz > 0.0)
                v = 0.5f * (float)sin(2.0 * M_PI * sine_hz * (done + i) / rate);
            else if (click_at >= 0)
                v = done + (long)i >= click_at && done + (long)i < click_at + (long)(rate / 1000.0) ? 0.8f : 0.0f;
            else if (input == "noise") {
                seed = seed * 1664525u + 1013904223u;
                v = 0.25f * ((seed >> 8) / 8388608.0f - 1.0f);
            }
            if (nan_at >= 0 && done + (long)i == nan_at)
                v = NAN;
            in_l[i] = in_r[i] = v;
        }
        float* ins[2] = { in_l.data(), in_r.data() };
        float* outs[2] = { out_l.data(), out_r.data() };
        clap_audio_buffer_t ain = { ins, NULL, 2, 0, 0 };
        clap_audio_buffer_t aout = { outs, NULL, 2, 0, 0 };
        event_list block_events = done == 0 ? in_events : empty;
        for (const timed_note& tn : notes) {
            if (tn.frame < done || tn.frame >= done + (long)n)
                continue;
            clap_event_note_t e = {};
            e.header.size = sizeof(e);
            e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            e.header.type = tn.on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF;
            e.header.time = (uint32_t)(tn.frame - done);
            e.note_id = -1;
            e.key = (int16_t)tn.key;
            e.velocity = tn.velocity;
            add_event(&block_events, e);
        }
        for (const auto& tp : timed_params) {
            if (tp.first < done || tp.first >= done + (long)n)
                continue;
            clap_event_param_value_t e = tp.second;
            e.header.time = (uint32_t)(tp.first - done);
            add_event(&block_events, e);
        }
        in_list.ctx = &block_events;

        clap_process_t proc = {};
        proc.steady_time = done;
        clap_event_transport_t transport = {};
        if (bpm > 0.0) {
            const double beats = done / rate * bpm / 60.0;
            transport.header.size = sizeof(transport);
            transport.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            transport.header.type = CLAP_EVENT_TRANSPORT;
            transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE
                | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE | CLAP_TRANSPORT_HAS_TIME_SIGNATURE
                | CLAP_TRANSPORT_IS_PLAYING;
            transport.song_pos_beats = (clap_beattime)llround(beats * CLAP_BEATTIME_FACTOR);
            transport.song_pos_seconds = (clap_sectime)llround(done / rate * CLAP_SECTIME_FACTOR);
            transport.tempo = bpm;
            transport.bar_start = (clap_beattime)llround(floor(beats / 4.0) * 4.0 * CLAP_BEATTIME_FACTOR);
            transport.bar_number = (int32_t)floor(beats / 4.0);
            transport.tsig_num = 4;
            transport.tsig_denom = 4;
            proc.transport = &transport;
        }
        proc.frames_count = n;
        proc.audio_inputs = &ain;
        proc.audio_inputs_count = 1;
        proc.audio_outputs = &aout;
        proc.audio_outputs_count = 1;
        proc.in_events = &in_list;
        proc.out_events = &out_list;
        plugin->process(plugin, &proc);

        for (uint32_t i = 0; i < n; ++i) {
            rendered.push_back(out_l[i]);
            rendered.push_back(out_r[i]);
            peak = std::max(peak, (double)std::max(fabsf(out_l[i]), fabsf(out_r[i])));
            if (isfinite(out_l[i]) && isfinite(out_r[i]))
                sum += 0.5 * (out_l[i] * out_l[i] + out_r[i] * out_r[i]);
            if (!isfinite(out_l[i]) || !isfinite(out_r[i])) {
                ++nonfinite;
                last_nonfinite = done + i;
            }
        }
    }

    const clap_plugin_latency_t* latency =
        (const clap_plugin_latency_t*)plugin->get_extension(plugin, CLAP_EXT_LATENCY);
    if (latency)
        printf("latency: %u frames\n", latency->get(plugin));

    plugin->stop_processing(plugin);
    if (state_out) {
        FILE* f = fopen(state_out, "wb");
        if (!f || !state) {
            fprintf(stderr, "can't save state to %s\n", state_out);
            return 1;
        }
        clap_ostream_t os = { f, [](const clap_ostream_t* s, const void* buf, uint64_t size) -> int64_t {
            return (int64_t)fwrite(buf, 1, (size_t)size, (FILE*)s->ctx);
        } };
        const bool ok = state->save(plugin, &os);
        fclose(f);
        if (!ok) {
            fprintf(stderr, "plugin failed to save its state\n");
            return 1;
        }
        printf("state saved to %s\n", state_out);
    }
    plugin->deactivate(plugin);
    plugin->destroy(plugin);
    entry->deinit();

    write_wav(out_path, rendered, (int)rate);
    printf("output: peak %.1f dBFS, rms %.1f dBFS, %.1f s -> %s\n",
           to_db(peak), to_db(sqrt(sum / total)), seconds, out_path);
    if (nonfinite > 0) {
        fprintf(stderr, "non-finite output: %ld samples, the last at %.3f s\n",
                nonfinite, last_nonfinite / rate);
        return 1;
    }
    return 0;
}
