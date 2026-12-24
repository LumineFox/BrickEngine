#include "Skinning/SkinSkeleton.h"
#include "Graphics/SkinmeshFoundation.h"
#include "Graphics/Assets.h"
#include "Graphics/DebugDraw.h"
#include "Scene/Brick.h"
#include "Core/Log.h"
#include <cstdio>

namespace BE {

static std::string HashText(uint64_t h)
{
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)h);
    return buf;
}

bool SkinSkeleton::Matches(const SkinmeshFoundation& f) const
{
    return bones.size() == f.bones.size() && structureId == HashText(f.structureHash);
}

void SkinSkeleton::BuildFrom(const SkinmeshFoundation& f)
{
    bones.clear();
    bones.reserve(f.bones.size());
    for (const FoundationBone& fb : f.bones) {
        SkinBone b;
        b.name = fb.name;
        b.parent = fb.parent;
        b.position = fb.position;
        b.rotation = QuatToEuler(fb.rotation);
        b.scale = fb.scale;
        bones.push_back(b);
    }
    foundation = f.path;
    structureId = HashText(f.structureHash);
    modelScale = f.importScale;
    if (highlightBone >= (int)bones.size()) highlightBone = -1;
    Log::Info("Skin Skeleton on '%s' received %zu bones from %s",
              GetBrick() ? GetBrick()->name.c_str() : "?", bones.size(), f.path.c_str());
}

void SkinSkeleton::ResetToRestPose()
{
    SkinmeshFoundation* f = Assets::GetFoundation(foundation);
    if (!f) { Log::Warn("Skin Skeleton: foundation '%s' isn't loaded", foundation.c_str()); return; }
    BuildFrom(*f);
}

int SkinSkeleton::FindBone(const std::string& name) const
{
    for (size_t i = 0; i < bones.size(); ++i) if (bones[i].name == name) return (int)i;
    return -1;
}

void SkinSkeleton::ComputeModelMatrices(std::vector<mat4>& out) const
{
    out.resize(bones.size());
    for (size_t i = 0; i < bones.size(); ++i) {
        const SkinBone& b = bones[i];
        mat4 local = TRS(b.position, b.rotation, b.scale);
        bool parentOk = b.parent >= 0 && b.parent < (int)i;   // parents always come first
        out[i] = parentOk ? out[(size_t)b.parent] * local : local;
    }
}

mat4 SkinSkeleton::BoneWorldMatrix(int index) const
{
    if (index < 0 || index >= (int)bones.size()) return GetBrick()->WorldMatrix();
    std::vector<mat4> model;
    ComputeModelMatrices(model);
    return GetBrick()->WorldMatrix() * glm::scale(mat4(1.0f), vec3(modelScale)) * model[(size_t)index];
}

vec3 SkinSkeleton::BoneWorldPosition(int index) const { return vec3(BoneWorldMatrix(index)[3]); }

void SkinSkeleton::Reflect(Reflector& r)
{
    r.Field("Show Bones", showBones);
    r.Field("Highlight Bone", highlightBone, Range(-1.0f, (float)bones.size() - 1.0f));
    if (r.Button("Reset To Rest Pose")) ResetToRestPose();

    if (!r.IsLoading()) {
        char info[256];
        std::snprintf(info, sizeof(info), bones.empty() ? "No bones yet - put a Skinmesh with a .sf foundation on this brick."
                                                        : "%zu bones from %s", bones.size(), foundation.c_str());
        r.Info(info);
    }

    // The long array: one entry per bone, edit any of them on the fly
    size_t count = bones.size();
    if (r.BeginList("Bones", count)) {
        if (r.IsLoading()) bones.resize(count);
        for (size_t i = 0; i < count; ++i) {
            SkinBone& b = bones[i];
            if (!r.BeginElement(i, b.name.c_str())) continue;
            r.Field("Name", b.name, ReadOnly());
            r.Field("Parent", b.parent, ReadOnly());
            r.Field("Position", b.position);
            r.Field("Rotation", b.rotation, FieldOptions{ 0, 0, 0.5f });
            r.Field("Scale", b.scale);
            r.EndElement();
        }
        r.EndList();
    }

    // Saved, but not shown (filled in automatically)
    if (r.IsLoading() || r.IsSaving()) {
        r.Field("Foundation", foundation);
        r.Field("Structure", structureId);
    }
}

void SkinSkeleton::DrawGizmos(bool selected)
{
    if ((!showBones && !selected) || bones.empty()) return;
    std::vector<mat4> model;
    ComputeModelMatrices(model);
    mat4 toWorld = GetBrick()->WorldMatrix() * glm::scale(mat4(1.0f), vec3(modelScale));

    DebugDraw::BeginOverlay();   // bones are inside the mesh: draw them on top
    vec4 boneColor = selected ? vec4(0.3f, 0.9f, 1.0f, 1.0f) : vec4(0.3f, 0.9f, 1.0f, 0.5f);
    for (size_t i = 0; i < bones.size(); ++i) {
        vec3 p = vec3(toWorld * model[i][3]);
        int parent = bones[i].parent;
        if (parent >= 0 && parent < (int)i) DebugDraw::Line(vec3(toWorld * model[(size_t)parent][3]), p, boneColor);
        bool hl = (int)i == highlightBone;
        DebugDraw::Sphere(p, hl ? 0.08f : 0.025f, hl ? vec4(1.0f, 0.85f, 0.2f, 1.0f) : boneColor, hl ? 16 : 8);
    }
    DebugDraw::EndOverlay();
}

REGISTER_COMPONENT(SkinSkeleton, "Skinning/Skin Skeleton")

} // namespace BE
