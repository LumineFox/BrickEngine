#include "Media/Sound.h"
#include "Media/AnimatedTexture.h"
#include "Media/Media.h"
#include "Graphics/ImportSettings.h"
#include "Brickgamelibs/Components.h"
#include <filesystem>
#include <cmath>
#include <algorithm>

namespace BE {

AnimatedTexture* Sound::Source() const
{
    Brick* b = GetBrick();
    if (streamSource) if (Scene* s = GetScene()) b = s->Find(streamSource);
    return b ? b->GetComponent<AnimatedTexture>() : nullptr;
}

std::string Sound::Problem() const
{
    if (soundType == Normal) {
        if (clip.empty()) return "pick a sound file";
        if (!Media::IsAudioFile(clip) && !Media::IsVideoFile(clip)) return "'" + std::filesystem::path(clip).filename().string() + "' isn't a sound file";
        return "";
    }
    AnimatedTexture* at = Source();
    if (!at) return streamSource ? "the Stream Source brick has no Animated Texture" : "Sound Type is Stream, but this brick has no Animated Texture (add one, or set Stream Source)";
    if (at->source.empty()) return "the Animated Texture has no video picked";
    if (at->IsGif() || !Media::IsVideoFile(at->source))
        return "'" + std::filesystem::path(at->source).filename().string() + "' is an image/GIF - it provides no sound. Use a video, or Sound Type = Normal";
    Media::Info info = Media::Probe(at->source);
    if (info.ok && !info.hasAudio) return "'" + std::filesystem::path(at->source).filename().string() + "' has no sound track";
    return "";
}

void Sound::Play()
{
    Stop();
    std::string problem = Problem(), error;
    std::string who = GetBrick() ? GetBrick()->name : std::string("?");
    if (!problem.empty()) { Log::Error("Sound on '%s': %s", who.c_str(), problem.c_str()); return; }

    if (soundType == Normal) {
        AudioImport imp = AssetMeta::Load<AudioImport>(clip);
        m_gain = imp.volume;
        if (imp.loadType == 1) {                                   // stream from disk
            auto stream = Media::OpenAudioStream(clip, loop, error);
            if (stream) m_voice = Audio::PlayStream(stream, volume * m_gain);
        } else {
            auto data = Media::LoadClip(clip, error);
            if (data) m_voice = Audio::Play(data, volume * m_gain, loop);
        }
    } else {
        AnimatedTexture* at = Source();
        m_gain = 1.0f;
        auto stream = at->OpenSoundStream(error);
        if (stream) {
            m_voice = Audio::PlayStream(stream, volume);
            at->AttachSoundVoice(m_voice);                          // the picture follows the sound
        }
    }
    if (!m_voice && !error.empty()) Log::Error("Sound on '%s': %s", who.c_str(), error.c_str());
    m_paused = false;
}

void Sound::Stop()
{
    if (m_voice) Audio::Stop(m_voice);
    m_voice = 0;
}

void Sound::SetPaused(bool p) { m_paused = p; if (m_voice) Audio::SetVoicePaused(m_voice, p); }
bool Sound::IsPlaying() const { return m_voice && Audio::IsPlaying(m_voice) && !m_paused; }

void Sound::Update(float)
{
    if (!m_voice) return;
    // a video's sound follows its Animated Texture (paused / stopped)
    if (soundType == Stream) {
        AnimatedTexture* at = Source();
        if (!at) { Stop(); return; }
        if (at->IsPlaying() == m_paused) SetPaused(!at->IsPlaying());
    }
    float v = volume * m_gain, pan = 0.0f;
    if (spatial)
        if (Brick* cam = Cameras::MainBrick()) {
            vec3 to = GetBrick()->WorldPosition() - cam->WorldPosition();
            float d = glm::length(to);
            float k = std::clamp(1.0f - d / std::max(range, 0.01f), 0.0f, 1.0f);
            v *= k * k;
            if (d > 0.001f) pan = glm::dot(to / d, cam->Right()) * 0.8f;
        }
    Audio::SetVolume(m_voice, v);
    Audio::SetPan(m_voice, pan);
}

void Sound::Reflect(Reflector& r)
{
    bool inspector = !r.IsLoading() && !r.IsSaving(), all = !inspector;
    r.Enum("Sound Type", soundType, { "Stream (an Animated Texture's video sound)", "Normal (a sound file)" });
    if (soundType == Normal || all) r.Asset("Clip", clip, Media::AudioExtensions());
    if (soundType == Stream || all) r.BrickRef("Stream Source", streamSource);
    r.Field("Volume", volume, Range(0.0f, 1.0f));
    if (soundType == Normal || all) r.Field("Loop", loop);
    r.Field("Play On Start", playOnStart);
    r.Field("Spatial (3D)", spatial, Tooltip("Louder near the main camera, panned left / right"));
    if (spatial || all) r.Field("Range", range, Tooltip("Silent beyond this distance (meters)"));
    if (!inspector) return;

    std::string problem = Problem();
    if (!problem.empty()) { r.Info(("Error: " + problem).c_str()); return; }
    if (soundType == Normal && !clip.empty()) {
        Media::Info info = Media::Probe(clip);
        char buf[160];
        if (info.ok) { snprintf(buf, sizeof(buf), "%.1f s, %d Hz, %d channel%s", info.duration, info.sampleRate, info.channels, info.channels == 1 ? "" : "s"); r.Info(buf); }
        else r.Info(("Can't read it: " + info.error).c_str());
    }
    if (soundType == Stream) r.Info("Plays the video's sound in sync with the picture.");
    if (!GetScene() || !GetScene()->IsPlaying()) {             // preview in the editor
        if (IsPlaying()) { if (r.Button("Stop Preview")) Stop(); }
        else if (soundType == Normal && r.Button("Preview")) Play();
    }
}

REGISTER_COMPONENT(Sound, "Media/Sound")

} // namespace BE
