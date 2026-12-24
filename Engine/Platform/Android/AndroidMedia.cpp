// AndroidMedia.cpp - see AndroidMedia.h. Android 11+ (API 30): NdkMediaExtractor / NdkMediaCodec / NdkImageReader.
#include "Platform/Android/AndroidMedia.h"
#include "Core/Files.h"
#include "Core/Log.h"
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaDataSource.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkImageReader.h>
#include <media/NdkImage.h>
#include <android/native_window.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <thread>
#include <chrono>
#include <memory>
#include <mutex>
#include <map>

namespace BE {
namespace AndroidMedia {

// ---- opening a file. A game's files are in its archive. Android's decoders run in a system service; they read the
//      file through a "data source" whose bytes come from here (Android 9+), so no file has to be handed over -
//      handing over a file descriptor of an in-memory file can be refused by some phones' security rules.
//      The bytes are shared: a video and its own sound track read the same copy.
struct FileBytes { std::string data; };

static std::shared_ptr<FileBytes> LoadBytes(const std::string& path, std::string& error)
{
    static std::mutex lock;
    static std::map<std::string, std::weak_ptr<FileBytes>> cache;
    std::lock_guard<std::mutex> g(lock);
    if (auto live = cache[path].lock()) return live;
    auto bytes = std::make_shared<FileBytes>();
    if (!Files::ReadAll(path, bytes->data, (size_t)1 << 31) || bytes->data.empty()) { error = "can't read " + path; return nullptr; }
    cache[path] = bytes;
    return bytes;
}

static ssize_t SourceReadAt(void* user, off64_t offset, void* buffer, size_t size)
{
    const std::string& d = static_cast<FileBytes*>(user)->data;
    if (size == 0) return 0;
    if (offset < 0 || (size_t)offset >= d.size()) return -1;                  // -1 = the end
    size_t n = std::min(size, d.size() - (size_t)offset);
    memcpy(buffer, d.data() + offset, n);
    return (ssize_t)n;
}
static ssize_t SourceSize(void* user) { return (ssize_t)static_cast<FileBytes*>(user)->data.size(); }
static void SourceClose(void*) {}

// An extractor over a file, with what it reads from (both deleted by Close: extractor first)
struct Opened { AMediaExtractor* ex = nullptr; AMediaDataSource* source = nullptr; std::shared_ptr<FileBytes> bytes; };

static void CloseOpened(Opened& o)
{
    if (o.ex) { AMediaExtractor_delete(o.ex); o.ex = nullptr; }
    if (o.source) { AMediaDataSource_delete(o.source); o.source = nullptr; }
    o.bytes.reset();
}

static bool OpenExtractor(const std::string& path, Opened& o, std::string& error)
{
    o.bytes = LoadBytes(path, error);
    if (!o.bytes) return false;
    o.source = AMediaDataSource_new();
    AMediaDataSource_setUserdata(o.source, o.bytes.get());
    AMediaDataSource_setReadAt(o.source, SourceReadAt);
    AMediaDataSource_setGetSize(o.source, SourceSize);
    AMediaDataSource_setClose(o.source, SourceClose);
    o.ex = AMediaExtractor_new();
    if (AMediaExtractor_setDataSourceCustom(o.ex, o.source) != AMEDIA_OK) {
        error = "Android can't read " + path + " (not a format this phone knows)";
        CloseOpened(o);
        return false;
    }
    return true;
}

static std::string Mime(AMediaFormat* f)
{
    const char* m = nullptr;
    return AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &m) && m ? m : "";
}

// the first track whose type starts with `kind` ("video/" / "audio/"); its format in `fmt` (caller deletes it)
static int FindTrack(AMediaExtractor* ex, const char* kind, AMediaFormat** fmt)
{
    size_t n = AMediaExtractor_getTrackCount(ex);
    for (size_t i = 0; i < n; ++i) {
        AMediaFormat* f = AMediaExtractor_getTrackFormat(ex, i);
        if (Mime(f).rfind(kind, 0) == 0) { *fmt = f; return (int)i; }
        AMediaFormat_delete(f);
    }
    return -1;
}

static int32_t I32(AMediaFormat* f, const char* key, int32_t fallback = 0) { int32_t v = 0; return AMediaFormat_getInt32(f, key, &v) ? v : fallback; }

bool Probe(const std::string& path, ProbeInfo& info, std::string& error)
{
    Opened o;
    if (!OpenExtractor(path, o, error)) return false;
    AMediaExtractor* ex = o.ex;
    size_t n = AMediaExtractor_getTrackCount(ex);
    for (size_t i = 0; i < n; ++i) {
        AMediaFormat* f = AMediaExtractor_getTrackFormat(ex, i);
        std::string mime = Mime(f);
        int64_t us = 0;
        if (AMediaFormat_getInt64(f, AMEDIAFORMAT_KEY_DURATION, &us)) info.duration = std::max(info.duration, us / 1e6);
        if (mime.rfind("video/", 0) == 0 && !info.hasVideo) {
            info.hasVideo = true;
            info.width = I32(f, AMEDIAFORMAT_KEY_WIDTH);
            info.height = I32(f, AMEDIAFORMAT_KEY_HEIGHT);
            int32_t fps = 0; float fpsF = 0;
            if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_FRAME_RATE, &fps)) info.fps = fps;
            else if (AMediaFormat_getFloat(f, AMEDIAFORMAT_KEY_FRAME_RATE, &fpsF)) info.fps = fpsF;
            int32_t rot = I32(f, "rotation-degrees");                 // filmed holding the phone upright
            if (rot == 90 || rot == 270) std::swap(info.width, info.height);
        } else if (mime.rfind("audio/", 0) == 0 && !info.hasAudio) {
            info.hasAudio = true;
            info.sampleRate = I32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE);
            info.channels = I32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT);
        }
        AMediaFormat_delete(f);
    }
    CloseOpened(o);
    if (info.hasVideo && info.fps <= 0) info.fps = 30.0;
    if (!info.hasVideo && !info.hasAudio) { error = "no picture or sound Android can read in " + path; return false; }
    return true;
}

// =================================== sound =====================================
AudioReader::AudioReader() : m_file(std::make_unique<Opened>()) {}
AudioReader::~AudioReader() { Close(); }

void AudioReader::Close()
{
    if (m_codec) { AMediaCodec_stop(m_codec); AMediaCodec_delete(m_codec); m_codec = nullptr; }
    CloseOpened(*m_file);
    m_ex = nullptr;
}

bool AudioReader::Open(const std::string& path, std::string& error)
{
    Close();
    if (!OpenExtractor(path, *m_file, error)) return false;
    m_ex = m_file->ex;
    AMediaFormat* fmt = nullptr;
    int track = FindTrack(m_ex, "audio/", &fmt);
    if (track < 0) { error = "no sound in " + path; Close(); return false; }
    AMediaExtractor_selectTrack(m_ex, track);
    m_rate = I32(fmt, AMEDIAFORMAT_KEY_SAMPLE_RATE, 48000);
    m_channels = I32(fmt, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
    std::string mime = Mime(fmt);
    m_codec = AMediaCodec_createDecoderByType(mime.c_str());
    if (!m_codec || AMediaCodec_configure(m_codec, fmt, nullptr, nullptr, 0) != AMEDIA_OK || AMediaCodec_start(m_codec) != AMEDIA_OK) {
        error = "this phone can't decode " + mime + " sound (" + path + ")";
        AMediaFormat_delete(fmt);
        Close();
        return false;
    }
    AMediaFormat_delete(fmt);
    m_inputDone = m_outputDone = false;
    m_idle = 0;
    return true;
}

void AudioReader::Rewind()
{
    if (!m_codec) return;
    AMediaExtractor_seekTo(m_ex, 0, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
    AMediaCodec_flush(m_codec);
    m_inputDone = m_outputDone = false;
    m_idle = 0;
}

bool AudioReader::Read(std::vector<float>& out)
{
    if (!m_codec || m_outputDone) return false;
    for (int tries = 0; tries < 200; ++tries) {
        if (!m_inputDone) {                                   // compressed sound in
            ssize_t in = AMediaCodec_dequeueInputBuffer(m_codec, 2000);
            if (in >= 0) {
                size_t cap = 0;
                uint8_t* buf = AMediaCodec_getInputBuffer(m_codec, (size_t)in, &cap);
                ssize_t got = AMediaExtractor_readSampleData(m_ex, buf, cap);
                if (got < 0) {
                    AMediaCodec_queueInputBuffer(m_codec, (size_t)in, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
                    m_inputDone = true;
                } else {
                    AMediaCodec_queueInputBuffer(m_codec, (size_t)in, 0, (size_t)got, (uint64_t)std::max<int64_t>(0, AMediaExtractor_getSampleTime(m_ex)), 0);
                    AMediaExtractor_advance(m_ex);
                }
            }
        }
        AMediaCodecBufferInfo info {};                        // sound out
        ssize_t o = AMediaCodec_dequeueOutputBuffer(m_codec, &info, 2000);
        if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat* f = AMediaCodec_getOutputFormat(m_codec);
            m_rate = I32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, m_rate);
            m_channels = I32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, m_channels);
            m_encoding = I32(f, AMEDIAFORMAT_KEY_PCM_ENCODING, 2);
            AMediaFormat_delete(f);
            continue;
        }
        if (o < 0) continue;                                  // nothing yet
        size_t cap = 0;
        uint8_t* buf = AMediaCodec_getOutputBuffer(m_codec, (size_t)o, &cap);
        if (buf && info.size > 0) {
            const uint8_t* p = buf + info.offset;
            if (m_encoding == 4) {                            // float
                size_t n = (size_t)info.size / 4;
                const float* s = reinterpret_cast<const float*>(p);
                out.insert(out.end(), s, s + n);
            } else {                                          // 16-bit
                size_t n = (size_t)info.size / 2;
                const int16_t* s = reinterpret_cast<const int16_t*>(p);
                for (size_t i = 0; i < n; ++i) out.push_back(s[i] / 32768.0f);
            }
        }
        AMediaCodec_releaseOutputBuffer(m_codec, (size_t)o, false);
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) { m_outputDone = true; return !out.empty(); }
        if (info.size > 0) { m_idle = 0; return true; }
    }
    // nothing this time (the decoder is busy) - ask again; a decoder that stays silent for ~8 s without saying
    // "the end" is treated as finished, so nothing waits on it forever
    if (++m_idle >= 10) { m_outputDone = true; return false; }
    return true;
}

// =================================== video =====================================
VideoReader::VideoReader() : m_file(std::make_unique<Opened>()) {}
VideoReader::~VideoReader() { Close(); }

void VideoReader::Close()
{
    if (m_codec) { AMediaCodec_stop(m_codec); AMediaCodec_delete(m_codec); m_codec = nullptr; }
    if (m_reader) { AImageReader_delete(m_reader); m_reader = nullptr; m_window = nullptr; }
    CloseOpened(*m_file);
    m_ex = nullptr;
}

bool VideoReader::Open(const std::string& path, int outW, int outH, std::string& error)
{
    Close();
    m_outW = outW; m_outH = outH;
    if (!OpenExtractor(path, *m_file, error)) return false;
    m_ex = m_file->ex;
    AMediaFormat* fmt = nullptr;
    int track = FindTrack(m_ex, "video/", &fmt);
    if (track < 0) { error = "no picture in " + path; Close(); return false; }
    AMediaExtractor_selectTrack(m_ex, track);
    m_w = I32(fmt, AMEDIAFORMAT_KEY_WIDTH);
    m_h = I32(fmt, AMEDIAFORMAT_KEY_HEIGHT);
    int64_t us = 0;
    if (AMediaFormat_getInt64(fmt, AMEDIAFORMAT_KEY_DURATION, &us)) m_duration = us / 1e6;
    m_rotation = ((I32(fmt, "rotation-degrees") % 360) + 360) % 360;
    std::string mime = Mime(fmt);

    // Pictures go to an image reader as YUV 4:2:0 with a described layout - the same on every phone. If a phone's
    // decoder can't do that, it hands over plain buffers instead (NV12 / I420, read with the stride it reports).
    if (m_w > 0 && m_h > 0 &&
        AImageReader_new(m_w, m_h, AIMAGE_FORMAT_YUV_420_888, 4, &m_reader) == AMEDIA_OK &&
        AImageReader_getWindow(m_reader, &m_window) != AMEDIA_OK) {
        AImageReader_delete(m_reader); m_reader = nullptr; m_window = nullptr;
    }
    m_codec = AMediaCodec_createDecoderByType(mime.c_str());
    bool ok = m_codec && AMediaCodec_configure(m_codec, fmt, m_window, nullptr, 0) == AMEDIA_OK;
    if (!ok && m_codec && m_reader) {                         // try again with buffers
        AImageReader_delete(m_reader); m_reader = nullptr; m_window = nullptr;
        AMediaCodec_delete(m_codec);
        m_codec = AMediaCodec_createDecoderByType(mime.c_str());
        ok = m_codec && AMediaCodec_configure(m_codec, fmt, nullptr, nullptr, 0) == AMEDIA_OK;
    }
    AMediaFormat_delete(fmt);
    if (!ok || AMediaCodec_start(m_codec) != AMEDIA_OK) {
        error = "this phone can't decode " + mime + " video (" + path + ") - H.264 (AVC) MP4 plays everywhere";
        Close();
        return false;
    }
    m_inputDone = m_outputDone = false;
    return true;
}

void VideoReader::Rewind()
{
    if (!m_codec) return;
    AMediaExtractor_seekTo(m_ex, 0, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
    AMediaCodec_flush(m_codec);
    m_inputDone = m_outputDone = false;
}

bool VideoReader::Feed()
{
    if (m_inputDone) return false;
    ssize_t in = AMediaCodec_dequeueInputBuffer(m_codec, 2000);
    if (in < 0) return false;
    size_t cap = 0;
    uint8_t* buf = AMediaCodec_getInputBuffer(m_codec, (size_t)in, &cap);
    ssize_t got = AMediaExtractor_readSampleData(m_ex, buf, cap);
    if (got < 0) {
        AMediaCodec_queueInputBuffer(m_codec, (size_t)in, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
        m_inputDone = true;
    } else {
        AMediaCodec_queueInputBuffer(m_codec, (size_t)in, 0, (size_t)got, (uint64_t)std::max<int64_t>(0, AMediaExtractor_getSampleTime(m_ex)), 0);
        AMediaExtractor_advance(m_ex);
    }
    return true;
}

// YUV 4:2:0 (any layout: plane pointers + row / pixel strides) -> RGBA of the output size, bottom row first.
// `rot` = the video's rotation note (filmed upright: 90), applied like ffmpeg does on the PC. Nearest pixel (the
// video is usually shown at about its own size), BT.601 studio range like most phone videos.
static void ToRgba(const uint8_t* Y, int yRow, const uint8_t* U, const uint8_t* V, int cRow, int cPix,
                   int srcX, int srcY, int srcW, int srcH, int rot, int outW, int outH, std::vector<unsigned char>& rgba)
{
    rgba.resize((size_t)outW * outH * 4);
    const bool sideways = rot == 90 || rot == 270;
    const int dispW = sideways ? srcH : srcW, dispH = sideways ? srcW : srcH;   // the upright picture's size
    std::vector<int> dxs(outW);
    for (int x = 0; x < outW; ++x) dxs[x] = std::min(dispW - 1, (int)((x + 0.5) * dispW / outW));
    for (int y = 0; y < outH; ++y) {
        int dy = std::min(dispH - 1, (int)((y + 0.5) * dispH / outH));
        unsigned char* d = &rgba[(size_t)(outH - 1 - y) * outW * 4];                  // bottom row first
        for (int x = 0; x < outW; ++x, d += 4) {
            int dx = dxs[x], sx, sy;                                                   // upright -> stored picture
            switch (rot) {
                case 90:  sx = dy;            sy = srcH - 1 - dx; break;
                case 180: sx = srcW - 1 - dx; sy = srcH - 1 - dy; break;
                case 270: sx = srcW - 1 - dy; sy = dx;            break;
                default:  sx = dx;            sy = dy;            break;
            }
            sx += srcX; sy += srcY;
            int c = (Y[(size_t)sy * yRow + sx] - 16) * 298;
            size_t ci = (size_t)(sy / 2) * cRow + (size_t)(sx / 2) * cPix;
            int u = U[ci] - 128, v = V[ci] - 128;
            int r = (c + 409 * v + 128) >> 8, g = (c - 100 * u - 208 * v + 128) >> 8, b = (c + 516 * u + 128) >> 8;
            d[0] = (unsigned char)std::clamp(r, 0, 255);
            d[1] = (unsigned char)std::clamp(g, 0, 255);
            d[2] = (unsigned char)std::clamp(b, 0, 255);
            d[3] = 255;
        }
    }
}

bool VideoReader::Next(std::vector<unsigned char>& rgba, double& seconds)
{
    if (!m_codec || m_outputDone) return false;
    for (int tries = 0; tries < 500; ++tries) {
        Feed();
        AMediaCodecBufferInfo info {};
        ssize_t o = AMediaCodec_dequeueOutputBuffer(m_codec, &info, 5000);
        if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat* f = AMediaCodec_getOutputFormat(m_codec);
            m_w = I32(f, AMEDIAFORMAT_KEY_WIDTH, m_w);
            m_h = I32(f, AMEDIAFORMAT_KEY_HEIGHT, m_h);
            m_colorFormat = I32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, 21);
            m_stride = I32(f, AMEDIAFORMAT_KEY_STRIDE, m_w);
            m_sliceHeight = I32(f, AMEDIAFORMAT_KEY_SLICE_HEIGHT, m_h);
            m_cropL = I32(f, "crop-left", 0); m_cropT = I32(f, "crop-top", 0);
            m_cropR = I32(f, "crop-right", m_w - 1); m_cropB = I32(f, "crop-bottom", m_h - 1);
            AMediaFormat_delete(f);
            continue;
        }
        if (o < 0) continue;                                  // not ready yet
        bool end = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
        if (info.size <= 0 && end) {
            AMediaCodec_releaseOutputBuffer(m_codec, (size_t)o, false);
            m_outputDone = true;
            return false;
        }
        seconds = info.presentationTimeUs / 1e6;
        bool got = false;
        if (m_reader) {
            // the picture goes to the image reader; it arrives there a moment later
            AMediaCodec_releaseOutputBuffer(m_codec, (size_t)o, true);
            AImage* img = nullptr;
            for (int wait = 0; wait < 100 && AImageReader_acquireLatestImage(m_reader, &img) != AMEDIA_OK; ++wait)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (img) {
                AImageCropRect crop {};
                int32_t iw = 0, ih = 0;
                AImage_getWidth(img, &iw); AImage_getHeight(img, &ih);
                if (AImage_getCropRect(img, &crop) != AMEDIA_OK || crop.right <= crop.left) crop = { 0, 0, iw, ih };
                uint8_t *y = nullptr, *u = nullptr, *v = nullptr;
                int yLen = 0, uLen = 0, vLen = 0, yRow = 0, cRow = 0, cPix = 1;
                AImage_getPlaneData(img, 0, &y, &yLen); AImage_getPlaneData(img, 1, &u, &uLen); AImage_getPlaneData(img, 2, &v, &vLen);
                AImage_getPlaneRowStride(img, 0, &yRow); AImage_getPlaneRowStride(img, 1, &cRow);
                AImage_getPlanePixelStride(img, 1, &cPix);
                if (y && u && v)
                    ToRgba(y, yRow, u, v, cRow, cPix, crop.left, crop.top, crop.right - crop.left, crop.bottom - crop.top, m_rotation, m_outW, m_outH, rgba), got = true;
                AImage_delete(img);
            }
        } else {
            size_t cap = 0;
            uint8_t* buf = AMediaCodec_getOutputBuffer(m_codec, (size_t)o, &cap);
            if (buf && info.size > 0) {
                const uint8_t* base = buf + info.offset;
                int stride = std::max(m_stride, m_w), slice = std::max(m_sliceHeight, m_h);
                int cw = m_cropR >= m_cropL ? m_cropR - m_cropL + 1 : m_w, ch = m_cropB >= m_cropT ? m_cropB - m_cropT + 1 : m_h;
                const uint8_t* Y = base;
                if (m_colorFormat == 19) {                    // I420: Y, then U, then V (each quarter size)
                    const uint8_t* U = base + (size_t)stride * slice;
                    const uint8_t* V = U + (size_t)(stride / 2) * (slice / 2);
                    ToRgba(Y, stride, U, V, stride / 2, 1, m_cropL, m_cropT, cw, ch, m_rotation, m_outW, m_outH, rgba);
                } else {                                      // NV12 (21, and the phones' "flexible" / padded variants)
                    const uint8_t* UV = base + (size_t)stride * slice;
                    ToRgba(Y, stride, UV, UV + 1, stride, 2, m_cropL, m_cropT, cw, ch, m_rotation, m_outW, m_outH, rgba);
                }
                got = true;
            }
            AMediaCodec_releaseOutputBuffer(m_codec, (size_t)o, false);
        }
        if (end) m_outputDone = true;
        if (got) return true;
        if (end) return false;
    }
    return false;                                             // the decoder stopped giving pictures
}

} // namespace AndroidMedia
} // namespace BE
