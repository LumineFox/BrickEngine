// LinuxAudio.cpp - sound output on Linux: PipeWire/PulseAudio ("pulse-simple"),
// then ALSA. Both are loaded at runtime (dlopen), so nothing extra is needed to build.
#include "Audio/Audio.h"
#include <dlfcn.h>
#include <cstdint>

namespace BE {
namespace AudioDevice {

// ---- PulseAudio simple API (PipeWire provides it too) ----
struct pa_sample_spec { int format; uint32_t rate; uint8_t channels; };
struct pa_buffer_attr { uint32_t maxlength, tlength, prebuf, minreq, fragsize; };
typedef void* (*pa_simple_new_t)(const char*, const char*, int, const char*, const char*, const pa_sample_spec*, const void*, const pa_buffer_attr*, int*);
typedef int   (*pa_simple_write_t)(void*, const void*, size_t, int*);
typedef void  (*pa_simple_free_t)(void*);

// ---- ALSA ----
typedef int  (*snd_pcm_open_t)(void**, const char*, int, int);
typedef int  (*snd_pcm_set_params_t)(void*, int, int, unsigned, unsigned, int, unsigned);
typedef long (*snd_pcm_writei_t)(void*, const void*, unsigned long);
typedef int  (*snd_pcm_recover_t)(void*, int, int);
typedef int  (*snd_pcm_close_t)(void*);
typedef void (*snd_lib_error_handler_t)(const char*, int, const char*, int, const char*, ...);
typedef int  (*snd_lib_error_set_handler_t)(snd_lib_error_handler_t);
static void QuietAlsa(const char*, int, const char*, int, const char*, ...) {}   // no sound card: don't flood the Logs

static void* g_lib = nullptr;
static void* g_handle = nullptr;
static bool  g_pulse = false;
static pa_simple_write_t g_paWrite; static pa_simple_free_t g_paFree;
static snd_pcm_writei_t g_alsaWrite; static snd_pcm_recover_t g_alsaRecover; static snd_pcm_close_t g_alsaClose;

bool Open(int rate, int channels, std::string& name)
{
    // 1) PulseAudio / PipeWire
    if ((g_lib = dlopen("libpulse-simple.so.0", RTLD_NOW))) {
        auto paNew = (pa_simple_new_t)dlsym(g_lib, "pa_simple_new");
        g_paWrite = (pa_simple_write_t)dlsym(g_lib, "pa_simple_write");
        g_paFree = (pa_simple_free_t)dlsym(g_lib, "pa_simple_free");
        if (paNew && g_paWrite && g_paFree) {
            pa_sample_spec spec { 3 /*S16LE*/, (uint32_t)rate, (uint8_t)channels };
            uint32_t bytes50ms = (uint32_t)(rate * channels * 2 / 20);
            pa_buffer_attr attr { (uint32_t)-1, bytes50ms, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1 };   // low latency
            int err = 0;
            g_handle = paNew(nullptr, "Brick Engine", 1 /*playback*/, nullptr, "game", &spec, nullptr, &attr, &err);
            if (g_handle) { g_pulse = true; name = "PipeWire/PulseAudio"; return true; }
        }
        dlclose(g_lib); g_lib = nullptr;
    }
    // 2) ALSA
    if ((g_lib = dlopen("libasound.so.2", RTLD_NOW))) {
        auto open = (snd_pcm_open_t)dlsym(g_lib, "snd_pcm_open");
        auto setParams = (snd_pcm_set_params_t)dlsym(g_lib, "snd_pcm_set_params");
        g_alsaWrite = (snd_pcm_writei_t)dlsym(g_lib, "snd_pcm_writei");
        g_alsaRecover = (snd_pcm_recover_t)dlsym(g_lib, "snd_pcm_recover");
        g_alsaClose = (snd_pcm_close_t)dlsym(g_lib, "snd_pcm_close");
        if (auto setHandler = (snd_lib_error_set_handler_t)dlsym(g_lib, "snd_lib_error_set_handler")) setHandler(QuietAlsa);
        if (open && setParams && g_alsaWrite && g_alsaRecover && g_alsaClose &&
            open(&g_handle, "default", 0 /*playback*/, 0) == 0) {
            if (setParams(g_handle, 2 /*S16_LE*/, 3 /*RW_INTERLEAVED*/, (unsigned)channels, (unsigned)rate, 1, 60000) == 0) {
                g_pulse = false; name = "ALSA"; return true;
            }
            g_alsaClose(g_handle); g_handle = nullptr;
        }
        dlclose(g_lib); g_lib = nullptr;
    }
    return false;
}

void Write(const short* data, int frames)
{
    if (!g_handle) return;
    if (g_pulse) { int err = 0; g_paWrite(g_handle, data, (size_t)frames * 4, &err); return; }
    while (frames > 0) {
        long n = g_alsaWrite(g_handle, data, (unsigned long)frames);
        if (n < 0) { if (g_alsaRecover(g_handle, (int)n, 1) < 0) return; continue; }   // underrun etc.
        data += n * 2; frames -= (int)n;
    }
}

void Close()
{
    if (g_handle) { if (g_pulse) g_paFree(g_handle); else g_alsaClose(g_handle); }
    g_handle = nullptr;
    if (g_lib) dlclose(g_lib);
    g_lib = nullptr;
}

} // namespace AudioDevice
} // namespace BE
