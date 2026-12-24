// Audio.cpp - the mixer. A thread mixes every playing voice into small blocks and
// hands them to the sound device (see Audio.h).
#include "Audio/Audio.h"
#include "Core/Log.h"
#include <thread>
#include <atomic>
#include <mutex>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <cstdlib>

namespace BE {

// ================================ AudioStream ===================================
AudioStream::AudioStream(size_t capacityFrames) : m_ring(capacityFrames * 2, 0.0f) {}

size_t AudioStream::Push(const float* in, size_t frames)
{
    std::lock_guard<std::mutex> g(m_lock);
    size_t cap = m_ring.size() / 2;
    size_t n = std::min(frames, cap - m_count);
    for (size_t i = 0; i < n; ++i) {
        size_t w = (m_read + m_count + i) % cap;
        m_ring[w * 2] = in[i * 2];
        m_ring[w * 2 + 1] = in[i * 2 + 1];
    }
    m_count += n;
    return n;
}

size_t AudioStream::Pop(float* out, size_t frames)
{
    std::lock_guard<std::mutex> g(m_lock);
    size_t cap = m_ring.size() / 2;
    size_t n = std::min(frames, m_count);
    for (size_t i = 0; i < n; ++i) {
        size_t r = (m_read + i) % cap;
        out[i * 2] = m_ring[r * 2];
        out[i * 2 + 1] = m_ring[r * 2 + 1];
    }
    m_read = (m_read + n) % cap;
    m_count -= n;
    return n;
}

size_t AudioStream::FreeSpace() const { std::lock_guard<std::mutex> g(m_lock); return m_ring.size() / 2 - m_count; }
size_t AudioStream::Available() const { std::lock_guard<std::mutex> g(m_lock); return m_count; }
void   AudioStream::Clear()           { std::lock_guard<std::mutex> g(m_lock); m_read = m_count = 0; }

// ================================== mixer =======================================
namespace Audio {
namespace {
struct Voice {
    std::shared_ptr<SoundClip>   clip;
    std::shared_ptr<AudioStream> stream;
    size_t position = 0;       // frames played
    float  volume = 1.0f, pan = 0.0f;
    bool   loop = false, paused = false, done = false;
};
std::mutex                         g_lock;
std::unordered_map<VoiceId, Voice> g_voices;
VoiceId                            g_nextId = 1;
std::thread                        g_thread;
std::atomic<bool>                  g_running { false }, g_paused { false };
std::atomic<float>                 g_master { 1.0f };
std::string                        g_device = "starting";     // (under g_deviceLock: the mixer thread sets it)
std::mutex                         g_deviceLock;
bool                               g_haveDevice = false;       // (the mixer thread's own, once it has opened the device)
std::atomic<bool>                  g_opening { false };        // the mixer thread is still connecting to the sound server

constexpr int kBlock = 512;        // frames per mix (~10 ms)

void MixLoop()
{
    // The sound device opens here, on the mixer's own thread: connecting to the sound server (PulseAudio / PipeWire,
    // ALSA) can take a while or get stuck, and the game must never wait for it - sounds played meanwhile just start
    // a moment later.
    {
        std::string name;
        bool ok = AudioDevice::Open(kAudioRate, 2, name);
        g_opening = false;
        g_haveDevice = ok;
        std::lock_guard<std::mutex> g(g_deviceLock);
        g_device = ok ? name : "none (silent)";
        Log::Info("Audio: %s", g_device.c_str());
    }
    std::vector<float> mix(kBlock * 2), tmp(kBlock * 2);
    std::vector<short> out(kBlock * 2);
    auto next = std::chrono::steady_clock::now();
    while (g_running) {
        std::fill(mix.begin(), mix.end(), 0.0f);
        if (!g_paused) {
            std::lock_guard<std::mutex> g(g_lock);
            for (auto& kv : g_voices) {
                Voice& v = kv.second;
                if (v.paused || v.done) continue;
                float l = v.volume * std::min(1.0f, 1.0f - v.pan), r = v.volume * std::min(1.0f, 1.0f + v.pan);
                size_t got = 0;
                if (v.clip) {
                    size_t frames = v.clip->Frames();
                    while (got < (size_t)kBlock && frames > 0) {
                        if (v.position >= frames) { if (v.loop) v.position = 0; else { v.done = true; break; } }
                        size_t n = std::min((size_t)kBlock - got, frames - v.position);
                        const float* src = &v.clip->samples[v.position * 2];
                        for (size_t i = 0; i < n; ++i) { mix[(got + i) * 2] += src[i * 2] * l; mix[(got + i) * 2 + 1] += src[i * 2 + 1] * r; }
                        got += n; v.position += n;
                    }
                    if (frames == 0) v.done = true;
                } else if (v.stream) {
                    got = v.stream->Pop(tmp.data(), kBlock);
                    for (size_t i = 0; i < got; ++i) { mix[i * 2] += tmp[i * 2] * l; mix[i * 2 + 1] += tmp[i * 2 + 1] * r; }
                    v.position += got;
                    if (v.stream->Finished()) v.done = true;
                }
            }
        }
        float master = g_master;
        for (int i = 0; i < kBlock * 2; ++i) {
            float s = std::max(-1.0f, std::min(1.0f, mix[(size_t)i] * master));
            out[(size_t)i] = (short)(s * 32767.0f);
        }
        if (g_haveDevice) {
            AudioDevice::Write(out.data(), kBlock);           // paces us (blocks while the device is full)
        } else {                                              // no device: keep real time anyway
            next += std::chrono::microseconds((long long)kBlock * 1000000 / kAudioRate);
            std::this_thread::sleep_until(next);
        }
    }
}
} // namespace

bool Init()
{
    if (g_running) return true;
    g_running = true;
    g_opening = true;
    g_thread = std::thread(MixLoop);                                    // (it opens the device: never on this thread)
    static bool atExit = false;
    if (!atExit) { atExit = true; std::atexit([] { Shutdown(); }); }   // never leave the thread running at exit
    return true;
}

void Shutdown()
{
    if (!g_running) return;
    g_running = false;
    // still stuck connecting to the sound server: don't wait for it (closing would hang), the OS ends it with us
    for (int i = 0; i < 40 && g_opening; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(25));
    if (g_opening) { if (g_thread.joinable()) g_thread.detach(); return; }
    if (g_thread.joinable()) g_thread.join();
    if (g_haveDevice) AudioDevice::Close();
    std::lock_guard<std::mutex> g(g_lock);
    g_voices.clear();
}

const char* DeviceName()
{
    static std::string copy;                                            // (the UI thread's own copy)
    std::lock_guard<std::mutex> g(g_deviceLock);
    copy = g_device;
    return copy.c_str();
}

static VoiceId Add(Voice v)
{
    Init();
    std::lock_guard<std::mutex> g(g_lock);
    for (auto it = g_voices.begin(); it != g_voices.end();) it = it->second.done ? g_voices.erase(it) : std::next(it);   // tidy up
    VoiceId id = g_nextId++;
    g_voices[id] = std::move(v);
    return id;
}

VoiceId Play(std::shared_ptr<SoundClip> clip, float volume, bool loop)
{
    if (!clip) return 0;
    Voice v; v.clip = std::move(clip); v.volume = volume; v.loop = loop;
    return Add(std::move(v));
}

VoiceId PlayStream(std::shared_ptr<AudioStream> stream, float volume)
{
    if (!stream) return 0;
    Voice v; v.stream = std::move(stream); v.volume = volume;
    return Add(std::move(v));
}

#define BE_WITH_VOICE(id, body) { std::lock_guard<std::mutex> g(g_lock); auto it = g_voices.find(id); if (it != g_voices.end()) { Voice& v = it->second; body } }
void   Stop(VoiceId id)                   { std::lock_guard<std::mutex> g(g_lock); g_voices.erase(id); }
void   StopAll()                          { std::lock_guard<std::mutex> g(g_lock); g_voices.clear(); }
bool   IsPlaying(VoiceId id)              { bool r = false; BE_WITH_VOICE(id, r = !v.done;) return r; }
void   SetVolume(VoiceId id, float vol)   BE_WITH_VOICE(id, v.volume = std::max(0.0f, vol);)
void   SetPan(VoiceId id, float pan)      BE_WITH_VOICE(id, v.pan = std::max(-1.0f, std::min(1.0f, pan));)
void   SetVoicePaused(VoiceId id, bool p) BE_WITH_VOICE(id, v.paused = p;)
double Position(VoiceId id)               { double s = 0; BE_WITH_VOICE(id, s = (double)v.position / kAudioRate;) return s; }
void   SetPaused(bool p)                  { g_paused = p; }
void   SetMasterVolume(float vol)         { g_master = std::max(0.0f, vol); }
#undef BE_WITH_VOICE

} // namespace Audio
} // namespace BE
