#include "Brickgamelibs/Windows.h"
#include "Core/Files.h"
#include "Windows/WindowPopup.h"
#include "Scene/Scene.h"
#include "Core/Log.h"
#include "Core/JsonReflect.h"
#include <sstream>
#include <map>
#include <set>
#include <fstream>
#include <filesystem>

namespace BE {

static void WarnOnce(const std::string& msg)
{
    static std::set<std::string> warned;
    if (warned.insert(msg).second) Log::Warn("%s", msg.c_str());
}

// ================================ Popups =====================================
WindowPopup* Popups::Get(const Brick* b)
{
    WindowPopup* w = b ? b->GetComponent<WindowPopup>() : nullptr;
    if (!w) WarnOnce("Popups: brick '" + (b ? b->name : std::string("null")) + "' has no Window Popup component");
    return w;
}

void   Popups::Open(Brick* b)          { if (WindowPopup* w = Get(b)) w->Open(); }
void   Popups::Close(Brick* b)         { if (WindowPopup* w = Get(b)) w->Close(); }
void   Popups::Toggle(Brick* b)        { if (WindowPopup* w = Get(b)) w->Toggle(); }
bool   Popups::IsOpen(const Brick* b)  { WindowPopup* w = Get(b); return w && w->IsOpen(); }
Scene* Popups::SceneOf(const Brick* b) { WindowPopup* w = Get(b); return w ? w->PopupScene() : nullptr; }

Brick* Popups::FindIn(const Brick* popupBrick, const std::string& name)
{
    Scene* s = SceneOf(popupBrick);
    if (!s) { WarnOnce("Popups::FindIn: the window on '" + (popupBrick ? popupBrick->name : std::string("null")) + "' isn't open"); return nullptr; }
    return s->FindByName(name);
}

Scene* Popups::MainScene()
{
    const auto& playing = Scene::PlayingScenes();
    return playing.empty() ? nullptr : playing.front();
}

Brick* Popups::FindInMain(const std::string& name)
{
    Scene* s = MainScene();
    return s ? s->FindByName(name) : nullptr;
}

bool Popups::InPopup()
{
    Scene* active = Scene::Active();
    return active && active != MainScene();
}

void Popups::CloseThisWindow()
{
    Scene* active = Scene::Active();
    for (WindowPopup* w : WindowPopup::OpenPopups())
        if (w->PopupScene() == active && !w->IsSameScene()) { w->Close(); return; }
    WarnOnce("Popups::CloseThisWindow: the script isn't running inside a Window Popup's scene");
}

// =============================== GameData ====================================
namespace {
    std::map<std::string, FieldValue>& Store()
    {
        static std::map<std::string, FieldValue> s;
        return s;
    }
    // A fresh store for every Play session (Window Popup scenes join the session, they don't reset it)
    class GameDataSystem : public SceneSystem {
    public:
        const char* Name() const override { return "GameData"; }
        void OnBeginPlay(Scene&) override { if (Scene::PlayingScenes().size() <= 1) Store().clear(); }
    };
}
REGISTER_SYSTEM(GameDataSystem)

void       GameData::Set(const std::string& key, const FieldValue& v) { Store()[key] = v; }
FieldValue GameData::Get(const std::string& key)  { auto it = Store().find(key); return it == Store().end() ? FieldValue() : it->second; }
bool       GameData::Has(const std::string& key)  { return Store().count(key) != 0; }
void       GameData::Remove(const std::string& key) { Store().erase(key); }
void       GameData::Clear()                      { Store().clear(); }

std::vector<std::string> GameData::Keys()
{
    std::vector<std::string> out;
    for (auto& kv : Store()) out.push_back(kv.first);
    return out;
}

bool GameData::SaveToFile(const std::string& path)
{
    Json j = Json::object();
    for (auto& [key, v] : Store()) {
        switch (v.type) {
            case FieldValue::Bool:   j[key] = v.number != 0.0; break;
            case FieldValue::Number: if (v.integer) j[key] = (long long)v.number; else j[key] = v.number; break;
            case FieldValue::Text:   j[key] = v.text; break;
            case FieldValue::Vec2:   j[key] = { v.vec.x, v.vec.y }; break;
            case FieldValue::Vec3:   j[key] = { v.vec.x, v.vec.y, v.vec.z }; break;
            case FieldValue::Vec4:   j[key] = { v.vec.x, v.vec.y, v.vec.z, v.vec.w }; break;
            default: break;                                        // bricks / nothing: not saved
        }
    }
    std::error_code ec;
    std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    if (!Files::WriteAtomic(path, j.dump(2) + "\n")) { Log::Error("GameData: can't write %s", path.c_str()); return false; }
    return true;   // written all at once: a crash mid-save keeps the previous save
}

bool GameData::LoadFromFile(const std::string& path)
{
    std::string fText_;   // the game archive first (built games), then the disk
    bool fFound_ = Files::ReadAll(path, fText_);
    std::istringstream f(fText_);
    if (!fFound_) return false;                                          // no file yet: not an error
    try {
        Json j = Json::parse(f);
        for (auto it = j.begin(); it != j.end(); ++it) {
            const Json& v = it.value();
            if (v.is_boolean())             Store()[it.key()] = FieldValue(v.get<bool>());
            else if (v.is_number_integer()) Store()[it.key()] = FieldValue((int)v.get<long long>());
            else if (v.is_number())         Store()[it.key()] = FieldValue(v.get<double>());
            else if (v.is_string())         Store()[it.key()] = FieldValue(v.get<std::string>());
            else if (v.is_array() && v.size() >= 2 && v.size() <= 4) {
                float c[4] = { 0, 0, 0, 0 };
                for (size_t i = 0; i < v.size(); ++i) c[i] = v[i].is_number() ? v[i].get<float>() : 0.0f;
                if (v.size() == 2)      Store()[it.key()] = FieldValue(vec2(c[0], c[1]));
                else if (v.size() == 3) Store()[it.key()] = FieldValue(vec3(c[0], c[1], c[2]));
                else                    Store()[it.key()] = FieldValue(vec4(c[0], c[1], c[2], c[3]));
            }
        }
        return true;
    } catch (const std::exception& e) {
        Log::Error("GameData: %s is not valid JSON: %s", path.c_str(), e.what());
        return false;
    }
}

} // namespace BE
