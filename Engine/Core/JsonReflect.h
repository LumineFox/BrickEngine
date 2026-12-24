// =============================================================================
//  JsonReflect.h  -  Reflectors that save fields to / load fields from JSON.
//  Used by the scene files, project settings and play-mode snapshots.
// =============================================================================
#pragma once
#include "Core/Reflect.h"
#include <nlohmann/json.hpp>

namespace BE {

using Json = nlohmann::json;

class JsonWriter : public Reflector {
public:
    ~JsonWriter() override;   // defined in Core/TypeAnchors.cpp (one type info for engine and game code)
    explicit JsonWriter(Json& out) { if (!out.is_object()) out = Json::object(); m_stack.push_back(&out); saving = true; }
    void Field(const char* n, bool& v,        const FieldOptions&) override { Top()[n] = v; }
    void Field(const char* n, int& v,         const FieldOptions&) override { Top()[n] = v; }
    void Field(const char* n, float& v,       const FieldOptions&) override { Top()[n] = v; }
    void Field(const char* n, std::string& v, const FieldOptions&) override { Top()[n] = v; }
    void Field(const char* n, vec2& v,        const FieldOptions&) override { Top()[n] = { v.x, v.y }; }
    void Field(const char* n, vec3& v,        const FieldOptions&) override { Top()[n] = { v.x, v.y, v.z }; }
    void Field(const char* n, vec4& v,        const FieldOptions&) override { Top()[n] = { v.x, v.y, v.z, v.w }; }
    void Enum (const char* n, int& v, std::initializer_list<const char*>) override { Top()[n] = v; }
    void Asset(const char* n, std::string& p, const char*) override { Top()[n] = p; }
    void BrickRef(const char* n, uint64_t& id) override { Top()[n] = id; }
    void Properties(const char* n, std::map<std::string, vec4>& values, const std::vector<ShaderProperty>&) override {
        Json obj = Json::object();
        for (auto& kv : values) obj[kv.first] = { kv.second.x, kv.second.y, kv.second.z, kv.second.w };
        Top()[n] = obj;
    }
    void Textures(const char* n, std::map<std::string, std::string>& textures, const std::vector<ShaderProperty>&) override {
        Json obj = Json::object();
        for (auto& kv : textures) if (!kv.second.empty()) obj[kv.first] = kv.second;
        Top()[n] = obj;
    }
    bool BeginList(const char* n, size_t&) override { Top()[n] = Json::array(); m_lists.push_back(&Top()[n]); return true; }
    bool BeginElement(size_t, const char*) override {
        Json* list = m_lists.back();
        list->push_back(Json::object());
        m_stack.push_back(&list->back());
        return true;
    }
    void EndElement() override { m_stack.pop_back(); }
    void EndList() override    { m_lists.pop_back(); }
private:
    Json& Top() { return *m_stack.back(); }
    std::vector<Json*> m_stack;   // object being written (top = current list element)
    std::vector<Json*> m_lists;
};

class JsonReader : public Reflector {
public:
    ~JsonReader() override;   // defined in Core/TypeAnchors.cpp (one type info for engine and game code)
    explicit JsonReader(const Json& in) { m_stack.push_back(&in); loading = true; }
    void Field(const char* n, bool& v,        const FieldOptions&) override { Get(n, v); }
    void Field(const char* n, int& v,         const FieldOptions&) override { Get(n, v); }
    void Field(const char* n, float& v,       const FieldOptions&) override { Get(n, v); }
    void Field(const char* n, std::string& v, const FieldOptions&) override { Get(n, v); }
    void Field(const char* n, vec2& v,        const FieldOptions&) override { GetVec(n, &v.x, 2); }
    void Field(const char* n, vec3& v,        const FieldOptions&) override { GetVec(n, &v.x, 3); }
    void Field(const char* n, vec4& v,        const FieldOptions&) override { GetVec(n, &v.x, 4); }
    void Enum (const char* n, int& v, std::initializer_list<const char*>) override { Get(n, v); }
    void Asset(const char* n, std::string& p, const char*) override { Get(n, p); }
    void BrickRef(const char* n, uint64_t& id) override { Get(n, id); }
    void Properties(const char* n, std::map<std::string, vec4>& values, const std::vector<ShaderProperty>&) override {
        const Json& in = Top();
        auto it = in.find(n);
        if (it == in.end() || !it->is_object()) return;
        for (auto p = it->begin(); p != it->end(); ++p) {
            vec4 v(0.0f);
            if (p->is_array()) for (size_t i = 0; i < 4 && i < p->size(); ++i) (&v.x)[i] = (*p)[i].get<float>();
            values[p.key()] = v;
        }
    }
    void Textures(const char* n, std::map<std::string, std::string>& textures, const std::vector<ShaderProperty>&) override {
        const Json& in = Top();
        auto it = in.find(n);
        if (it == in.end() || !it->is_object()) return;
        for (auto p = it->begin(); p != it->end(); ++p) if (p->is_string()) textures[p.key()] = p->get<std::string>();
    }
    bool BeginList(const char* n, size_t& count) override {
        const Json& in = Top();
        auto it = in.find(n);
        if (it == in.end() || !it->is_array()) return false;   // keep the current list
        count = it->size();
        m_lists.push_back(&*it);
        return true;
    }
    bool BeginElement(size_t index, const char*) override {
        const Json* list = m_lists.back();
        if (index >= list->size() || !(*list)[index].is_object()) return false;
        m_stack.push_back(&(*list)[index]);
        return true;
    }
    void EndElement() override { m_stack.pop_back(); }
    void EndList() override    { m_lists.pop_back(); }
private:
    const Json& Top() const { return *m_stack.back(); }
    template<class T> void Get(const char* n, T& v) {
        const Json& in = Top();
        auto it = in.find(n);
        if (it == in.end()) return;               // missing field -> keep default value
        try { v = it->get<T>(); } catch (...) {}  // wrong type -> keep default value
    }
    void GetVec(const char* n, float* f, size_t count) {
        const Json& in = Top();
        auto it = in.find(n);
        if (it == in.end() || !it->is_array()) return;
        for (size_t i = 0; i < count && i < it->size(); ++i)
            if ((*it)[i].is_number()) f[i] = (*it)[i].get<float>();
    }
    std::vector<const Json*> m_stack;
    std::vector<const Json*> m_lists;
};

} // namespace BE
