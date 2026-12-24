// AndroidAudio.cpp - sound output on Android through AAudio (Android 8+), 16-bit stereo.
// Write() blocks until the device has room, which paces the engine's mixer thread (as on Linux).
#if defined(__ANDROID__)
#include "Audio/Audio.h"
#include <aaudio/AAudio.h>

namespace BE {
namespace AudioDevice {

static AAudioStream* g_stream = nullptr;
static int g_channels = 2;

bool Open(int rate, int channels, std::string& name)
{
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) return false;
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(builder, channels);
    AAudioStreamBuilder_setSampleRate(builder, rate);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    aaudio_result_t r = AAudioStreamBuilder_openStream(builder, &g_stream);
    AAudioStreamBuilder_delete(builder);
    if (r != AAUDIO_OK || !g_stream) { g_stream = nullptr; return false; }
    if (AAudioStream_requestStart(g_stream) != AAUDIO_OK) { AAudioStream_close(g_stream); g_stream = nullptr; return false; }
    g_channels = channels;
    name = "AAudio";
    return true;
}

void Write(const short* data, int frames)
{
    while (g_stream && frames > 0) {
        aaudio_result_t n = AAudioStream_write(g_stream, data, frames, 100 * 1000 * 1000 /* ns */);
        if (n < 0) {
            if (n == AAUDIO_ERROR_DISCONNECTED) {         // headphones pulled out etc.: a fresh stream next time
                AAudioStream_close(g_stream);
                g_stream = nullptr;
            }
            return;
        }
        data += n * g_channels;
        frames -= n;
    }
}

void Close()
{
    if (g_stream) { AAudioStream_requestStop(g_stream); AAudioStream_close(g_stream); }
    g_stream = nullptr;
}

} // namespace AudioDevice
} // namespace BE
#endif
