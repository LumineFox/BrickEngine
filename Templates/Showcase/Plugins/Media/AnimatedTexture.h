// =============================================================================
//  AnimatedTexture.h  (Plugin)  -  a video or GIF player.
//
//  Plays a video (MP4, WEBM, MKV, MOV, AVI ...) or an animated GIF into a
//  Stream Texture (.stex) - use that .stex in any Material texture slot, like a
//  camera's stream. Drag a video or GIF from the Project panel onto a brick and
//  it's set up for you (Stream Texture + Material slot + Sound if it has one).
//
//  The video's sound is played by a Sound component with Sound Type = Stream.
//  Videos need ffmpeg installed; GIFs don't. It also previews in the editor.
//
//      auto* tv = GetComponent<AnimatedTexture>();   tv->Pause();  tv->Play();
// =============================================================================
#pragma once
#include "Engine.h"
#include "Media/Media.h"
#include "Rendering/RenderHooks.h"
#include <chrono>

namespace BE {

class AnimatedTexture : public Component, public IRenderable {
    BRICK_COMPONENT(AnimatedTexture)
public:
    std::string source;            // .gif / .mp4 / .webm ...
    std::string streamTo;          // .stex it plays into
    bool  playOnStart = true;
    bool  loop = true;
    float speed = 1.0f;
    bool  previewInEditor = true;  // play in the Scene view while not playing
    int   maxWidth = 1280;         // videos are scaled down to this width (saves memory and CPU)

    void Play();
    void Pause();
    void Stop();                   // back to the start
    bool IsPlaying() const { return m_playing; }
    double Time() const { return m_time; }
    double Duration() const;
    bool  IsGif() const { return Media::IsGif(source); }
    bool  HasSound() const;        // a video with a sound track (GIFs never have one)

    // For Sound (Stream): the video's sound, decoded alongside. Error text if there's none.
    std::shared_ptr<AudioStream> OpenSoundStream(std::string& error);
    void  AttachSoundVoice(Audio::VoiceId voice) { m_voice = voice; }   // the video follows the sound's clock

    ~AnimatedTexture() override;
    void Reflect(Reflector& r) override;
    void OnValidate() override { m_dirty = true; }
    void Start() override;
    void Update(float dt) override;
    void OnDestroy() override { Stop(); }

    // IRenderable: used as the "every frame" hook, also in the editor (preview); draws nothing
    void Render(const RenderContext&) override { Advance(); }

private:
    void Open();                   // (re)starts decoding from the beginning
    void Close();
    void Advance();                // shows the frame for the current time
    bool m_playing = false, m_dirty = true, m_inPlayMode = false;
    double m_time = 0.0;
    Audio::VoiceId m_voice = 0;
    std::shared_ptr<Media::GifAnimation> m_gif;
    int m_gifFrame = -1;
    std::unique_ptr<Media::VideoDecoder> m_video;
    std::vector<unsigned char> m_frame;
    std::string m_error;
    std::chrono::steady_clock::time_point m_previewStart;
};

} // namespace BE
