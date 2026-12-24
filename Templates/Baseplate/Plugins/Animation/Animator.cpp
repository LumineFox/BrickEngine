#include "Animation/Animator.h"

namespace BE {

void Animator::Refresh()
{
    if (!controller.empty()) m_rt.SetController(ControllerFiles::Get(controller));
    else { m_rt.SetController(nullptr); m_rt.SetSingleClip(AnimationFiles::Get(animation)); }
}

void Animator::Start()
{
    Refresh();
    m_playing = playOnStart;
}

void Animator::Update(float dt)
{
    if (!m_playing) return;
    Refresh();                    // cheap: files are cached and only re-read when they change
    m_rt.Update(dt * speed, GetBrick());
}

void Animator::Reflect(Reflector& r)
{
    bool inspector = !r.IsLoading() && !r.IsSaving();
    r.Asset("Controller", controller, ".controller");
    if (controller.empty() || !inspector) r.Asset("Animation", animation, ".anim");
    r.Field("Play On Start", playOnStart);
    r.Field("Speed", speed, Range(0.0f, 4.0f));
    if (!inspector) return;
    if (controller.empty() && animation.empty())
        r.Info("Pick a Controller (states + transitions) or one Animation. Make them in the 'Animation Controller' tab.");
    if (GetScene() && GetScene()->IsPlaying() && !controller.empty()) {
        std::string s = "State: " + m_rt.CurrentState();
        if (!m_rt.NextState().empty()) s += " -> " + m_rt.NextState();
        r.Info(s.c_str());
    }
}

REGISTER_COMPONENT(Animator, "Animation/Animator")

} // namespace BE
