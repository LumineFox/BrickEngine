// =============================================================================
//  InspectorReflector.h  -  Draws a component's Reflect() fields as ImGui
//  widgets (two columns: label | value), Unity Inspector style.
// =============================================================================
#pragma once
#include "Core/Reflect.h"
#include <functional>
#include <vector>

namespace BE {

class Scene;

class InspectorReflector : public Reflector {
public:
    // onBeginEdit: called right before a value starts changing (for Undo)
    InspectorReflector(Scene* scene, std::function<void()> onBeginEdit);
    ~InspectorReflector() override;

    void Begin(const char* tableId);   // starts the 2-column table
    void End();

    void Field(const char* n, bool& v,        const FieldOptions& o = {}) override;
    void Field(const char* n, int& v,         const FieldOptions& o = {}) override;
    void Field(const char* n, float& v,       const FieldOptions& o = {}) override;
    void Field(const char* n, std::string& v, const FieldOptions& o = {}) override;
    void Field(const char* n, vec2& v,        const FieldOptions& o = {}) override;
    void Field(const char* n, vec3& v,        const FieldOptions& o = {}) override;
    void Field(const char* n, vec4& v,        const FieldOptions& o = {}) override;
    void Enum (const char* n, int& v, std::initializer_list<const char*> options) override;
    void EnumList(const char* n, int& v, const std::vector<std::string>& options) override;
    void Asset(const char* n, std::string& path, const char* extensions) override;
    void BrickRef(const char* n, uint64_t& id) override;
    void Properties(const char* n, std::map<std::string, vec4>& values,
                    const std::vector<ShaderProperty>& props) override;
    bool BeginList(const char* n, size_t& count) override;
    bool BeginElement(size_t index, const char* label) override;
    void EndElement() override;
    void EndList() override;
    void Textures(const char* n, std::map<std::string, std::string>& textures,
                  const std::vector<ShaderProperty>& props) override;
    void Header(const char* text) override;
    bool Module(const char* name, bool* enabled) override;
    void EndModule() override;
    void Info(const char* text) override;
    bool Button(const char* label) override;

private:
    bool Row(const char* label, const FieldOptions& o);   // label column; returns false if hidden
    void AfterWidget(bool edited);
    Scene* m_scene;
    std::function<void()> m_onBeginEdit;
    bool m_inTable = false;
    std::vector<bool> m_listHadTable;
    std::vector<bool> m_moduleDisabled;
};

// Small helper also used by the Transform section
// activated = a drag/typing just started this frame (for Undo)
bool DragVec3Colored(const char* id, vec3& v, float speed, bool* activated = nullptr);

} // namespace BE
