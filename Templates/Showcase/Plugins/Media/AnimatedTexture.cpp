#include "Media/AnimatedTexture.h"
#include "Graphics/Assets.h"
#include "Graphics/StreamTexture.h"
#include <filesystem>
#include <algorithm>

namespace BE {

AnimatedTexture::~AnimatedTexture() { Close(); }

double AnimatedTexture::Duration() const { return source.empty() ? 0.0 : Media::Probe(source).duration; }

bool AnimatedTexture::HasSound() const
{
    if (source.empty() || IsGif()) return false;
    return Media::Probe(source).hasAudio;
}

std::shared_ptr<AudioStream> AnimatedTexture::OpenSoundStream(std::string& error)
{
    if (source.empty()) { error = "the Animated Texture has no video picked"; return nullptr; }
    if (IsGif() || !Media::IsVideoFile(source)) {
        error = "'" + std::filesystem::path(source).filename().string() + "' is an image/GIF - it has no sound. "
                "Use a video file, or set Sound Type to Normal and pick a sound file.";
        return nullptr;
    }
    Media::Info info = Media::Probe(source);
    if (!info.ok) { error = info.error; return nullptr; }
    if (!info.hasAudio) { error = "'" + std::filesystem::path(source).filename().string() + "' has no sound track"; return nullptr; }
    return Media::OpenAudioStream(source, loop, error);
}

void AnimatedTexture::Close()
{
    m_video.reset();
    m_gif.reset();
    m_gifFrame = -1;
}

void AnimatedTexture::Open()
{
    Close();
    m_error.clear();
    m_time = 0.0;
    m_previewStart = std::chrono::steady_clock::now();
    m_dirty = false;
    if (source.empty()) return;
    if (IsGif()) {
        m_gif = Media::LoadGif(source, m_error);
        return;
    }
    Media::Info info = Media::Probe(source);
    if (!info.ok) { m_error = info.error; return; }
    if (!info.hasVideo) { m_error = "no video in this file"; return; }
    int w = info.width, h = info.height;
    if (maxWidth > 0 && w > maxWidth) { h = (int)((long long)h * maxWidth / w); w = maxWidth; }   // 64-bit: no overflow
    m_video = std::make_unique<Media::VideoDecoder>();
    if (!m_video->Open(source, w, h, info.fps, loop, m_error)) m_video.reset();
}

void AnimatedTexture::Play()  { if (m_dirty || (!m_gif && !m_video)) Open(); m_playing = true; }
void AnimatedTexture::Pause() { m_playing = false; }
void AnimatedTexture::Stop()  { m_playing = false; Close(); m_dirty = true; m_time = 0.0; m_voice = 0; }

void AnimatedTexture::Start()
{
    m_inPlayMode = true;
    m_voice = 0;
    Stop();
    if (playOnStart) Play();
}

void AnimatedTexture::Update(float dt)
{
    if (!m_playing) return;
    if (m_voice && Audio::IsPlaying(m_voice)) m_time = Audio::Position(m_voice);   // stay in sync with the sound
    else m_time += dt * speed;
}

void AnimatedTexture::Advance()
{
    if (!m_inPlayMode) {                       // editor preview: plays on a wall clock
        if (!previewInEditor) { if (m_gif || m_video) Close(); return; }
        if (m_dirty || (!m_gif && !m_video && m_error.empty())) Open();
        m_time = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_previewStart).count() * speed;
    } else if (m_dirty && m_playing) {
        Open();
    }
    if (streamTo.empty()) return;
    StreamTexture* st = Assets::GetStreamTexture(streamTo);
    if (!st) return;

    if (m_gif && !m_gif->frameEnd.empty()) {
        if (!loop && m_time >= m_gif->Duration()) m_playing = false;
        int f = m_gif->FrameAt(m_time, loop);
        if (f != m_gifFrame) { m_gifFrame = f; st->UploadFrame(m_gif->FramePixels(f), m_gif->width, m_gif->height); }
    } else if (m_video) {
        if (m_video->FrameAt(m_time, m_frame)) st->UploadFrame(m_frame.data(), m_video->Width(), m_video->Height());
        if (m_video->Ended() && !loop) m_playing = false;
        if (!m_inPlayMode && m_video->Ended()) m_dirty = true;   // preview: start again
    }
}

void AnimatedTexture::Reflect(Reflector& r)
{
    bool inspector = !r.IsLoading() && !r.IsSaving();
    r.Asset("Source", source, Media::AnimationExtensions());
    r.Asset("Stream To", streamTo, ".stex");
    r.Field("Play On Start", playOnStart);
    r.Field("Loop", loop);
    r.Field("Speed", speed, Range(0.0f, 4.0f));
    r.Field("Preview In Editor", previewInEditor);
    r.Field("Max Width", maxWidth, Tooltip("Videos wider than this are scaled down (0 = full size)"));
    if (!inspector) return;

    if (source.empty()) { r.Info("Pick a video or GIF (or drag one from the Project panel onto the brick)."); return; }
    Media::Info info = Media::Probe(source);
    if (!info.ok) { r.Info(("Can't play it: " + info.error).c_str()); return; }
    char buf[200];
    snprintf(buf, sizeof(buf), "%s %dx%d, %.1f fps, %.1f s%s", info.isGif ? "GIF" : "Video", info.width, info.height, info.fps, info.duration,
             info.isGif ? " (no sound)" : info.hasAudio ? ", has sound (add a Sound with Sound Type = Stream)" : ", no sound track");
    r.Info(buf);
    if (!m_error.empty()) r.Info(("Error: " + m_error).c_str());
    if (streamTo.empty()) {
        r.Info("It needs a Stream Texture (.stex) to play into - then use that .stex in a Material.");
        if (r.Button("Create Stream Texture")) {
            std::string path = (std::filesystem::path(source).parent_path() / (std::filesystem::path(source).stem().string() + ".stex")).generic_string();
            int w = info.width, h = info.height;
            if (maxWidth > 0 && w > maxWidth) { h = h * maxWidth / w; w = maxWidth; }
            if (StreamTexture::CreateStreamFile(path, w, h)) { streamTo = path; r.changed = true; }
        }
    }
    if (m_inPlayMode) {
        snprintf(buf, sizeof(buf), "%s  %.1f / %.1f s", m_playing ? "Playing" : "Paused", m_time, info.duration);
        r.Info(buf);
    }
}

REGISTER_COMPONENT(AnimatedTexture, "Media/Animated Texture")

} // namespace BE
