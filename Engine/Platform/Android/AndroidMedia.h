// =============================================================================
//  AndroidMedia.h  -  videos and sound files (MP3, OGG, M4A, MP4 ...) on Android.
//  A phone has no ffmpeg: Android's own decoders do it (NDK media - AMediaExtractor reads the file,
//  AMediaCodec decodes, hardware where the phone has it). Used by Media.cpp on Android only.
// =============================================================================
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <memory>

struct AMediaExtractor;
struct AMediaCodec;
struct AImageReader;
struct ANativeWindow;

namespace BE {
namespace AndroidMedia {

struct Opened;                                // a file opened for Android's decoders (AndroidMedia.cpp)

struct ProbeInfo {
    bool hasVideo = false, hasAudio = false;
    int width = 0, height = 0, sampleRate = 0, channels = 0;
    double fps = 0.0, duration = 0.0;
};
bool Probe(const std::string& path, ProbeInfo& info, std::string& error);

// A file's sound, decoded piece by piece (interleaved float samples at the file's own rate / channels)
class AudioReader {
public:
    AudioReader();
    ~AudioReader();
    bool Open(const std::string& path, std::string& error);
    bool Read(std::vector<float>& out);       // appends what came out; false once it's all decoded
    void Rewind();
    int  Rate() const { return m_rate; }
    int  Channels() const { return m_channels; }
private:
    void Close();
    std::unique_ptr<Opened> m_file;
    AMediaExtractor* m_ex = nullptr;          // (m_file's)
    AMediaCodec* m_codec = nullptr;
    int m_rate = 0, m_channels = 0, m_encoding = 2;   // 2 = 16-bit, 4 = float
    int m_idle = 0;                           // Read calls in a row that got nothing
    bool m_inputDone = false, m_outputDone = false;
};

// A file's pictures, decoded one by one into RGBA of the asked size (bottom row first, like OpenGL)
class VideoReader {
public:
    VideoReader();
    ~VideoReader();
    bool Open(const std::string& path, int outW, int outH, std::string& error);
    bool Next(std::vector<unsigned char>& rgba, double& seconds);   // false at the end of the video
    void Rewind();
    double Duration() const { return m_duration; }
private:
    void Close();
    bool Feed();                               // one compressed piece into the decoder
    std::unique_ptr<Opened> m_file;
    AMediaExtractor* m_ex = nullptr;          // (m_file's)
    AMediaCodec* m_codec = nullptr;
    AImageReader* m_reader = nullptr;          // decoder -> YUV pictures with known layout (null: buffers instead)
    ANativeWindow* m_window = nullptr;
    int m_outW = 0, m_outH = 0;
    int m_w = 0, m_h = 0;                      // the video's size (as stored)
    int m_rotation = 0;                        // its rotation note: 90 = filmed holding the phone upright
    int m_colorFormat = 21, m_stride = 0, m_sliceHeight = 0, m_cropL = 0, m_cropT = 0, m_cropR = -1, m_cropB = -1;
    double m_duration = 0.0;
    bool m_inputDone = false, m_outputDone = false;
};

} // namespace AndroidMedia
} // namespace BE
