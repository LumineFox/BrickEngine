// =============================================================================
//  ComponentRegistry.h  -  The list of every component type the engine knows.
//
//  REGISTER_COMPONENT(...) adds a type when its library is loaded:
//      tmp/Build/Plugins.<so|dll>      <- the project's Plugins/ folder
//      tmp/Build/GameScripts.<so|dll>  <- the project's Assets/ folder
//  When a library is unloaded for a hot reload, its types are removed again
//  automatically (the registrar's destructor runs).
// =============================================================================
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <functional>

namespace BE {

class Component;

struct ComponentInfo {
    std::string name;       // "BoxCollider"
    std::string menuPath;   // "Physics/Box Collider"
    std::function<std::unique_ptr<Component>()> create;
    std::string module;     // "Plugins" or "Scripts" (which library registered it)
    const void* owner = nullptr;       // the registrar that added it
};

class ComponentRegistry {
public:
    static void Register(const ComponentInfo& info);
    static void Unregister(const std::string& name, const void* owner);

    static const ComponentInfo*              Find(const std::string& name);
    static std::unique_ptr<Component>        Create(const std::string& name);
    static std::vector<const ComponentInfo*> All();   // sorted by menu path

    // Set by the module loader while a library is being opened.
    static void SetLoadingModule(const std::string& moduleName);
};

template<class T>
struct ComponentRegistrar {
    ComponentRegistrar(const char* name, const char* menuPath) {
        ComponentInfo info;
        info.name = name;
        info.menuPath = menuPath;
        info.create = []() -> std::unique_ptr<Component> { return std::unique_ptr<Component>(new T()); };
        info.owner = this;
        ComponentRegistry::Register(info);
    }
    ~ComponentRegistrar() { ComponentRegistry::Unregister(T::StaticTypeName(), this); }
};

} // namespace BE
