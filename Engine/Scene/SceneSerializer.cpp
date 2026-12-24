#include "Scene/SceneSerializer.h"
#include "Core/Files.h"
#include "Scene/UILayer.h"
#include "Core/Log.h"
#include <sstream>
#include <fstream>
#include <unordered_map>

namespace BE {
namespace SceneSerializer {

static Json Vec3ToJson(const vec3& v) { return Json::array({ v.x, v.y, v.z }); }
static vec3 JsonToVec3(const Json& j, const vec3& fallback)
{
    if (!j.is_array() || j.size() < 3) return fallback;
    return vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

Json SerializeComponent(Component* c)
{
    Json j;
    if (auto* missing = dynamic_cast<MissingComponent*>(c)) {
        j["type"] = missing->missingType;
        j["enabled"] = missing->wasEnabled;
        if (missing->IsHidden()) j["hidden"] = true;
        j["data"] = missing->data;
        return j;
    }
    j["type"] = c->TypeName();
    j["enabled"] = c->enabled;
    if (c->IsHidden()) j["hidden"] = true;
    Json data = Json::object();
    JsonWriter writer(data);
    c->Reflect(writer);
    j["data"] = data;
    return j;
}

std::unique_ptr<Component> DeserializeComponent(const Json& j)
{
    std::string type = j.value("type", "");
    bool enabled = j.value("enabled", true);
    bool hidden = j.value("hidden", false);
    Json data = j.contains("data") ? j["data"] : Json::object();

    std::unique_ptr<Component> c = ComponentRegistry::Create(type);
    if (!c) {
        auto missing = std::make_unique<MissingComponent>();
        missing->missingType = type;
        missing->data = data;
        missing->wasEnabled = enabled;
        if (hidden) missing->SetHidden(true);
        return missing;
    }
    c->enabled = enabled;
    if (hidden) c->SetHidden(true);
    JsonReader reader(data);
    c->Reflect(reader);
    return c;
}

static Json SerializeBrick(const Brick* b)
{
    Json j;
    j["id"] = b->id;
    j["name"] = b->name;
    j["active"] = b->active;
    if (b->hideInExplorer) j["hidden"] = true;
    j["parent"] = b->GetParent() ? b->GetParent()->id : 0;
    j["transform"] = {
        { "position", Vec3ToJson(b->transform.position) },
        { "rotation", Vec3ToJson(b->transform.rotation) },
        { "scale",    Vec3ToJson(b->transform.scale) },
    };
    Json comps = Json::array();
    for (auto& c : b->GetComponents()) comps.push_back(SerializeComponent(c.get()));
    j["components"] = comps;
    return j;
}

static void CollectTree(const Brick* b, Json& out)
{
    out.push_back(SerializeBrick(b));
    for (const Brick* c : b->GetChildren()) CollectTree(c, out);
}

Json SerializeScene(const Scene& scene)
{
    Json j;
    j["format"] = "BrickScene";
    j["version"] = 1;
    j["name"] = scene.name;
    Json bricks = Json::array();
    for (const Brick* r : scene.Roots()) CollectTree(r, bricks);   // parents always before children
    j["bricks"] = bricks;
    if (!scene.UI().Empty()) j["ui"] = scene.UI().Save();   // UI layers (their own object system)
    return j;
}

Json SerializeBrickTree(const Brick* brick)
{
    Json bricks = Json::array();
    CollectTree(brick, bricks);
    return bricks;
}

// Creates bricks from a list (parents first). Returns the first created brick.
static Brick* BuildBricks(Scene& scene, const Json& list, Brick* rootParent, bool newIds)
{
    // Bricks inside bricks: the editor walks the tree recursively, so a file nesting thousands of
    // levels deep would overflow the stack. Deeper ones are attached at the deepest allowed level.
    const int kMaxDepth = 512;
    std::unordered_map<uint64_t, Brick*> created;   // saved id -> brick
    std::unordered_map<const Brick*, int> depthOf;
    Brick* first = nullptr;
    bool warnedDepth = false;
    if (!list.is_array()) return nullptr;
    for (const Json& jb : list) {
        if (!jb.is_object()) continue;
        uint64_t savedId  = jb.value("id", (uint64_t)0);
        uint64_t parentId = jb.value("parent", (uint64_t)0);
        Brick* parent = rootParent;
        auto it = created.find(parentId);
        if (it != created.end()) parent = it->second;
        int depth = parent && depthOf.count(parent) ? depthOf[parent] + 1 : 0;
        if (depth >= kMaxDepth) {
            while (parent && depthOf.count(parent) && depthOf[parent] >= kMaxDepth - 1) parent = parent->GetParent();
            depth = parent && depthOf.count(parent) ? depthOf[parent] + 1 : 0;
            if (!warnedDepth) { Log::Warn("Scene nests bricks more than %d levels deep - the deepest were moved up", kMaxDepth); warnedDepth = true; }
        }

        Brick* b = scene.CreateBrick(jb.value("name", std::string("Brick")), parent, newIds ? 0 : savedId);
        b->active = jb.value("active", true);
        b->hideInExplorer = jb.value("hidden", false);
        if (jb.contains("transform")) {
            const Json& t = jb["transform"];
            if (t.contains("position")) b->transform.position = JsonToVec3(t["position"], vec3(0.0f));
            if (t.contains("rotation")) b->transform.rotation = JsonToVec3(t["rotation"], vec3(0.0f));
            if (t.contains("scale"))    b->transform.scale    = JsonToVec3(t["scale"],    vec3(1.0f));
        }
        if (jb.contains("components"))
            for (const Json& jc : jb["components"])
                b->AttachComponent(DeserializeComponent(jc));

        created[savedId] = b;
        depthOf[b] = depth;
        if (!first) first = b;
    }
    return first;
}

void DeserializeScene(Scene& scene, const Json& j)
{
    scene.Clear();
    scene.name = j.value("name", std::string("Untitled"));
    if (j.contains("bricks")) BuildBricks(scene, j["bricks"], nullptr, false);
    if (j.contains("ui")) scene.UI().Load(j["ui"]);
}

Brick* InstantiateBrickTree(Scene& scene, const Json& tree, Brick* parent, bool newIds)
{
    return BuildBricks(scene, tree, parent, newIds);
}

bool SaveToFile(const Scene& scene, const std::string& path)
{
    // all or nothing: a crash or a full disk mid-save leaves the previous version of the scene
    if (!Files::WriteAtomic(path, SerializeScene(scene).dump(2))) { Log::Error("Could not write scene: %s", path.c_str()); return false; }
    Log::Info("Saved scene %s", path.c_str());
    return true;
}

bool LoadFromFile(Scene& scene, const std::string& path)
{
    std::string fText_;   // the game archive first (built games), then the disk
    bool fFound_ = Files::ReadAll(path, fText_);
    std::istringstream f(fText_);
    if (!fFound_) { Log::Error("Could not open scene: %s", path.c_str()); return false; }
    try {
        Json j = Json::parse(f);
        DeserializeScene(scene, j);
        scene.path = path;
        Log::Info("Opened scene %s (%zu bricks)", path.c_str(), scene.BrickCount());
        return true;
    } catch (const std::exception& e) {
        Log::Error("Scene file is broken (%s): %s", path.c_str(), e.what());
        return false;
    }
}

} // namespace SceneSerializer
} // namespace BE
