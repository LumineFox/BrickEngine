// =============================================================================
//  Media.h  -  reading sound, video and animated GIF files.
//
//    WAV                      read directly
//    GIF (animated)           read directly (all frames, with their delays)
//    MP3 OGG FLAC M4A OPUS... and every video (MP4 WEBM MKV MOV AVI ...)
//                             decoded by ffmpeg (the engine's own, next to the editor / game)
//                             - on Android by the phone's own decoders instead (Platform/Android/AndroidMedia)
//
//  Used by the Animated Texture and Sound components (Plugins/Media).
// =============================================================================
#pragma once
#include "Audio/Audio.h"
#include <string>
#include <vector>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>

namespace BE {
namespace Media {

bool IsAudioFile(const std::string& path);
bool IsVideoFile(const std::string& path);
bool IsGif(const std::string& path);
const char* AudioExtensions();             // for file pickers
const char* AnimationExtensions();         // videos + .gif

bool FfmpegAvailable();                    // checked once
const char* FfmpegHelp();                  // how to install it

struct Info {
    bool   ok = false;
    bool   hasVideo = false, hasAudio = false;
    bool   isGif = false;
    int    width = 0, height = 0, frames = 0;
    double fps = 0.0, duration = 0.0;
    int    sampleRate = 0, channels = 0;
    std::string error;
};
Info Probe(const std::string& path);       // remembered per file (until the file changes)

// A whole sound file in memory (48 kHz stereo). Shared: the same file loads once.
std::shared_ptr<SoundClip> LoadClip(const std::string& path, std::string& error);

// A sound decoded while it plays (long music, a video's soundtrack)
std::shared_ptr<AudioStream> OpenAudioStream(const std::string& path, bool loop, std::string& error);

// Video frames (RGBA, bottom row first like OpenGL) decoded on a background thread
class VideoDecoder {
public:
    ~VideoDecoder();
    bool Open(const std::string& path, int width, int height, double fps, bool loop, std::string& error);
    void Close();
    // The newest frame due at `seconds` (from the start). True if it's a new one (copied into `rgba`).
    bool FrameAt(double seconds, std::vector<unsigned char>& rgba);
    bool Ended() const { return m_ended && m_queue.empty(); }
    int  Width() const { return m_w; }
    int  Height() const { return m_h; }
private:
    void Run();
    struct Frame { double time; std::vector<unsigned char> rgba; };
    std::string m_command;                 // the ffmpeg command (Android: the file - decoded by AndroidMedia)
    bool m_loop = false;
    int m_w = 0, m_h = 0;
    double m_fps = 30.0;
    std::thread m_thread;
    std::atomic<bool> m_stop { false }, m_ended { false };
    std::mutex m_lock;
    std::vector<Frame> m_queue;
};

// An animated GIF: every frame + how long it shows
struct GifAnimation {
    int width = 0, height = 0;
    std::vector<unsigned char> pixels;     // frame after frame, RGBA, bottom row first
    std::vector<double> frameEnd;          // when each frame ends (seconds from the start)
    double Duration() const { return frameEnd.empty() ? 0.0 : frameEnd.back(); }
    int    FrameAt(double seconds, bool loop) const;
    const unsigned char* FramePixels(int i) const { return pixels.data() + (size_t)i * width * height * 4; }
};
std::shared_ptr<GifAnimation> LoadGif(const std::string& path, std::string& error);

} // namespace Media
} // namespace BE
