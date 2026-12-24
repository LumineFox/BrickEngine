// =============================================================================
//  Audio.h  -  the engine's sound output: a mixer that plays many sounds at once.
//
//  Sounds are 48 kHz stereo. Two kinds of sources:
//    SoundClip     a whole sound in memory (short effects)            -> Audio::Play
//    AudioStream   decoded a bit at a time (music, a video's sound)   -> Audio::PlayStream
//  Loading / decoding files: see Media/Media.h.
//
//  Where the sound goes is OS-specific (Platform/Linux/LinuxAudio.cpp: PipeWire/
//  PulseAudio, then ALSA; Platform/Windows/WindowsAudio.cpp: waveOut). With no
//  sound device everything still works, silently.
// =============================================================================
#pragma once
#include <memory>
#include <vector>
#include <mutex>
#include <atomic>
#include <string>

namespace BE {

constexpr int kAudioRate = 48000;     // frames per second (every sound is converted to this)

struct SoundClip {
    std::vector<float> samples;       // interleaved stereo: L R L R ...
    size_t Frames() const { return samples.size() / 2; }
    double Seconds() const { return (double)Frames() / kAudioRate; }
};

// A sound that arrives over time (filled by a decoder thread, emptied by the mixer)
class AudioStream {
public:
    explicit AudioStream(size_t capacityFrames = kAudioRate * 2);
    virtual ~AudioStream();   // defined in the engine: one type info for engine and game code (Android)
    size_t Push(const float* stereo, size_t frames);   // producer: returns frames written (may be fewer if full)
    size_t Pop(float* stereo, size_t frames);          // mixer: returns frames read
    size_t FreeSpace() const;
    void   Finish() { m_finished = true; }             // no more data will come
    bool   Finished() const { return m_finished && Available() == 0; }
    size_t Available() const;
    void   Clear();
private:
    mutable std::mutex m_lock;
    std::vector<float> m_ring;
    size_t m_read = 0, m_count = 0;    // in frames
    std::atomic<bool> m_finished { false };
};

namespace Audio {
    using VoiceId = int;               // 0 = nothing

    bool Init();                       // starts the mixer (called automatically on first Play)
    void Shutdown();
    const char* DeviceName();          // "PipeWire/PulseAudio", "ALSA", "waveOut", "none (silent)"

    VoiceId Play(std::shared_ptr<SoundClip> clip, float volume = 1.0f, bool loop = false);
    VoiceId PlayStream(std::shared_ptr<AudioStream> stream, float volume = 1.0f);
    void    Stop(VoiceId id);
    void    StopAll();
    bool    IsPlaying(VoiceId id);
    void    SetVolume(VoiceId id, float volume);
    void    SetPan(VoiceId id, float pan);              // -1 left .. 1 right
    void    SetVoicePaused(VoiceId id, bool paused);
    double  Position(VoiceId id);                       // seconds played so far

    void    SetPaused(bool paused);                     // everything (the game is paused)
    void    SetMasterVolume(float volume);
}

// ---- implemented per OS (Platform/<OS>/<OS>Audio.cpp) ----
namespace AudioDevice {
    bool        Open(int rate, int channels, std::string& name);   // false = no device (silent)
    void        Write(const short* interleaved, int frames);       // blocks until there's room
    void        Close();
}

} // namespace BE
