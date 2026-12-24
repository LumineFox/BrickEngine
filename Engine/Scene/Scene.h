// =============================================================================
//  Scene.h  -  Owns all Bricks and runs them in Play mode.
// =============================================================================
#pragma once
#include "Scene/Brick.h"
#include <unordered_map>
#include <functional>
#include <memory>

namespace BE {

class UIDocument;   // Scene/UILayer.h: the scene's UI layers (menus, HUD), separate from bricks

// How destroyed Bricks are freed.  Chosen in Project Settings > Memory.
//   Immediate   - freed right away (classic C++ delete).
//   EndOfFrame  - freed after all Updates finish (Unity's behaviour, safest).
//   Incremental - freed a few per frame, so destroying 10,000 bricks at once
//                 never causes a frame-time spike.
enum class DestroyMode { Immediate = 0, EndOfFrame = 1, Incremental = 2 };

// Engine-wide systems that run every fixed step (physics lives in Plugins/Physics).
class SceneSystem {
public:
    virtual ~SceneSystem();   // defined in the engine: one type info for engine and game code (Android)
    virtual const char* Name() const = 0;
    virtual void OnBeginPlay(Scene&) {}
    virtual void OnEndPlay(Scene&) {}
    virtual void FixedUpdate(Scene&, float /*fixedDt*/) {}
    virtual void Update(Scene&, float /*dt*/) {}            // every frame, after components' Update
    virtual void OnBrickDestroyed(Scene&, Brick*) {}

    static void Register(SceneSystem* system);   // see REGISTER_SYSTEM
    static void Unregister(SceneSystem* system);
    static const std::vector<SceneSystem*>& All();
};
// Registers a system while its library is loaded, removes it when unloaded.
#define REGISTER_SYSTEM(Type) \
    static struct Type##_AutoRegister { \
        Type instance; \
        Type##_AutoRegister()  { ::BE::SceneSystem::Register(&instance); } \
        ~Type##_AutoRegister() { ::BE::SceneSystem::Unregister(&instance); } \
    } s_##Type##_autoRegister;

// Runs a component callback; a C++ exception is logged (with the brick and
// component name) and the component is disabled instead of crashing the game.
bool SafeCall(Component* c, const char* callbackName, const std::function<void()>& fn);

class Scene {
public:
    Scene();
    ~Scene();

    std::string name = "Untitled";
    std::string path;            // file in Assets/Scenes, empty if never saved

    // ---- Bricks ----
    Brick* CreateBrick(const std::string& name = "Brick", Brick* parent = nullptr, uint64_t id = 0);
    void   DestroyBrick(Brick* brick);        // follows DestroyMode
    void   DestroyImmediate(Brick* brick);    // always right now
    Brick* Find(uint64_t id) const;
    Brick* FindByName(const std::string& name) const;
    void   Clear();

    const std::vector<Brick*>& Roots() const { return m_roots; }
    std::vector<Brick*> AllBricks() const;                 // depth-first, hierarchy order
    // The same list, kept between calls (rebuilt only after a change). Don't add or remove bricks while
    // walking it - take a copy (AllBricks) for that.
    const std::vector<Brick*>& AllBricksCached() const;
    // Changes whenever a brick or component is added, removed, moved in the hierarchy or reordered
    // (never back to an old value, even across scenes): lets systems keep lists of what they need.
    uint64_t StructureVersion() const { return m_structureVersion; }
    void     MarkStructureChanged();
    uint64_t DestroyCount() const { return m_destroyCount; }   // bricks freed so far
    void ForEach(const std::function<void(Brick*)>& fn) const;
    size_t BrickCount() const { return m_bricks.size(); }

    // ---- Play mode ----
    bool IsPlaying() const { return m_playing; }
    bool IsPaused()  const { return m_paused; }
    void SetPaused(bool p) { m_paused = p; }
    void BeginPlay();
    void EndPlay();
    void Tick(float dt);       // one frame: FixedUpdate(s), Update, LateUpdate, cleanup
    void Step();               // one frame while paused
    float Time() const { return m_time; }

    // ---- Memory ----
    DestroyMode destroyMode = DestroyMode::EndOfFrame;
    int         incrementalBudget = 64;     // bricks freed per frame in Incremental mode
    size_t      PendingDestroyCount() const { return m_pendingDestroy.size(); }
    void        CollectGarbage(bool everything = false);

    // ---- Settings copied from Project Settings ----
    vec3  gravity { 0.0f, -9.81f, 0.0f };
    float fixedTimestep = 1.0f / 50.0f;
    int   maxFixedStepsPerFrame = 8;

    // Called by Brick when components are added during Play
    void OnComponentAdded(Component* c);

    static uint64_t NewId();

    // The scene that is currently playing (null in edit mode). Lets helper
    // libraries offer Unity-style global calls like Bricks::Find("Player").
    // With a Window Popup running a second scene, it's the scene being updated
    // right now: scripts in the popup's scene see the popup's scene.
    static Scene* Active();
    static Scene* SetActive(Scene* scene);                 // returns the one before (put it back after)
    // Every scene that is playing: the main one first, then Window Popup scenes.
    // A SceneSystem's OnBeginPlay sees size() == 1 for the first scene of a Play session,
    // and OnEndPlay sees size() == 1 for the last one.
    static const std::vector<Scene*>& PlayingScenes();

    // ---- UI layers (Scene/UILayer.h): their own object system, not bricks ----
    UIDocument&       UI();
    const UIDocument& UI() const;

private:
    friend class Brick;
    void RemoveFromParentList(Brick* b);
    void DestroyRecursive(Brick* b);
    void RunStartIfNeeded();
    void CollectAll(Brick* b, std::vector<Brick*>& out) const;

    std::unordered_map<uint64_t, std::unique_ptr<Brick>> m_bricks;
    std::vector<Brick*>   m_roots;
    std::vector<uint64_t> m_pendingDestroy;
    bool  m_playing = false;
    bool  m_paused = false;
    bool  m_stepOnce = false;
    float m_time = 0.0f;
    float m_fixedAccumulator = 0.0f;
    std::unique_ptr<UIDocument> m_ui;      // kept last: plugins built against the older layout still line up
    uint64_t m_structureVersion = 0;
    uint64_t m_destroyCount = 0;           // bricks freed so far (lets Tick skip its "still there?" checks)
    mutable std::vector<Brick*> m_allCache;
    mutable uint64_t m_allCacheVersion = 0;
};

} // namespace BE
