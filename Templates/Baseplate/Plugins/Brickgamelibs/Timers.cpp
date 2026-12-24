#include "Brickgamelibs/Timers.h"
#include "Scene/Scene.h"
#include "Core/Log.h"
#include <vector>
#include <algorithm>

namespace BE {

namespace {
    struct Timer {
        int      id;
        float    remaining;
        float    interval;    // 0 = run once
        uint64_t ownerId;     // 0 = no owner
        bool     hasOwner;
        bool     cancelled;
        std::function<void()> fn;
        const Scene* scene;   // the scene it was made in (a Window Popup's scene runs its own timers)
    };
    std::vector<Timer> g_timers;
    int g_nextId = 1;
}

static int AddTimer(float seconds, float interval, std::function<void()> fn, Brick* owner)
{
    const Scene* scene = owner && owner->GetScene() ? owner->GetScene() : Scene::Active();
    Timer t{ g_nextId++, std::max(0.0f, seconds), interval, owner ? owner->id : 0, owner != nullptr, false, std::move(fn), scene };
    g_timers.push_back(std::move(t));
    return g_timers.back().id;
}

int Timers::After(float s, std::function<void()> fn, Brick* owner) { return AddTimer(s, 0.0f, std::move(fn), owner); }
int Timers::Every(float s, std::function<void()> fn, Brick* owner) { return AddTimer(s, std::max(0.001f, s), std::move(fn), owner); }
int Timers::Count() { return (int)g_timers.size(); }

void Timers::Cancel(int id)
{
    for (Timer& t : g_timers) if (t.id == id) t.cancelled = true;
}

void Timers::CancelAll(Brick* owner)
{
    if (!owner) return;
    for (Timer& t : g_timers) if (t.hasOwner && t.ownerId == owner->id) t.cancelled = true;
}

// Runs the timers every frame while playing
class TimerSystem : public SceneSystem {
public:
    const char* Name() const override { return "Timers"; }
    void OnBeginPlay(Scene&) override { if (Scene::PlayingScenes().size() <= 1) g_timers.clear(); }
    void OnEndPlay(Scene& scene) override
    {
        if (Scene::PlayingScenes().size() <= 1) { g_timers.clear(); return; }
        g_timers.erase(std::remove_if(g_timers.begin(), g_timers.end(), [&](const Timer& t) { return t.scene == &scene; }), g_timers.end());
    }

    void OnBrickDestroyed(Scene&, Brick* b) override
    {
        for (Timer& t : g_timers) if (t.hasOwner && t.ownerId == b->id) t.cancelled = true;
    }

    void Update(Scene& scene, float dt) override
    {
        size_t count = g_timers.size();   // timers added during callbacks start next frame
        for (size_t i = 0; i < count; ++i) {
            if (g_timers[i].cancelled) continue;
            if (g_timers[i].scene && g_timers[i].scene != &scene) continue;     // another scene's timer
            if (g_timers[i].hasOwner && !scene.Find(g_timers[i].ownerId)) { g_timers[i].cancelled = true; continue; }
            g_timers[i].remaining -= dt;
            if (g_timers[i].remaining > 0.0f) continue;

            std::function<void()> fn = g_timers[i].fn;    // copy: the vector may grow inside fn
            if (g_timers[i].interval > 0.0f) g_timers[i].remaining += g_timers[i].interval;
            else g_timers[i].cancelled = true;
            try { fn(); }
            catch (const std::exception& e) { Log::Error("Exception in a timer: %s (timer cancelled)", e.what()); g_timers[i].cancelled = true; }
        }
        g_timers.erase(std::remove_if(g_timers.begin(), g_timers.end(), [](const Timer& t) { return t.cancelled; }), g_timers.end());
    }
};

REGISTER_SYSTEM(TimerSystem)

} // namespace BE
