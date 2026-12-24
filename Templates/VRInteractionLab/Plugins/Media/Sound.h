// =============================================================================
//  Sound.h  (Plugin)  -  plays sound.
//
//  Sound Type:
//    Stream   plays the sound track of an Animated Texture's video (on this
//             brick, or the brick in "Stream Source"). A GIF or image has no
//             sound, so that's an error (shown in the Inspector and Logs).
//    Normal   plays a sound file: WAV, OGG, MP3, FLAC, M4A, OPUS ...
//             (Click the file in the Project panel: Load Type = in memory for
//             short sounds, or streamed from disk for music.)
//
//  Spatial: louder when the main camera is close, panned left/right.
//      auto* s = GetComponent<Sound>();  s->Play();  s->volume = 0.5f;
//  Or from anywhere: Sounds::PlayOneShot("Assets/Media/Click.wav");
// =============================================================================
#pragma once
#include "Engine.h"
#include "Audio/Audio.h"

namespace BE {

class AnimatedTexture;

class Sound : public Component {
    BRICK_COMPONENT(Sound)
public:
    enum Type { Stream = 0, Normal = 1 };
    int         soundType = Normal;
    std::string clip;                 // Normal: the sound file
    uint64_t    streamSource = 0;     // Stream: brick with the Animated Texture (0 = this brick)
    float       volume = 1.0f;
    bool        loop = false;         // Normal (a video loops with its Animated Texture)
    bool        playOnStart = true;
    bool        spatial = false;      // 3D: volume + pan from where the main camera is
    float       range = 20.0f;        // spatial: silent beyond this distance

    void Play();
    void Stop();
    void SetPaused(bool paused);
    bool IsPlaying() const;
    // Checks the setup; empty = fine, otherwise what's wrong
    std::string Problem() const;

    ~Sound() override { Stop(); }
    void Reflect(Reflector& r) override;
    void Start() override { if (playOnStart) Play(); }
    void Update(float dt) override;
    void OnDestroy() override { Stop(); }

private:
    AnimatedTexture* Source() const;
    Audio::VoiceId m_voice = 0;
    bool m_paused = false;
    float m_gain = 1.0f;              // from the file's import settings
};

} // namespace BE
