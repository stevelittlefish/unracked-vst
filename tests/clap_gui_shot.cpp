// clap_gui_shot: open a CLAP plugin's window (as a floating X11 window)
// and keep it up for a while, so it can be screenshotted. Meant to run on
// a private X server (Xvfb), never the user's desktop: see shot.sh.
//
//   clap_gui_shot PLUGIN.clap SECONDS [Param=value ...]
//
// Parameters are set by name before the window opens.
//
//   --click X,Y,BUTTON   one second in, press and release BUTTON (1 left,
//                        3 right) at window pixel X,Y, then hover there;
//                        may be given more than once (half a second apart)
//   --press X,Y,BUTTON   the same without the release, to show a drag
//
// Clicks are synthetic X events sent to the plugin's window, so this
// too must only run on a private X server.

#include "clap/entry.h"
#include "clap/plugin-factory.h"
#include "clap/ext/gui.h"
#include "clap/ext/params.h"
#include "clap/ext/timer-support.h"

#include <dlfcn.h>
#include <X11/Xlib.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <string>
#include <vector>

struct timer { clap_id id; uint32_t period_ms; double next; };

static std::vector<timer> timers;
static clap_id next_timer_id = 1;

static double now_ms()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static bool register_timer(const clap_host_t*, uint32_t period_ms, clap_id* id)
{
    *id = next_timer_id++;
    timers.push_back({ *id, period_ms ? period_ms : 16, now_ms() });
    return true;
}

static bool unregister_timer(const clap_host_t*, clap_id id)
{
    for (size_t i = 0; i < timers.size(); ++i)
        if (timers[i].id == id) { timers.erase(timers.begin() + i); return true; }
    return false;
}

static const clap_host_timer_support_t timer_ext = { register_timer, unregister_timer };

static void gui_resize_hints_changed(const clap_host_t*) {}
static bool gui_request_resize(const clap_host_t*, uint32_t, uint32_t) { return true; }
static bool gui_request_show(const clap_host_t*) { return true; }
static bool gui_request_hide(const clap_host_t*) { return true; }
static void gui_closed(const clap_host_t*, bool) {}
static const clap_host_gui_t gui_ext = {
    gui_resize_hints_changed, gui_request_resize, gui_request_show, gui_request_hide, gui_closed,
};

static const void* host_get_extension(const clap_host_t*, const char* id)
{
    if (!strcmp(id, CLAP_EXT_TIMER_SUPPORT)) return &timer_ext;
    if (!strcmp(id, CLAP_EXT_GUI)) return &gui_ext;
    return NULL;
}

static void host_request(const clap_host_t*) {}

static clap_host_t host = {
    CLAP_VERSION, NULL, "clap_gui_shot", "Little Fish Audio", "", "0.1",
    host_get_extension, host_request, host_request, host_request,
};

struct shot_click { int x, y, button; bool hold; };

// The deepest window under (x, y) of the newest top-level window.
static Window shot_target(Display* d, int x, int y, int* wx, int* wy)
{
    Window root = DefaultRootWindow(d), parent, *kids = NULL;
    unsigned n = 0;
    XQueryTree(d, root, &root, &parent, &kids, &n);
    if (!n) return 0;
    Window top = kids[n - 1];
    XFree(kids);
    Window w = top, child = 0;
    int cx = x, cy = y;
    for (;;) {
        int nx, ny;
        if (!XTranslateCoordinates(d, w, w, cx, cy, &nx, &ny, &child))
            break;
        XTranslateCoordinates(d, top, w, x, y, &cx, &cy, &child);
        if (!child) break;
        w = child;
    }
    XTranslateCoordinates(d, top, w, x, y, wx, wy, &child);
    return w;
}

static void shot_send(Display* d, const shot_click& c)
{
    int wx, wy;
    Window w = shot_target(d, c.x, c.y, &wx, &wy);
    if (!w) return;
    XEvent e = {};
    e.xmotion.type = MotionNotify;
    e.xmotion.display = d;
    e.xmotion.window = w;
    e.xmotion.root = DefaultRootWindow(d);
    e.xmotion.x = wx;
    e.xmotion.y = wy;
    e.xmotion.same_screen = True;
    XSendEvent(d, w, True, PointerMotionMask, &e);
    for (int press = 1; press >= (c.hold ? 1 : 0); --press) {
        XEvent b = {};
        b.xbutton.type = press ? ButtonPress : ButtonRelease;
        b.xbutton.display = d;
        b.xbutton.window = w;
        b.xbutton.root = DefaultRootWindow(d);
        b.xbutton.x = wx;
        b.xbutton.y = wy;
        b.xbutton.button = c.button;
        b.xbutton.time = (Time)now_ms();   // real times, as a server sends
        b.xbutton.same_screen = True;
        XSendEvent(d, w, True, press ? ButtonPressMask : ButtonReleaseMask, &b);
    }
    XSendEvent(d, w, True, PointerMotionMask, &e);
    XFlush(d);
}

int main(int argc, char** argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: clap_gui_shot PLUGIN.clap SECONDS [Param=value ...]\n");
        return 2;
    }
    const char* path = argv[1];
    const double seconds = atof(argv[2]);

    void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
    const clap_plugin_entry_t* entry = (const clap_plugin_entry_t*)dlsym(lib, "clap_entry");
    if (!entry || !entry->init(path)) { fprintf(stderr, "no clap_entry\n"); return 1; }
    const clap_plugin_factory_t* factory =
        (const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    const clap_plugin_descriptor_t* desc = factory->get_plugin_descriptor(factory, 0);
    const clap_plugin_t* plugin = factory->create_plugin(factory, &host, desc->id);
    if (!plugin || !plugin->init(plugin)) { fprintf(stderr, "init failed\n"); return 1; }

    // Parameters by name, through flush (no audio running).
    const clap_plugin_params_t* params =
        (const clap_plugin_params_t*)plugin->get_extension(plugin, CLAP_EXT_PARAMS);
    std::vector<clap_event_param_value_t> events;
    std::vector<shot_click> clicks;
    for (int i = 3; i < argc; ++i) {
        std::string a = argv[i];
        if ((a == "--click" || a == "--press") && i + 1 < argc) {
            shot_click c = { 0, 0, 1, a == "--press" };
            sscanf(argv[++i], "%d,%d,%d", &c.x, &c.y, &c.button);
            clicks.push_back(c);
            continue;
        }
        size_t eq = a.find('=');
        bool found = false;
        for (uint32_t p = 0; params && eq != std::string::npos && p < params->count(plugin); ++p) {
            clap_param_info_t info;
            params->get_info(plugin, p, &info);
            if (a.compare(0, eq, info.name) != 0 || strlen(info.name) != eq)
                continue;
            clap_event_param_value_t e = {};
            e.header.size = sizeof(e);
            e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            e.header.type = CLAP_EVENT_PARAM_VALUE;
            e.param_id = info.id;
            e.note_id = e.port_index = e.channel = e.key = -1;
            e.value = atof(a.c_str() + eq + 1);
            events.push_back(e);
            found = true;
        }
        if (!found) { fprintf(stderr, "no parameter for \"%s\"\n", argv[i]); return 2; }
    }
    if (!events.empty()) {
        struct list { std::vector<clap_event_param_value_t>* v; } l = { &events };
        clap_input_events_t in = {
            &l,
            [](const clap_input_events_t* s) -> uint32_t { return (uint32_t)((list*)s->ctx)->v->size(); },
            [](const clap_input_events_t* s, uint32_t i) -> const clap_event_header_t* {
                return &(*((list*)s->ctx)->v)[i].header; },
        };
        clap_output_events_t out = { NULL, [](const clap_output_events_t*, const clap_event_header_t*) { return true; } };
        params->flush(plugin, &in, &out);
    }

    const clap_plugin_gui_t* gui = (const clap_plugin_gui_t*)plugin->get_extension(plugin, CLAP_EXT_GUI);
    if (!gui || !gui->create(plugin, CLAP_WINDOW_API_X11, true)) {
        fprintf(stderr, "no floating X11 gui\n");
        return 1;
    }
    uint32_t w = 0, h = 0;
    gui->get_size(plugin, &w, &h);
    printf("window %ux%u\n", w, h);
    gui->show(plugin);

    const clap_plugin_timer_support_t* ptimer =
        (const clap_plugin_timer_support_t*)plugin->get_extension(plugin, CLAP_EXT_TIMER_SUPPORT);
    const double start = now_ms();
    const double end = start + seconds * 1000.0;
    Display* xd = clicks.empty() ? NULL : XOpenDisplay(NULL);
    size_t next_click = 0;
    while (now_ms() < end) {
        if (xd && next_click < clicks.size() && now_ms() > start + 1000.0 + 500.0 * next_click)
            shot_send(xd, clicks[next_click++]);
        poll(NULL, 0, 5);
        const double t = now_ms();
        for (auto& tm : timers)
            if (t >= tm.next && ptimer) {
                tm.next = t + tm.period_ms;
                ptimer->on_timer(plugin, tm.id);
            }
    }

    if (xd) XCloseDisplay(xd);
    gui->hide(plugin);
    gui->destroy(plugin);
    plugin->destroy(plugin);
    entry->deinit();
    return 0;
}
