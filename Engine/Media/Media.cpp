// Media.cpp - see Media.h.
#include "Media/Media.h"
#include "Core/Files.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include "Project/Project.h"
#include <filesystem>
#include <fstream>
#include <climits>
#include <sstream>
#include <unordered_map>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <chrono>
#if defined(__ANDROID__)
#include "Platform/Android/AndroidMedia.h"   // no ffmpeg on a phone: Android's own decoders
#endif

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#include "stb/stb_image.h"            // the implementation is compiled in Graphics/Texture.cpp
#pragma GCC diagnostic pop

namespace BE {
namespace Media {
namespace fs = std::filesystem;

static std::string Ext(const std::string& p)
{
    std::string e = fs::path(p).extension().string();
    for (auto& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

bool IsAudioFile(const std::string& p)
{
    static const char* e[] = { ".wav", ".ogg", ".mp3", ".flac", ".m4a", ".aac", ".opus", ".wma", ".aiff" };
    std::string x = Ext(p); for (auto* s : e) if (x == s) return true; return false;
}
bool IsVideoFile(const std::string& p)
{
    static const char* e[] = { ".mp4", ".webm", ".mkv", ".mov", ".avi", ".m4v", ".ogv", ".mpg", ".mpeg", ".wmv", ".flv" };
    std::string x = Ext(p); for (auto* s : e) if (x == s) return true; return false;
}
bool IsGif(const std::string& p) { return Ext(p) == ".gif"; }
const char* AudioExtensions()     { return ".wav;.ogg;.mp3;.flac;.m4a;.aac;.opus;.wma;.aiff"; }
const char* AnimationExtensions() { return ".gif;.mp4;.webm;.mkv;.mov;.avi;.m4v;.ogv;.mpg;.mpeg;.wmv;.flv"; }

// ffmpeg / ffprobe: next to the program first (the editor: make puts them there; a built game: the Build window does),
// then the engine's own in ThirdParty/ffmpeg/bin, then an installed one.
static std::string FfTool(const char* name)
{
    std::error_code ec;
#if defined(_WIN32)
    const std::string exe = std::string(name) + ".exe", engineBin = "/ThirdParty/ffmpeg/bin/windows-x64/";
#else
    const std::string exe = name, engineBin = "/ThirdParty/ffmpeg/bin/linux-x64/";
#endif
    for (const std::string& p : { Platform::ExecutableDirectory() + "/" + exe, Project::EngineDirectory() + engineBin + exe })
        if (fs::is_regular_file(p, ec)) return Platform::QuoteArg(p);
    std::string found = Platform::FindProgram(name);
    return found.empty() ? std::string() : Platform::QuoteArg(found);
}
static std::string Ffmpeg()  { return FfTool("ffmpeg"); }
// The input as a plain local file: ffmpeg would otherwise also accept "http://...", "concat:a|b" and
// playlists that pull in other files / web addresses - not something a scene should be able to ask for.
static std::string InputArgs(const std::string& path)
{
    return "-protocol_whitelist file -i " + Platform::QuoteArg("file:" + Files::RealPath(path));   // archive -> in-memory file
}
static std::string Ffprobe() { return FfTool("ffprobe"); }

bool FfmpegAvailable()
{
#if defined(__ANDROID__)
    return true;                      // Android decodes with its own decoders (AndroidMedia), no ffmpeg needed
#endif
    static int state = -1;
    if (state < 0) {
        std::string out;
        state = !Ffmpeg().empty() && !Ffprobe().empty() &&
                Platform::RunCommand(Ffmpeg() + " -version", out) == 0 && out.find("ffmpeg") != std::string::npos ? 1 : 0;
    }
    return state == 1;
}
const char* FfmpegHelp()
{
    return "ffmpeg wasn't found - it's needed for videos and for sounds other than WAV. It's looked for next to this "
           "program first: build the engine's own with ThirdParty/ffmpeg/build.sh (make then copies it into build/ and the "
           "Build window ships it with games), or install it: sudo apt install ffmpeg / sudo pacman -S ffmpeg.";
}

static fs::file_time_type FileTime(const std::string& p) { std::error_code ec; auto t = fs::last_write_time(p, ec); return ec ? fs::file_time_type::min() : t; }

// ================================ WAV =========================================
static uint32_t U32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t U16(const unsigned char* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

// Any rate / channel count -> 48 kHz stereo (linear resampling)
static std::vector<float> ToEngineFormat(const std::vector<float>& in, int channels, int rate)
{
    size_t frames = in.size() / (size_t)std::max(1, channels);
    std::vector<float> stereo(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        float l = in[i * channels], r = channels > 1 ? in[i * channels + 1] : l;
        stereo[i * 2] = l; stereo[i * 2 + 1] = r;
    }
    if (rate == kAudioRate || rate <= 0) return stereo;
    double step = (double)rate / kAudioRate;
    size_t outFrames = (size_t)((double)frames / step);
    std::vector<float> out(outFrames * 2);
    for (size_t i = 0; i < outFrames; ++i) {
        double src = i * step;
        size_t a = (size_t)src, b = std::min(a + 1, frames - 1);
        float t = (float)(src - (double)a);
        out[i * 2]     = stereo[a * 2]     + (stereo[b * 2]     - stereo[a * 2])     * t;
        out[i * 2 + 1] = stereo[a * 2 + 1] + (stereo[b * 2 + 1] - stereo[a * 2 + 1]) * t;
    }
    return out;
}

static bool LoadWav(const std::string& path, SoundClip& clip, std::string& error, int* rateOut = nullptr, int* chOut = nullptr)
{
    std::string inText_;   // the game archive first (built games), then the disk
    Files::ReadAll(path, inText_);
    std::istringstream in(inText_);
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (d.size() < 12 || memcmp(d.data(), "RIFF", 4) || memcmp(d.data() + 8, "WAVE", 4)) { error = "not a WAV file"; return false; }
    int format = 0, channels = 0, rate = 0, bits = 0;
    const unsigned char* data = nullptr; size_t dataSize = 0;
    for (size_t p = 12; p + 8 <= d.size();) {
        size_t size = U32(&d[p + 4]);
        size_t body = std::min(size, d.size() - p - 8);                  // what's really in the file
        if (!memcmp(&d[p], "fmt ", 4) && body >= 16) {
            format = U16(&d[p + 8]); channels = U16(&d[p + 10]); rate = (int)U32(&d[p + 12]); bits = U16(&d[p + 22]);
            if (format == 0xFFFE && body >= 26) format = U16(&d[p + 32]);    // WAVE_FORMAT_EXTENSIBLE (sub-format)
        } else if (!memcmp(&d[p], "data", 4) && body > 0) {
            data = d.data() + p + 8; dataSize = body;
        }
        p += 8 + body + (body & 1);
    }
    if (!data || channels <= 0) { error = "WAV file has no sound data"; return false; }
    // a damaged or hostile file could claim 1 sample per second (-> a huge resampled sound) or 65535 channels
    if (rate < 1000 || rate > 768000) { error = "WAV sample rate " + std::to_string(rate) + " Hz isn't supported"; return false; }
    if (channels > 32) { error = "WAV files with more than 32 channels aren't supported"; return false; }
    if (!(format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) && !(format == 3 && bits == 32)) {
        error = "unsupported WAV encoding (use 8/16/24/32-bit PCM or 32-bit float)"; return false;
    }
    size_t bytes = (size_t)bits / 8, count = dataSize / bytes;
    std::vector<float> samples(count);
    for (size_t i = 0; i < count; ++i) {
        const unsigned char* s = data + i * bytes;
        if (format == 3) { float f; memcpy(&f, s, 4); samples[i] = f; }
        else if (bits == 8)  samples[i] = ((int)s[0] - 128) / 128.0f;
        else if (bits == 16) samples[i] = (int16_t)U16(s) / 32768.0f;
        else if (bits == 24) samples[i] = (int32_t)((s[0] << 8) | (s[1] << 16) | ((uint32_t)s[2] << 24)) / 2147483648.0f;
        else                 samples[i] = (int32_t)U32(s) / 2147483648.0f;
    }
    clip.samples = ToEngineFormat(samples, channels, rate);
    if (rateOut) *rateOut = rate;
    if (chOut) *chOut = channels;
    return true;
}

// ================================ probing =====================================
Info Probe(const std::string& path)
{
    static std::unordered_map<std::string, std::pair<fs::file_time_type, Info>> cache;
    auto t = FileTime(path);
    auto it = cache.find(path);
    if (it != cache.end() && it->second.first == t) return it->second.second;

    Info info;
    if (IsGif(path)) {
        std::string err;
        if (auto gif = LoadGif(path, err)) {
            info.ok = info.hasVideo = info.isGif = true;
            info.width = gif->width; info.height = gif->height;
            info.frames = (int)gif->frameEnd.size();
            info.duration = gif->Duration();
            info.fps = info.duration > 0 ? info.frames / info.duration : 0;
        } else info.error = err;
    } else if (Ext(path) == ".wav") {
        SoundClip c; int rate = 0, ch = 0;
        if (LoadWav(path, c, info.error, &rate, &ch)) { info.ok = info.hasAudio = true; info.duration = c.Seconds(); info.sampleRate = rate; info.channels = ch; }
#if defined(__ANDROID__)
    } else {
        AndroidMedia::ProbeInfo a;
        if (AndroidMedia::Probe(path, a, info.error)) {
            info.ok = true;
            info.hasVideo = a.hasVideo; info.hasAudio = a.hasAudio;
            info.width = a.width; info.height = a.height; info.fps = a.fps; info.duration = a.duration;
            info.sampleRate = a.sampleRate; info.channels = a.channels;
            info.frames = a.fps > 0 ? (int)(a.duration * a.fps) : 0;
        }
#else
    } else if (!FfmpegAvailable()) {
        info.error = FfmpegHelp();
    } else {
        std::string out;
        Platform::RunCommand(Ffprobe() + " -v error -show_entries stream=codec_type,width,height,avg_frame_rate,sample_rate,channels,nb_frames:format=duration"
                             " -of default=noprint_wrappers=1 -protocol_whitelist file " + Platform::QuoteArg("file:" + Files::RealPath(path)), out);
        std::istringstream lines(out);
        std::string line, kind;
        while (std::getline(lines, line)) {
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            if (!v.empty() && v.back() == '\r') v.pop_back();
            if (k == "codec_type") { kind = v; if (v == "video") info.hasVideo = true; if (v == "audio") info.hasAudio = true; }
            else if (kind == "video" && k == "width")  info.width = atoi(v.c_str());
            else if (kind == "video" && k == "height") info.height = atoi(v.c_str());
            else if (kind == "video" && k == "nb_frames") info.frames = atoi(v.c_str());
            else if (kind == "video" && k == "avg_frame_rate") { int a = 0, b = 1; if (sscanf(v.c_str(), "%d/%d", &a, &b) == 2 && b) info.fps = (double)a / b; }
            else if (kind == "audio" && k == "sample_rate") info.sampleRate = atoi(v.c_str());
            else if (kind == "audio" && k == "channels") info.channels = atoi(v.c_str());
            else if (k == "duration") info.duration = atof(v.c_str());
        }
        info.ok = info.hasVideo || info.hasAudio;
        if (!info.ok) info.error = "ffprobe couldn't read it";
        if (info.hasVideo && info.fps <= 0) info.fps = 30.0;
#endif
    }
    cache[path] = { t, info };
    return info;
}

// ============================== whole sounds ===================================
std::shared_ptr<SoundClip> LoadClip(const std::string& path, std::string& error)
{
    static std::unordered_map<std::string, std::pair<fs::file_time_type, std::shared_ptr<SoundClip>>> cache;
    auto t = FileTime(path);
    auto it = cache.find(path);
    if (it != cache.end() && it->second.first == t) return it->second.second;

    auto clip = std::make_shared<SoundClip>();
    if (Ext(path) == ".wav") {
        if (!LoadWav(path, *clip, error)) return nullptr;
    } else {
#if defined(__ANDROID__)
        AndroidMedia::AudioReader reader;
        if (!reader.Open(path, error)) return nullptr;
        std::vector<float> all;
        while (reader.Read(all)) {}
        clip->samples = ToEngineFormat(all, reader.Channels(), reader.Rate());
        if (clip->samples.empty()) { error = "no sound in that file"; return nullptr; }
#else
        if (!FfmpegAvailable()) { error = FfmpegHelp(); return nullptr; }
        FILE* pipe = Platform::OpenReadPipe(Ffmpeg() + " -v error " + InputArgs(path) + " -vn -f s16le -ac 2 -ar 48000 -");
        if (!pipe) { error = "couldn't start ffmpeg"; return nullptr; }
        std::vector<int16_t> buf(8192);
        size_t n;
        while ((n = fread(buf.data(), 2, buf.size(), pipe)) > 0)
            for (size_t i = 0; i < n; ++i) clip->samples.push_back(buf[i] / 32768.0f);
        Platform::ClosePipe(pipe);
        if (clip->samples.empty()) { error = "no sound in that file"; return nullptr; }
#endif
    }
    Log::Info("Loaded sound %s (%.1f s)", path.c_str(), clip->Seconds());
    cache[path] = { t, clip };
    return clip;
}

// ============================== streamed sound =================================
namespace {
class DecodingStream : public AudioStream {
public:
    DecodingStream(std::string command, std::shared_ptr<SoundClip> wavLoop, bool loop)
        : m_command(std::move(command)), m_wav(std::move(wavLoop)), m_loop(loop) { m_thread = std::thread([this] { Run(); }); }
    ~DecodingStream() override { m_stop = true; if (m_thread.joinable()) m_thread.join(); }
private:
    void WaitForRoom(size_t frames) { while (!m_stop && FreeSpace() < frames) std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
    void Run()
    {
        const size_t chunk = 2048;
        if (m_wav) {                                   // WAV: already decoded, feed it in pieces
            size_t pos = 0, frames = m_wav->Frames();
            while (!m_stop && frames) {
                WaitForRoom(chunk);
                size_t n = std::min(chunk, frames - pos);
                Push(&m_wav->samples[pos * 2], n);
                pos += n;
                if (pos >= frames) { if (m_loop) pos = 0; else break; }
            }
            Finish();
            return;
        }
#if defined(__ANDROID__)
        {   // m_command is the file here: Android's decoder, then any rate / channels -> 48 kHz stereo as it goes
            AndroidMedia::AudioReader reader;
            std::string error;
            if (!reader.Open(m_command, error)) { Log::Warn("Sound %s: %s", m_command.c_str(), error.c_str()); Finish(); return; }
            std::vector<float> in, out;
            double pos = 0.0;                          // resampling position (0 = the last frame of the previous piece)
            float prev[2] = { 0, 0 };
            bool havePrev = false;
            while (!m_stop) {
                in.clear();
                if (!reader.Read(in)) {
                    if (m_loop) { reader.Rewind(); continue; }
                    break;
                }
                int ch = std::max(1, reader.Channels());
                size_t n = in.size() / (size_t)ch;
                if (n == 0) continue;
                std::vector<float> f;                  // stereo frames, the previous piece's last one first
                f.reserve((n + 1) * 2);
                if (havePrev) { f.push_back(prev[0]); f.push_back(prev[1]); }
                for (size_t i = 0; i < n; ++i) { float l = in[i * ch]; f.push_back(l); f.push_back(ch > 1 ? in[i * ch + 1] : l); }
                size_t m = f.size() / 2;
                double step = reader.Rate() > 0 ? (double)reader.Rate() / kAudioRate : 1.0;
                out.clear();
                for (; pos + 1.0 < (double)m; pos += step) {
                    size_t a = (size_t)pos;
                    float t = (float)(pos - (double)a);
                    out.push_back(f[a * 2]     + (f[a * 2 + 2] - f[a * 2])     * t);
                    out.push_back(f[a * 2 + 1] + (f[a * 2 + 3] - f[a * 2 + 1]) * t);
                }
                pos -= (double)(m - 1);
                prev[0] = f[(m - 1) * 2]; prev[1] = f[(m - 1) * 2 + 1]; havePrev = true;
                for (size_t done = 0, frames = out.size() / 2; done < frames && !m_stop;) {
                    size_t piece = std::min(chunk, frames - done);
                    WaitForRoom(piece);
                    if (m_stop) break;
                    Push(&out[done * 2], piece);
                    done += piece;
                }
            }
            Finish();
            return;
        }
#endif
        FILE* pipe = Platform::OpenReadPipe(m_command);
        if (!pipe) { Finish(); return; }
        std::vector<int16_t> raw(chunk * 2);
        std::vector<float> f(chunk * 2);
        while (!m_stop) {
            WaitForRoom(chunk);
            if (m_stop) break;
            size_t n = fread(raw.data(), 4, chunk, pipe);   // 4 bytes = one stereo frame
            if (n == 0) break;
            for (size_t i = 0; i < n * 2; ++i) f[i] = raw[i] / 32768.0f;
            Push(f.data(), n);
        }
        Platform::ClosePipe(pipe);                     // ffmpeg stops when its output closes
        Finish();
    }
    std::string m_command;
    std::shared_ptr<SoundClip> m_wav;
    bool m_loop;
    std::atomic<bool> m_stop { false };
    std::thread m_thread;
};
}

std::shared_ptr<AudioStream> OpenAudioStream(const std::string& path, bool loop, std::string& error)
{
    if (Ext(path) == ".wav") {
        auto clip = LoadClip(path, error);
        if (!clip) return nullptr;
        return std::make_shared<DecodingStream>("", clip, loop);
    }
#if defined(__ANDROID__)
    return std::make_shared<DecodingStream>(path, nullptr, loop);                // (decoded by AndroidMedia)
#else
    if (!FfmpegAvailable()) { error = FfmpegHelp(); return nullptr; }
    std::string cmd = Ffmpeg() + " -v fatal " + (loop ? "-stream_loop -1 " : "") + InputArgs(path) + " -vn -f s16le -ac 2 -ar 48000 -";
    return std::make_shared<DecodingStream>(cmd, nullptr, loop);
#endif
}

// ================================= video =======================================
VideoDecoder::~VideoDecoder() { Close(); }

bool VideoDecoder::Open(const std::string& path, int w, int h, double fps, bool loop, std::string& error)
{
    Close();
    if (!FfmpegAvailable()) { error = FfmpegHelp(); return false; }
    // a video claiming e.g. 100000 x 100000 pixels would need 40 GB per frame: keep its shape, at most 8K
    const int maxSide = 8192;
    if (w <= 0 || h <= 0) { w = 640; h = 360; }
    if (w > maxSide || h > maxSide) {
        double scale = std::min((double)maxSide / w, (double)maxSide / h);
        w = std::max(2, (int)(w * scale)); h = std::max(2, (int)(h * scale));
    }
    m_w = std::max(2, w & ~1); m_h = std::max(2, h & ~1);
    m_fps = fps > 0 ? fps : 30.0;
    char vf[96];
    snprintf(vf, sizeof(vf), "scale=%d:%d,vflip", m_w, m_h);       // vflip: OpenGL wants the bottom row first
#if defined(__ANDROID__)
    m_command = path;                                              // Android: decoded by AndroidMedia (see Run)
    (void)vf;
#else
    m_command = Ffmpeg() + " -v fatal " + (loop ? "-stream_loop -1 " : "") + InputArgs(path) +
                " -an -vf " + vf + " -f rawvideo -pix_fmt rgba -";
#endif
    m_loop = loop;
    m_stop = false; m_ended = false;
    m_queue.clear();
    m_thread = std::thread([this] { Run(); });
    return true;
}

void VideoDecoder::Close()
{
    m_stop = true;
    if (m_thread.joinable()) m_thread.join();
    m_queue.clear();
}

void VideoDecoder::Run()
{
    const size_t maxQueued = 6;
#if defined(__ANDROID__)
    {
        AndroidMedia::VideoReader reader;
        std::string error;
        if (!reader.Open(m_command, m_w, m_h, error)) { Log::Warn("Video %s: %s", m_command.c_str(), error.c_str()); m_ended = true; return; }
        std::vector<unsigned char> frame;
        double offset = 0.0, last = 0.0, pts = 0.0;    // offset: the lengths of the times it already played (looping)
        while (!m_stop) {
            if (!reader.Next(frame, pts)) {
                if (!m_loop) break;
                offset += std::max(reader.Duration(), last + 1.0 / m_fps);
                last = 0.0;
                reader.Rewind();
                continue;
            }
            last = pts;
            for (;;) {                                 // wait for room in the queue
                { std::lock_guard<std::mutex> g(m_lock); if (m_queue.size() < maxQueued) break; }
                if (m_stop) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            if (m_stop) break;
            std::lock_guard<std::mutex> g(m_lock);
            m_queue.push_back({ offset + pts, frame });
        }
        m_ended = true;
        return;
    }
#endif
    FILE* pipe = Platform::OpenReadPipe(m_command);
    if (!pipe) { m_ended = true; return; }
    const size_t bytes = (size_t)m_w * m_h * 4;
    long long index = 0;
    std::vector<unsigned char> frame(bytes);
    while (!m_stop) {
        size_t got = 0;
        while (got < bytes) { size_t n = fread(frame.data() + got, 1, bytes - got, pipe); if (n == 0) break; got += n; }
        if (got < bytes) break;                               // end of the video
        for (;;) {                                            // wait for room in the queue
            { std::lock_guard<std::mutex> g(m_lock); if (m_queue.size() < maxQueued) break; }
            if (m_stop) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (m_stop) break;
        std::lock_guard<std::mutex> g(m_lock);
        m_queue.push_back({ (double)index++ / m_fps, frame });
    }
    Platform::ClosePipe(pipe);
    m_ended = true;
}

bool VideoDecoder::FrameAt(double seconds, std::vector<unsigned char>& rgba)
{
    std::lock_guard<std::mutex> g(m_lock);
    bool got = false;
    size_t take = 0;
    while (take < m_queue.size() && m_queue[take].time <= seconds) ++take;    // every frame that is due
    if (take > 0) {
        rgba.swap(m_queue[take - 1].rgba);                                       // the newest one; older ones are skipped
        m_queue.erase(m_queue.begin(), m_queue.begin() + (long)take);
        got = true;
    }
    return got;
}

// ================================= GIF =========================================
int GifAnimation::FrameAt(double s, bool loop) const
{
    if (frameEnd.empty()) return 0;
    double d = Duration();
    if (loop && d > 0) s = std::fmod(s, d);
    for (size_t i = 0; i < frameEnd.size(); ++i) if (s < frameEnd[i]) return (int)i;
    return (int)frameEnd.size() - 1;
}

std::shared_ptr<GifAnimation> LoadGif(const std::string& path, std::string& error)
{
    static std::unordered_map<std::string, std::pair<fs::file_time_type, std::shared_ptr<GifAnimation>>> cache;
    auto t = FileTime(path);
    auto it = cache.find(path);
    if (it != cache.end() && it->second.first == t) return it->second.second;

    std::string inText_;   // the game archive first (built games), then the disk
    Files::ReadAll(path, inText_);
    std::istringstream in(inText_);
    std::vector<unsigned char> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (file.empty()) { error = "can't read " + path; return nullptr; }
    if (file.size() > (size_t)INT_MAX) { error = "GIF is too big"; return nullptr; }
    int* delays = nullptr; int w = 0, h = 0, frames = 0, comp = 0;
    stbi_set_flip_vertically_on_load(1);
    unsigned char* pixels = stbi_load_gif_from_memory(file.data(), (int)file.size(), &delays, &w, &h, &frames, &comp, 4);
    if (!pixels) { error = std::string("not a GIF: ") + stbi_failure_reason(); return nullptr; }
    auto gif = std::make_shared<GifAnimation>();
    gif->width = w; gif->height = h;
    if (w <= 0 || h <= 0 || frames <= 0) { stbi_image_free(pixels); if (delays) stbi_image_free(delays); error = "empty GIF"; return nullptr; }
    gif->pixels.assign(pixels, pixels + (size_t)w * h * 4 * (size_t)frames);
    double end = 0;
    for (int i = 0; i < frames; ++i) {
        int ms = delays ? delays[i] : 100;
        if (ms <= 10) ms = 100;                     // browsers treat 0-10 ms as 100 ms too
        end += ms / 1000.0;
        gif->frameEnd.push_back(end);
    }
    stbi_image_free(pixels);
    if (delays) stbi_image_free(delays);
    cache[path] = { t, gif };
    return gif;
}

} // namespace Media
} // namespace BE
