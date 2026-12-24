#include "Scene/ComponentRegistry.h"
#include "Scene/Component.h"
#include "Core/Log.h"
#include <map>
#include <algorithm>

namespace BE {

namespace {
    // Function-local static: created on first use, so it already exists when
    // the static REGISTER_COMPONENT objects run at startup.
    std::map<std::string, ComponentInfo>& Registry() {
        static std::map<std::string, ComponentInfo> s_registry;
        return s_registry;
    }
    std::string g_loadingModule;
}

void ComponentRegistry::SetLoadingModule(const std::string& m) { g_loadingModule = m; }

void ComponentRegistry::Register(const ComponentInfo& infoIn)
{
    ComponentInfo info = infoIn;
    info.module = g_loadingModule;

    auto& reg = Registry();
    auto it = reg.find(info.name);
    if (it != reg.end()) {
        // A newer build of the same library replaces the old entry.
        if (it->second.module == info.module) { it->second = info; return; }
        Log::Error("Component name '%s' is used twice (in %s and %s). Rename one of them.",
                   info.name.c_str(), it->second.module.c_str(), info.module.c_str());
        return;
    }
    reg[info.name] = info;
}

void ComponentRegistry::Unregister(const std::string& name, const void* owner)
{
    auto& reg = Registry();
    auto it = reg.find(name);
    if (it != reg.end() && it->second.owner == owner)
        reg.erase(it);
}

const ComponentInfo* ComponentRegistry::Find(const std::string& name)
{
    auto& reg = Registry();
    auto it = reg.find(name);
    return it == reg.end() ? nullptr : &it->second;
}

std::unique_ptr<Component> ComponentRegistry::Create(const std::string& name)
{
    const ComponentInfo* info = Find(name);
    if (!info) return nullptr;
    return info->create();
}

std::vector<const ComponentInfo*> ComponentRegistry::All()
{
    std::vector<const ComponentInfo*> out;
    for (auto& kv : Registry()) out.push_back(&kv.second);
    std::sort(out.begin(), out.end(), [](const ComponentInfo* a, const ComponentInfo* b) {
        return a->menuPath < b->menuPath;
    });
    return out;
}

} // namespace BE
