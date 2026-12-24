// WindowsAudio.cpp - sound output on Windows with waveOut (winmm), a few small buffers.
#include "Audio/Audio.h"
#include <windows.h>
#include <mmsystem.h>
#include <vector>

namespace BE {
namespace AudioDevice {

static HWAVEOUT g_out = nullptr;
static const int kBuffers = 4;
static WAVEHDR g_hdr[kBuffers];
static std::vector<short> g_data[kBuffers];

bool Open(int rate, int channels, std::string& name)
{
    WAVEFORMATEX f {};
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = (WORD)channels;
    f.nSamplesPerSec = (DWORD)rate;
    f.wBitsPerSample = 16;
    f.nBlockAlign = (WORD)(channels * 2);
    f.nAvgBytesPerSec = f.nSamplesPerSec * f.nBlockAlign;
    if (waveOutOpen(&g_out, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { g_out = nullptr; return false; }
    for (int i = 0; i < kBuffers; ++i) { ZeroMemory(&g_hdr[i], sizeof(WAVEHDR)); g_hdr[i].dwFlags = WHDR_DONE; }
    name = "waveOut";
    return true;
}

void Write(const short* data, int frames)
{
    if (!g_out) return;
    for (;;) {
        for (int i = 0; i < kBuffers; ++i) {
            if (!(g_hdr[i].dwFlags & WHDR_DONE)) continue;
            if (g_hdr[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(g_out, &g_hdr[i], sizeof(WAVEHDR));
            g_data[i].assign(data, data + frames * 2);
            ZeroMemory(&g_hdr[i], sizeof(WAVEHDR));
            g_hdr[i].lpData = (LPSTR)g_data[i].data();
            g_hdr[i].dwBufferLength = (DWORD)(frames * 4);
            waveOutPrepareHeader(g_out, &g_hdr[i], sizeof(WAVEHDR));
            waveOutWrite(g_out, &g_hdr[i], sizeof(WAVEHDR));
            return;
        }
        Sleep(1);       // all buffers playing: wait for one to finish
    }
}

void Close()
{
    if (!g_out) return;
    waveOutReset(g_out);
    for (int i = 0; i < kBuffers; ++i) if (g_hdr[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(g_out, &g_hdr[i], sizeof(WAVEHDR));
    waveOutClose(g_out);
    g_out = nullptr;
}

} // namespace AudioDevice
} // namespace BE
