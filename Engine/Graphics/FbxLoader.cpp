#include "Graphics/FbxLoader.h"
#include "Core/Files.h"
#include "Graphics/Mesh.h"
#include "Core/Log.h"
#include "ufbx/ufbx.h"
#include <unordered_map>
#include <algorithm>

namespace BE {
namespace Fbx {

static mat4 ToMat4(const ufbx_matrix& m)
{
    // ufbx_matrix: 3 columns of rotation/scale + translation column (row-major 3x4)
    mat4 r(1.0f);
    for (int c = 0; c < 4; ++c) {
        r[c][0] = (float)m.cols[c].x;
        r[c][1] = (float)m.cols[c].y;
        r[c][2] = (float)m.cols[c].z;
    }
    return r;
}

static vec3 ToVec3(const ufbx_vec3& v) { return vec3((float)v.x, (float)v.y, (float)v.z); }

static ufbx_scene* LoadScene(const std::string& path, std::string& error)
{
    ufbx_load_opts opts = {};
    opts.target_axes = ufbx_axes_right_handed_y_up;   // engine: +Y up, right-handed
    opts.target_unit_meters = 1.0f;                   // FBX is often in centimeters
    opts.space_conversion = UFBX_SPACE_CONVERSION_ADJUST_TRANSFORMS;
    opts.generate_missing_normals = true;
    opts.load_external_files = false;
    // a damaged / hostile file can't make the editor use more than this much memory while reading it
    opts.temp_allocator.memory_limit   = (size_t)4 << 30;
    opts.result_allocator.memory_limit = (size_t)4 << 30;
    ufbx_error err;
    std::string bytes;                                                // from the game archive or the disk
    if (!Files::ReadAll(path, bytes)) { error = "file not found"; return nullptr; }
    ufbx_scene* scene = ufbx_load_memory(bytes.data(), bytes.size(), &opts, &err);
    if (!scene) {
        char buf[512];
        ufbx_format_error(buf, sizeof(buf), &err);
        error = buf;
    }
    return scene;
}

// ---- Static mesh: every mesh in the file, baked into one ----------------------
Mesh* LoadStatic(const std::string& path)
{
    std::string error;
    ufbx_scene* scene = LoadScene(path, error);
    if (!scene) { Log::Error("Could not read FBX %s: %s", path.c_str(), error.c_str()); return nullptr; }

    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    std::vector<uint32_t> tri;
    for (size_t n = 0; n < scene->nodes.count; ++n) {
        ufbx_node* node = scene->nodes.data[n];
        ufbx_mesh* mesh = node->mesh;
        if (!mesh) continue;
        mat4 toWorld = ToMat4(node->geometry_to_world);
        mat3 normalM = glm::transpose(glm::inverse(mat3(toWorld)));
        tri.resize(mesh->max_face_triangles * 3);
        for (size_t f = 0; f < mesh->faces.count; ++f) {
            uint32_t count = ufbx_triangulate_face(tri.data(), tri.size(), mesh, mesh->faces.data[f]);
            for (uint32_t k = 0; k < count * 3; ++k) {
                uint32_t ix = tri[k];
                Vertex v{};
                v.position = vec3(toWorld * vec4(ToVec3(ufbx_get_vertex_vec3(&mesh->vertex_position, ix)), 1.0f));
                v.normal = mesh->vertex_normal.exists ? glm::normalize(normalM * ToVec3(ufbx_get_vertex_vec3(&mesh->vertex_normal, ix))) : vec3(0, 1, 0);
                if (mesh->vertex_uv.exists) { ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ix); v.uv = vec2((float)uv.x, (float)uv.y); }
                idx.push_back((uint32_t)verts.size());
                verts.push_back(v);
            }
        }
    }
    ufbx_free_scene(scene);
    if (verts.empty()) { Log::Error("FBX has no meshes: %s", path.c_str()); return nullptr; }
    Mesh* m = new Mesh();
    m->Upload(verts, idx);
    m->path = path;
    Log::Info("Loaded model %s (%zu triangles)", path.c_str(), idx.size() / 3);
    return m;
}

// ---- Skinned mesh + skeleton ----------------------------------------------------
bool LoadSkinned(const std::string& path, int maxWeights, SkinData& out, std::string& error)
{
    ufbx_scene* scene = LoadScene(path, error);
    if (!scene) return false;
    maxWeights = std::clamp(maxWeights, 1, 4);

    // 1) Which nodes belong to the skeleton: every bone, every node a skin
    //    cluster points at, every unskinned mesh node - plus all their parents.
    std::unordered_map<const ufbx_node*, bool> needed;
    auto markWithParents = [&](const ufbx_node* n) {
        for (; n && !n->is_root; n = n->parent) needed[n] = true;
    };
    for (size_t i = 0; i < scene->nodes.count; ++i) {
        ufbx_node* n = scene->nodes.data[i];
        bool rigidMesh = n->mesh && n->mesh->skin_deformers.count == 0;   // unskinned meshes follow their own node
        if (n->bone || rigidMesh) markWithParents(n);
        if (n->mesh)
            for (size_t s = 0; s < n->mesh->skin_deformers.count; ++s)
                for (size_t c = 0; c < n->mesh->skin_deformers.data[s]->clusters.count; ++c)
                    markWithParents(n->mesh->skin_deformers.data[s]->clusters.data[c]->bone_node);
    }

    // 2) Walk the node tree (parents before children) and number the bones.
    std::unordered_map<const ufbx_node*, int> boneIndex;
    std::vector<const ufbx_node*> stack;
    for (size_t i = scene->root_node->children.count; i-- > 0;) stack.push_back(scene->root_node->children.data[i]);
    while (!stack.empty()) {
        const ufbx_node* n = stack.back();
        stack.pop_back();
        if (!needed.count(n)) continue;
        FoundationBone b;
        b.name = std::string(n->name.data, n->name.length);
        if (b.name.empty()) b.name = "Bone" + std::to_string(out.bones.size());
        auto p = boneIndex.find(n->parent);
        b.parent = p != boneIndex.end() ? p->second : -1;
        b.position = ToVec3(n->local_transform.translation);
        const ufbx_quat& q = n->local_transform.rotation;
        b.rotation = quat((float)q.w, (float)q.x, (float)q.y, (float)q.z);
        b.scale = ToVec3(n->local_transform.scale);
        boneIndex[n] = (int)out.bones.size();
        out.bones.push_back(b);
        for (size_t c = n->children.count; c-- > 0;) stack.push_back(n->children.data[c]);
    }

    // 3) Triangles + joints for every mesh in the file
    std::vector<uint32_t> tri;
    for (size_t i = 0; i < scene->nodes.count; ++i) {
        const ufbx_node* node = scene->nodes.data[i];
        const ufbx_mesh* mesh = node->mesh;
        if (!mesh) continue;
        const ufbx_skin_deformer* skin = mesh->skin_deformers.count ? mesh->skin_deformers.data[0] : nullptr;

        uint32_t jointBase = (uint32_t)out.joints.size();
        if (skin) {
            for (size_t c = 0; c < skin->clusters.count; ++c) {
                const ufbx_skin_cluster* cl = skin->clusters.data[c];
                auto it = boneIndex.find(cl->bone_node);
                out.joints.push_back({ it != boneIndex.end() ? it->second : -1, ToMat4(cl->geometry_to_bone) });
            }
        } else {
            // Not skinned: the whole mesh follows its own node (rigid)
            out.joints.push_back({ boneIndex[node], ToMat4(node->geometry_to_node) });
        }

        tri.resize(mesh->max_face_triangles * 3);
        for (size_t f = 0; f < mesh->faces.count; ++f) {
            uint32_t count = ufbx_triangulate_face(tri.data(), tri.size(), mesh, mesh->faces.data[f]);
            for (uint32_t k = 0; k < count * 3; ++k) {
                uint32_t ix = tri[k];
                SkinVertex v{};
                v.position = ToVec3(ufbx_get_vertex_vec3(&mesh->vertex_position, ix));
                v.normal = mesh->vertex_normal.exists ? ToVec3(ufbx_get_vertex_vec3(&mesh->vertex_normal, ix)) : vec3(0, 1, 0);
                if (mesh->vertex_uv.exists) { ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ix); v.uv = vec2((float)uv.x, (float)uv.y); }
                v.joints = vec4((float)jointBase, 0, 0, 0);
                v.weights = vec4(1, 0, 0, 0);
                if (skin) {
                    uint32_t vertex = mesh->vertex_indices.data[ix];
                    const ufbx_skin_vertex& sv = skin->vertices.data[vertex];
                    float total = 0.0f;
                    int used = 0;
                    v.weights = vec4(0.0f);
                    for (uint32_t w = 0; w < sv.num_weights && used < maxWeights; ++w, ++used) {   // sorted, biggest first
                        const ufbx_skin_weight& sw = skin->weights.data[sv.weight_begin + w];
                        v.joints[used] = (float)(jointBase + sw.cluster_index);
                        v.weights[used] = (float)sw.weight;
                        total += (float)sw.weight;
                    }
                    if (total > 0.0f) v.weights /= total;
                    else { v.joints = vec4(0.0f); v.weights = vec4(0.0f); }   // no weights: shader keeps it in place
                }
                out.indices.push_back((uint32_t)out.vertices.size());
                out.vertices.push_back(v);
            }
        }
    }
    ufbx_free_scene(scene);
    if (out.vertices.empty()) { error = "the FBX contains no meshes"; return false; }
    return true;
}

} // namespace Fbx
} // namespace BE
