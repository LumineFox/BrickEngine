// =============================================================================
//  AnimatorController.h  -  animation controllers (.controller): which animation
//  plays when.
//
//    States        each plays an animation (.anim) at a speed
//    Parameters    numbers, on/off values and triggers that scripts set
//                  (Animators::SetFloat(b, "Speed", 3), Animators::SetTrigger(b, "Jump"))
//    Transitions   from a state (or "Any State") to another when its conditions are true
//                  (Speed > 0.1, Jump, Grounded == false) and/or when the animation has played
//                  a fraction of its length (Exit Time); crossfades over Duration seconds
//
//  Edited in the "Animation Controller" tab > Controller. Played by the Animator component.
// =============================================================================
#pragma once
#include "Animation/Animation.h"
#include <map>

namespace BE {

struct AnimParameter {
    enum Type { Float = 0, Int = 1, Bool = 2, Trigger = 3 };
    std::string name;
    int   type = Float;
    float defaultValue = 0.0f;
};

struct AnimCondition {
    enum Op { Greater = 0, Less = 1, Equals = 2, NotEquals = 3, IsTrue = 4, IsFalse = 5 };
    std::string parameter;
    int   op = Greater;
    float value = 0.0f;
};

struct AnimState {
    std::string name = "State";
    std::string animation;           // .anim
    float speed = 1.0f;
    vec2  position { 0.0f };         // where it's drawn in the editor
};

struct AnimTransition {
    std::string from, to;            // from "Any State" = from every state
    float duration = 0.2f;           // crossfade seconds
    bool  hasExitTime = false;
    float exitTime = 1.0f;           // 0..1 of the animation (1 = when it ends)
    std::vector<AnimCondition> conditions;
};

struct AnimatorController {
    static constexpr const char* AnyState = "Any State";
    std::vector<AnimParameter>  parameters;
    std::vector<AnimState>      states;
    std::vector<AnimTransition> transitions;
    std::string defaultState;
    std::string path;

    bool Load(const std::string& file);
    bool Save(const std::string& file = "");
    AnimState*     FindState(const std::string& name);
    AnimParameter* FindParameter(const std::string& name);
};

namespace ControllerFiles {
    std::shared_ptr<AnimatorController> Get(const std::string& path);   // shared, reloaded when the file changes
}

// Plays a controller (or a single clip) on a brick. Used by the Animator component.
class AnimatorRuntime {
public:
    void SetController(std::shared_ptr<AnimatorController> c);
    void SetSingleClip(std::shared_ptr<AnimationClip> clip);    // no controller: just loop this
    void Update(float dt, Brick* root);                          // advances, switches states, applies the pose

    void  SetFloat(const std::string& p, float v) { m_values[p] = v; }
    void  SetBool(const std::string& p, bool v)   { m_values[p] = v ? 1.0f : 0.0f; }
    void  SetTrigger(const std::string& p)        { m_values[p] = 1.0f; }
    void  ResetTrigger(const std::string& p)      { m_values[p] = 0.0f; }
    float GetFloat(const std::string& p) const    { auto it = m_values.find(p); return it == m_values.end() ? 0.0f : it->second; }
    void  Play(const std::string& state, float crossfade = 0.0f);

    const std::string& CurrentState() const { return m_state; }
    const std::string& NextState() const    { return m_next; }
    float StateTime() const                 { return m_time; }
    float NormalizedTime() const;           // 0..1 (more when looping)
    float FadeProgress() const              { return m_fadeDuration > 0 ? m_fadeTime / m_fadeDuration : 0.0f; }
    const std::map<std::string, float>& Values() const { return m_values; }

private:
    std::shared_ptr<AnimationClip> ClipFor(const std::string& state) const;
    bool ConditionsMet(const AnimTransition& t) const;
    void ConsumeTriggers(const AnimTransition& t);
    void ApplyPose(Brick* root);

    std::shared_ptr<AnimatorController> m_controller;
    std::shared_ptr<AnimationClip> m_single;
    std::map<std::string, float> m_values;
    std::string m_state, m_next;
    float m_time = 0.0f, m_nextTime = 0.0f;
    float m_fadeTime = 0.0f, m_fadeDuration = 0.0f;
};

// Components that run an AnimatorRuntime (the Animator) expose it, so the editor
// can show the live state and let you change parameters while playing.
class IAnimatorRuntimeSource {
public:
    virtual ~IAnimatorRuntimeSource();   // defined in the engine: one type info for engine and game code (Android)
    virtual AnimatorRuntime* GetAnimatorRuntime() = 0;
    virtual std::string ControllerPath() const = 0;
};

} // namespace BE
