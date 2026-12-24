#include "Scene/Scene.h"
#include "Core/Watchdog.h"
#include "Scene/UILayer.h"
#include "Core/Log.h"
#include <algorithm>
#include <random>
#include <atomic>
#include <memory>

namespace BE {

// ---- Systems registry -------------------------------------------------------
static std::vector<SceneSystem*>& SystemList() { static std::vector<SceneSystem*> s; return s; }
void SceneSystem::Register(SceneSystem* system) { SystemList().push_back(system); }
void SceneSystem::Unregister(SceneSystem* system)
{
    auto& l = SystemList();
    l.erase(std::remove(l.begin(), l.end(), system), l.end());
}

bool SafeCall(Component* c, const char* callbackName, const std::function<void()>& fn)
{
    try { fn(); return true; }
    catch (const std::exception& e) {
        Log::Error("Exception in %s.%s() on brick '%s': %s  -> component disabled",
                   c->TypeName(), callbackName, c->GetBrick() ? c->GetBrick()->name.c_str() : "?", e.what());
    }
    catch (...) {
        Log::Error("Unknown exception in %s.%s() on brick '%s'  -> component disabled",
                   c->TypeName(), callbackName, c->GetBrick() ? c->GetBrick()->name.c_str() : "?");
    }
    c->enabled = false;
    return false;
}
const std::vector<SceneSystem*>& SceneSystem::All() { return SystemList(); }

// ---- Scene --------------------------------------------------------------------
static Scene* g_activeScene = nullptr;
static std::vector<Scene*> g_playingScenes;
Scene* Scene::Active() { return g_activeScene; }
Scene* Scene::SetActive(Scene* s) { Scene* before = g_activeScene; g_activeScene = s; return before; }
const std::vector<Scene*>& Scene::PlayingScenes() { return g_playingScenes; }
static void ForgetPlaying(Scene* s)
{
    g_playingScenes.erase(std::remove(g_playingScenes.begin(), g_playingScenes.end(), s), g_playingScenes.end());
    if (g_activeScene == s) g_activeScene = g_playingScenes.empty() ? nullptr : g_playingScenes.front();
}

// One counter for every scene: a version is never handed out twice, so a list kept for one scene can't
// match another scene that happens to reuse its address.
static std::atomic<uint64_t> g_structureCounter{ 1 };

Scene::Scene() : m_ui(std::make_unique<UIDocument>()) { MarkStructureChanged(); }

void Scene::MarkStructureChanged() { m_structureVersion = g_structureCounter.fetch_add(1, std::memory_order_relaxed) + 1; }

const std::vector<Brick*>& Scene::AllBricksCached() const
{
    if (m_allCacheVersion != m_structureVersion) {
        m_allCache.clear();
        m_allCache.reserve(m_bricks.size());
        for (Brick* r : m_roots) CollectAll(r, m_allCache);
        m_allCacheVersion = m_structureVersion;
    }
    return m_allCache;
}

UIDocument&       Scene::UI()       { return *m_ui; }
const UIDocument& Scene::UI() const { return *m_ui; }
Scene::~Scene() { m_playing = false; ForgetPlaying(this); Clear(); }

uint64_t Scene::NewId()
{
    static std::mt19937_64 rng{ std::random_device{}() };
    uint64_t id = 0;
    while (id == 0) id = rng() >> 11;   // 53 bits: stays exact if a JSON tool reads it as a double
    return id;
}

Brick* Scene::CreateBrick(const std::string& brickName, Brick* parent, uint64_t id)
{
    if (id == 0 || m_bricks.count(id)) id = NewId();
    auto brick = std::make_unique<Brick>();
    Brick* b = brick.get();
    b->id = id;
    b->name = brickName;
    b->m_scene = this;
    b->m_parent = parent;
    m_bricks[id] = std::move(brick);
    if (parent) parent->m_children.push_back(b);
    else        m_roots.push_back(b);
    MarkStructureChanged();
    return b;
}

Brick* Scene::Find(uint64_t id) const
{
    auto it = m_bricks.find(id);
    return it == m_bricks.end() ? nullptr : it->second.get();
}

Brick* Scene::FindByName(const std::string& brickName) const
{
    for (Brick* b : AllBricksCached()) if (b->name == brickName) return b;
    return nullptr;
}

void Scene::CollectAll(Brick* b, std::vector<Brick*>& out) const
{
    out.push_back(b);
    for (Brick* c : b->m_children) CollectAll(c, out);
}

std::vector<Brick*> Scene::AllBricks() const
{
    return AllBricksCached();                    // a copy of the kept list (callers may change the scene while walking it)
}

void Scene::ForEach(const std::function<void(Brick*)>& fn) const
{
    for (Brick* b : AllBricks()) fn(b);
}

void Scene::RemoveFromParentList(Brick* b)
{
    auto& list = b->m_parent ? b->m_parent->m_children : m_roots;
    list.erase(std::remove(list.begin(), list.end(), b), list.end());
}

// ---- Destroying -------------------------------------------------------------
void Scene::DestroyBrick(Brick* brick)
{
    if (!brick || brick->m_pendingDestroy) return;
    if (destroyMode == DestroyMode::Immediate || !m_playing) { DestroyImmediate(brick); return; }
    brick->m_pendingDestroy = true;              // hidden + skipped from now on
    m_pendingDestroy.push_back(brick->id);
}

void Scene::DestroyImmediate(Brick* brick)
{
    if (brick) DestroyRecursive(brick);
}

void Scene::DestroyRecursive(Brick* b)
{
    std::vector<Brick*> children = b->m_children;   // copy: the list shrinks as we go
    for (Brick* c : children) DestroyRecursive(c);

    if (m_playing) {
        for (auto& c : b->m_components) {
            Component* comp = c.get();
            if (comp->m_awoken) SafeCall(comp, "OnDestroy", [comp] { comp->OnDestroy(); });
        }
        for (SceneSystem* s : SceneSystem::All()) s->OnBrickDestroyed(*this, b);
    }
    RemoveFromParentList(b);
    m_bricks.erase(b->id);   // unique_ptr frees the Brick and its components
    ++m_destroyCount;
    MarkStructureChanged();
}

static size_t SubtreeSize(const Brick* b)
{
    size_t n = 1;
    for (const Brick* c : b->GetChildren()) n += SubtreeSize(c);
    return n;
}

void Scene::CollectGarbage(bool everything)
{
    if (m_pendingDestroy.empty()) return;
    size_t budget = (destroyMode == DestroyMode::Incremental && !everything)
                  ? (size_t)std::max(1, incrementalBudget) : (size_t)-1;
    size_t freed = 0, i = 0;
    for (; i < m_pendingDestroy.size() && freed < budget; ++i) {
        Brick* b = Find(m_pendingDestroy[i]);
        if (!b) continue;                  // already freed together with its parent
        freed += SubtreeSize(b);
        DestroyRecursive(b);
    }
    m_pendingDestroy.erase(m_pendingDestroy.begin(), m_pendingDestroy.begin() + (long)i);
}

void Scene::Clear()
{
    m_pendingDestroy.clear();
    std::vector<Brick*> roots = m_roots;
    for (Brick* r : roots) DestroyRecursive(r);
    m_bricks.clear();
    m_roots.clear();
    if (m_ui) m_ui->Clear();
    MarkStructureChanged();
}

// ---- Play mode ----------------------------------------------------------------
void Scene::OnComponentAdded(Component* c)
{
    if (!m_playing || !c->m_brick->IsActiveInHierarchy()) return;
    c->m_awoken = true;
    SafeCall(c, "Awake", [c] { c->Awake(); });   // Start() runs before the next Update
}

void Scene::BeginPlay()
{
    m_playing = true;
    m_paused = false;
    m_time = 0.0f;
    g_activeScene = this;
    if (std::find(g_playingScenes.begin(), g_playingScenes.end(), this) == g_playingScenes.end()) g_playingScenes.push_back(this);
    m_fixedAccumulator = 0.0f;
    for (SceneSystem* s : SceneSystem::All()) s->OnBeginPlay(*this);
    for (Brick* b : AllBricks()) {
        if (!b->IsActiveInHierarchy()) continue;
        for (size_t i = 0; i < b->m_components.size(); ++i) {
            Component* c = b->m_components[i].get();
            if (!c->m_awoken) { c->m_awoken = true; SafeCall(c, "Awake", [c] { c->Awake(); }); }
        }
    }
}

void Scene::EndPlay()
{
    if (!m_playing) return;
    for (SceneSystem* s : SceneSystem::All()) s->OnEndPlay(*this);
    CollectGarbage(true);
    m_playing = false;
    m_paused = false;
    if (m_ui) m_ui->ReleasePointer();
    ForgetPlaying(this);
}

// The bricks a pass walks: a copy of the hierarchy (bricks made during the pass wait for the next one), with
// their ids. While nothing has been freed (Scene::m_destroyCount) the pointers are all still good, so the
// "is it still there?" lookups only start once something was destroyed. One list per nesting level (a
// callback may tick another scene).
namespace {
    struct PassList { std::vector<Brick*> bricks; std::vector<uint64_t> ids; };
    std::vector<std::unique_ptr<PassList>> g_passLists;
    int g_passDepth = 0;
    struct PassScope {
        PassList& list;
        explicit PassScope(const std::vector<Brick*>& all) : list(Take()) {
            list.bricks.assign(all.begin(), all.end());
            list.ids.resize(all.size());
            for (size_t i = 0; i < all.size(); ++i) list.ids[i] = all[i]->id;
        }
        ~PassScope() { --g_passDepth; }
        static PassList& Take() {
            if ((int)g_passLists.size() <= g_passDepth) g_passLists.push_back(std::make_unique<PassList>());
            return *g_passLists[(size_t)g_passDepth++];
        }
    };
    // a component callback without std::function (this runs for every component, several times a frame)
    template<class F> inline void Guarded(Component* c, const char* what, F f)
    {
        try { f(); return; }
        catch (const std::exception& e) {
            Log::Error("Exception in %s.%s() on brick '%s': %s  -> component disabled",
                       c->TypeName(), what, c->GetBrick() ? c->GetBrick()->name.c_str() : "?", e.what());
        }
        catch (...) {
            Log::Error("Unknown exception in %s.%s() on brick '%s'  -> component disabled",
                       c->TypeName(), what, c->GetBrick() ? c->GetBrick()->name.c_str() : "?");
        }
        c->enabled = false;
    }
}

void Scene::RunStartIfNeeded()
{
    PassScope pass(AllBricksCached());
    const uint64_t destroyedBefore = m_destroyCount;
    for (size_t k = 0; k < pass.list.bricks.size(); ++k) {
        uint64_t id = pass.list.ids[k];
        Brick* b = pass.list.bricks[k];
        if (m_destroyCount != destroyedBefore && !(b = Find(id))) continue;
        if (!b->IsActiveInHierarchy()) continue;
        for (size_t i = 0; i < b->m_components.size(); ++i) {
            Component* c = b->m_components[i].get();
            if (!c->m_awoken) {
                c->m_awoken = true;
                Watchdog::Step("Awake", c->TypeName());
                Guarded(c, "Awake", [c] { c->Awake(); });
                if (m_destroyCount != destroyedBefore && !Find(id)) break;
            }
            if (c->enabled && !c->m_started) {
                c->m_started = true;
                Watchdog::Step("Start", c->TypeName());
                Guarded(c, "Start", [c] { c->Start(); });
                if (m_destroyCount != destroyedBefore && !Find(id)) break;
            }
        }
    }
}

// Calls fn on every component of every active brick (fn checks enabled / started).
// Safe even if a component destroys bricks (Immediate mode) while we iterate.
template<class Fn>
static void ForEachLiveComponent(Scene& scene, uint64_t (Scene::*destroyed)() const, Fn fn)
{
    PassScope pass(scene.AllBricksCached());
    const uint64_t before = (scene.*destroyed)();
    for (size_t k = 0; k < pass.list.bricks.size(); ++k) {
        uint64_t id = pass.list.ids[k];
        Brick* b = pass.list.bricks[k];
        if ((scene.*destroyed)() != before && !(b = scene.Find(id))) continue;
        if (!b->IsActiveInHierarchy()) continue;
        for (size_t i = 0; i < b->GetComponents().size(); ++i) {
            Component* c = b->GetComponents()[i].get();
            fn(c);
            if ((scene.*destroyed)() != before && !scene.Find(id)) break;
        }
    }
}

void Scene::Step() { if (m_playing && m_paused) m_stepOnce = true; }

void Scene::Tick(float dt)
{
    if (!m_playing) return;
    if (m_paused && !m_stepOnce) return;
    if (m_stepOnce) { dt = fixedTimestep; m_stepOnce = false; }
    dt = std::min(dt, 0.25f);   // after a breakpoint/hitch, don't simulate a huge jump
    m_time += dt;

    RunStartIfNeeded();

    // Fixed steps (physics rate, Project Settings > Physics > Fixed Timestep)
    m_fixedAccumulator += dt;
    int steps = 0;
    while (m_fixedAccumulator >= fixedTimestep && steps < maxFixedStepsPerFrame) {
        float fdt = fixedTimestep;
        ForEachLiveComponent(*this, &Scene::DestroyCount, [&](Component* c) {
            if (c->enabled && c->m_started) { Watchdog::Step("FixedUpdate", c->TypeName()); Guarded(c, "FixedUpdate", [c, fdt] { c->FixedUpdate(fdt); }); }
        });
        for (SceneSystem* s : SceneSystem::All()) {
            Watchdog::Step("FixedUpdate (system)", s->Name());
            try { s->FixedUpdate(*this, fixedTimestep); }
            catch (const std::exception& e) { Log::Error("Exception in system %s: %s", s->Name(), e.what()); }
        }
        m_fixedAccumulator -= fixedTimestep;
        ++steps;
    }
    if (steps == maxFixedStepsPerFrame) m_fixedAccumulator = 0.0f;

    ForEachLiveComponent(*this, &Scene::DestroyCount, [&](Component* c) {
        if (c->enabled && c->m_started) { Watchdog::Step("Update", c->TypeName()); Guarded(c, "Update", [c, dt] { c->Update(dt); }); }
    });
    for (SceneSystem* s : SceneSystem::All()) {
        Watchdog::Step("Update (system)", s->Name());
        try { s->Update(*this, dt); }
        catch (const std::exception& e) { Log::Error("Exception in system %s: %s", s->Name(), e.what()); }
    }
    ForEachLiveComponent(*this, &Scene::DestroyCount, [&](Component* c) {
        if (c->enabled && c->m_started) { Watchdog::Step("LateUpdate", c->TypeName()); Guarded(c, "LateUpdate", [c, dt] { c->LateUpdate(dt); }); }
    });

    Watchdog::Step("removing destroyed bricks");
    CollectGarbage();
    Watchdog::Step("the frame: after the scene update");
}

} // namespace BE
