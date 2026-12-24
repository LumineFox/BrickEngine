// =============================================================================
//  SceneSerializer.h  -  Saves / loads scenes as readable JSON (.scene files).
//
//  Also used for: Play mode (snapshot on Play, restore on Stop), Undo,
//  Duplicate, and keeping your scene intact while scripts hot-reload.
// =============================================================================
#pragma once
#include "Scene/Scene.h"
#include "Core/JsonReflect.h"

namespace BE {

// Placeholder for a component whose type no longer exists (e.g. a script that
// failed to compile).  Keeps the saved data so nothing is lost; once the type
// exists again, reloading the scene turns it back into the real component.
class MissingComponent : public Component {
    BRICK_COMPONENT(MissingComponent)
public:
    std::string missingType;
    Json        data;
    bool        wasEnabled = true;
};

namespace SceneSerializer {
    Json SerializeScene(const Scene& scene);
    void DeserializeScene(Scene& scene, const Json& json);   // clears the scene first

    Json SerializeComponent(Component* c);
    std::unique_ptr<Component> DeserializeComponent(const Json& json);

    // A brick and all its children (for Duplicate / prefabs later)
    Json   SerializeBrickTree(const Brick* brick);
    Brick* InstantiateBrickTree(Scene& scene, const Json& tree, Brick* parent, bool newIds);

    bool SaveToFile(const Scene& scene, const std::string& path);
    bool LoadFromFile(Scene& scene, const std::string& path);
}

} // namespace BE
