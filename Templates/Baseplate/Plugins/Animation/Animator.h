// =============================================================================
//  Animator.h  (Plugin)  -  plays animations on a brick (and the bricks under it).
//
//  Controller (.controller): states, parameters and transitions - edit it in the
//  "Animation Controller" tab > Controller. Or just one Animation (.anim) that loops.
//
//      Animators::SetFloat(b, "Speed", 2.5f);     Animators::SetTrigger(b, "Jump");
//      Lua:  Animators.SetTrigger(brick, "Jump")
// =============================================================================
#pragma once
#include "Engine.h"
#include "Animation/AnimatorController.h"

namespace BE {

class Animator : public Component, public IAnimatorRuntimeSource {
    BRICK_COMPONENT(Animator)
public:
    std::string controller;       // .controller
    std::string animation;        // .anim (used when there's no controller)
    bool  playOnStart = true;
    float speed = 1.0f;

    void  SetFloat(const std::string& p, float v) { m_rt.SetFloat(p, v); }
    void  SetInt(const std::string& p, int v)     { m_rt.SetFloat(p, (float)v); }
    void  SetBool(const std::string& p, bool v)   { m_rt.SetBool(p, v); }
    void  SetTrigger(const std::string& p)        { m_rt.SetTrigger(p); }
    float GetFloat(const std::string& p) const    { return m_rt.GetFloat(p); }
    void  Play(const std::string& state, float crossfade = 0.0f) { m_rt.Play(state, crossfade); m_playing = true; }
    void  Stop()                                  { m_playing = false; }
    bool  IsPlaying() const                       { return m_playing; }
    const std::string& CurrentState() const       { return m_rt.CurrentState(); }
    const AnimatorRuntime& Runtime() const        { return m_rt; }   // the editor shows it live

    AnimatorRuntime* GetAnimatorRuntime() override { return &m_rt; }
    std::string ControllerPath() const override   { return controller; }

    void Reflect(Reflector& r) override;
    void Start() override;
    void Update(float dt) override;

private:
    void Refresh();               // picks up controller / clip edits
    AnimatorRuntime m_rt;
    bool m_playing = false;
};

} // namespace BE
