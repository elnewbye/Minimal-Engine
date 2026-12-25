#include "MeshKit.h"
#include "WorldKit.h"
#include "PhysicsKit.h"
#include "DrawKit.h"
#include <raymath.h>
#include <cmath>
#include <vector>
#include <unordered_map>
#include <algorithm>

namespace {

struct MeshKitVolume {
    uint32_t bodyId       = 0;
    Color    color        = LIME;
    bool     drawDebugBox = true;
};

struct MeshKitEntry {
    uint32_t                   id           = 0;
    MeshKitDesc                desc;
    uint32_t                   worldPieceId = 0;
    bool                       active       = true;
    std::vector<MeshKitVolume> volumes;
};

std::vector<MeshKitEntry>            g_entries;
std::unordered_map<uint32_t, size_t> g_idToIndex;
uint32_t                             g_nextId = 1;

// Converts a Raylib Vector3 into a PhysVec3.
static PhysVec3 ToPhys(Vector3 v) {
    return { v.x, v.y, v.z };
}

// Converts a PhysVec3 into a Raylib Vector3.
static Vector3 ToRay(PhysVec3 v) {
    return { v.x, v.y, v.z };
}

// Converts Euler angles in degrees into a Raylib Quaternion.
static Quaternion ToQuatDeg(PhysVec3 deg) {
    return QuaternionFromEuler(deg.x * DEG2RAD, deg.y * DEG2RAD, deg.z * DEG2RAD);
}

// Rotates a local offset vector by Euler angles in degrees.
static Vector3 RotateLocalOffset(Vector3 localOffset, Vector3 rotDeg) {
    Quaternion q = QuaternionFromEuler(
        rotDeg.x * DEG2RAD,
        rotDeg.y * DEG2RAD,
        rotDeg.z * DEG2RAD
    );
    return Vector3RotateByQuaternion(localOffset, q);
}

// Maps a physics body kind to its corresponding DrawKit debug shape kind.
static DrawDebugShapeKind ToDebugKind(PhysBodyKind kind) {
    switch (kind) {
        case PhysBodyKind::Sphere:   return DrawDebugShapeKind::Sphere;
        case PhysBodyKind::Cylinder: return DrawDebugShapeKind::Cylinder;
        case PhysBodyKind::Capsule:  return DrawDebugShapeKind::Capsule;
        case PhysBodyKind::Box:
        case PhysBodyKind::Mesh:
        default:                     return DrawDebugShapeKind::Box;
    }
}

// Returns true if all three components of a Vector3 are finite numbers.
static bool IsFiniteVec3(Vector3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Creates a rotated box physics body offset from the mesh transform and returns its body ID.
static uint32_t CreateBoxVolume(
    const char *name,
    Vector3 meshPos,
    Vector3 meshRotDeg,
    Vector3 localOffset,
    Vector3 size,
    bool staticBody
) {
    Vector3 worldOffset = RotateLocalOffset(localOffset, meshRotDeg);

    PhysBodyDesc bdesc{};
    bdesc.name        = name ? name : "mesh_kit_box";
    bdesc.kind        = PhysBodyKind::Box;
    bdesc.motion      = staticBody ? PhysMotionType::Static : PhysMotionType::Dynamic;
    bdesc.pos         = ToPhys(Vector3Add(meshPos, worldOffset));
    bdesc.rotDeg      = ToPhys(meshRotDeg);
    bdesc.size        = ToPhys(size);
    bdesc.friction    = 0.6f;
    bdesc.restitution = 0.1f;

    return PhysicsKit_CreateBody(bdesc);
}

// Extracts scaled triangles from a model and creates a mesh physics body without automatic box fallback.
static uint32_t CreateExactMeshVolume(
    const char *name,
    const Model &model,
    Vector3 meshPos,
    Vector3 meshRotDeg,
    Vector3 scale,
    bool staticBody
) {
    if (model.meshCount <= 0 || !model.meshes) {
        return 0;
    }

    std::vector<float>    triVerts;
    std::vector<uint32_t> triIndices;

    for (int mIdx = 0; mIdx < model.meshCount; ++mIdx) {
        const Mesh &mesh = model.meshes[mIdx];
        if (!mesh.vertices || mesh.vertexCount < 3) continue;

        uint32_t vCount = static_cast<uint32_t>(mesh.vertexCount);
        uint32_t baseVertex = static_cast<uint32_t>(triVerts.size() / 3);
        triVerts.reserve(triVerts.size() + static_cast<size_t>(vCount) * 3);

        bool validVerts = true;
        for (uint32_t v = 0; v < vCount; ++v) {
            float vx = mesh.vertices[v * 3 + 0] * scale.x;
            float vy = mesh.vertices[v * 3 + 1] * scale.y;
            float vz = mesh.vertices[v * 3 + 2] * scale.z;
            if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz)) {
                validVerts = false;
                break;
            }
            triVerts.push_back(vx);
            triVerts.push_back(vy);
            triVerts.push_back(vz);
        }
        if (!validVerts) continue;

        if (mesh.indices && mesh.triangleCount > 0) {
            size_t idxCount = static_cast<size_t>(mesh.triangleCount) * 3;
            triIndices.reserve(triIndices.size() + idxCount);
            for (size_t t = 0; t + 2 < idxCount; t += 3) {
                uint32_t i0 = static_cast<uint32_t>(mesh.indices[t + 0]);
                uint32_t i1 = static_cast<uint32_t>(mesh.indices[t + 1]);
                uint32_t i2 = static_cast<uint32_t>(mesh.indices[t + 2]);
                if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;
                if (i0 == i1 || i1 == i2 || i0 == i2) continue;

                triIndices.push_back(baseVertex + i0);
                triIndices.push_back(baseVertex + i1);
                triIndices.push_back(baseVertex + i2);
            }
        } else {
            size_t triCount = static_cast<size_t>(mesh.vertexCount) / 3;
            triIndices.reserve(triIndices.size() + triCount * 3);
            for (size_t t = 0; t < triCount; ++t) {
                uint32_t i0 = baseVertex + static_cast<uint32_t>(t * 3 + 0);
                uint32_t i1 = baseVertex + static_cast<uint32_t>(t * 3 + 1);
                uint32_t i2 = baseVertex + static_cast<uint32_t>(t * 3 + 2);
                triIndices.push_back(i0);
                triIndices.push_back(i1);
                triIndices.push_back(i2);
            }
        }
    }

    if (triVerts.size() < 9 || triIndices.size() < 3) {
        return 0;
    }

    PhysBodyDesc bdesc{};
    bdesc.name        = name ? name : "mesh_kit_exact";
    bdesc.kind        = PhysBodyKind::Mesh;
    bdesc.motion      = staticBody ? PhysMotionType::Static : PhysMotionType::Dynamic;
    bdesc.pos         = ToPhys(meshPos);
    bdesc.rotDeg      = ToPhys(meshRotDeg);
    bdesc.friction    = 0.65f;
    bdesc.restitution = 0.08f;

    return PhysicsKit_CreateMeshBody(
        bdesc,
        triVerts.data(),
        triVerts.size() / 3,
        triIndices.data(),
        triIndices.size(),
        false   // If mesh creation fails, let MeshKit use its VertexGrid fallback instead of a 2x2x2 box
    );
}

// Builds a heightfield-like grid of box physics bodies from vertex heights across XZ cells.
static void BuildVertexGridVolumes(
    MeshKitEntry &entry,
    const Model &m,
    Vector3 bMin,
    Vector3 bMax
) {
    float w = fmaxf(0.25f, bMax.x - bMin.x);
    float d = fmaxf(0.25f, bMax.z - bMin.z);

    int nx = std::clamp(entry.desc.gridCellsX, 2, 10);
    int nz = std::clamp(entry.desc.gridCellsZ, 2, 10);
    float cellW = w / static_cast<float>(nx);
    float cellD = d / static_cast<float>(nz);

    std::vector<float> cellMaxY(static_cast<size_t>(nx * nz), bMin.y);
    std::vector<bool>  cellHasVert(static_cast<size_t>(nx * nz), false);

    for (int i = 0; i < m.meshCount; ++i) {
        const Mesh &mesh = m.meshes[i];
        if (!mesh.vertices || mesh.vertexCount <= 0) continue;

        for (int v = 0; v < mesh.vertexCount; ++v) {
            float vx = mesh.vertices[v * 3 + 0] * entry.desc.scale.x;
            float vy = mesh.vertices[v * 3 + 1] * entry.desc.scale.y;
            float vz = mesh.vertices[v * 3 + 2] * entry.desc.scale.z;
            if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz)) continue;

            int ix = static_cast<int>((vx - bMin.x) / fmaxf(0.0001f, cellW));
            int iz = static_cast<int>((vz - bMin.z) / fmaxf(0.0001f, cellD));
            ix = std::clamp(ix, 0, nx - 1);
            iz = std::clamp(iz, 0, nz - 1);

            size_t idx = static_cast<size_t>(iz * nx + ix);
            if (!cellHasVert[idx] || vy > cellMaxY[idx]) {
                cellMaxY[idx] = vy;
                cellHasVert[idx] = true;
            }
        }
    }

    for (int iz = 0; iz < nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
            size_t idx = static_cast<size_t>(iz * nx + ix);
            if (!cellHasVert[idx]) continue;

            float topY  = cellMaxY[idx];
            float cellH = fmaxf(0.25f, topY - bMin.y);
            float cx    = bMin.x + (static_cast<float>(ix) + 0.5f) * cellW;
            float cz    = bMin.z + (static_cast<float>(iz) + 0.5f) * cellD;
            float cy    = bMin.y + cellH * 0.5f;

            Color col = ((ix + iz) % 2 == 0) ? entry.desc.primaryColor : entry.desc.accentColor;
            uint32_t bodyId = CreateBoxVolume(
                "grid_cell",
                entry.desc.pos,
                entry.desc.rotDeg,
                { cx, cy, cz },
                { cellW * 0.98f, cellH, cellD * 0.98f },
                entry.desc.staticBody
            );
            if (bodyId != 0) {
                entry.volumes.push_back({ bodyId, col, true });
            }
        }
    }
}

// Constructs physics collision volumes for an entry based on its configured collision preset.
static void BuildVolumesForEntry(MeshKitEntry &entry) {
    entry.volumes.clear();

    Vector3 bMin = { -2.0f, 0.0f, -2.0f };
    Vector3 bMax = {  2.0f, 4.0f,  2.0f };
    bool hasModel = false;
    Model m{};

    if (entry.desc.modelPath && entry.desc.modelPath[0] != '\0') {
        m = DrawKit_GetModel(entry.desc.modelPath);
        if (m.meshCount > 0 && m.meshes != nullptr) {
            BoundingBox bb = GetModelBoundingBox(m);
            Vector3 candMin = { bb.min.x * entry.desc.scale.x, bb.min.y * entry.desc.scale.y, bb.min.z * entry.desc.scale.z };
            Vector3 candMax = { bb.max.x * entry.desc.scale.x, bb.max.y * entry.desc.scale.y, bb.max.z * entry.desc.scale.z };
            if (IsFiniteVec3(candMin) && IsFiniteVec3(candMax)) {
                hasModel = true;
                bMin = candMin;
                bMax = candMax;
            }
        }
    }

    float w    = fmaxf(0.25f, bMax.x - bMin.x);
    float h    = fmaxf(0.25f, bMax.y - bMin.y);
    float d    = fmaxf(0.25f, bMax.z - bMin.z);
    float midX = (bMin.x + bMax.x) * 0.5f;
    float midZ = (bMin.z + bMax.z) * 0.5f;

    // Appends a box collision volume with the given label, local offset, size, and debug color.
    auto pushBoxVol = [&](const char *suffix, Vector3 localOffset, Vector3 size, Color col) {
        uint32_t bodyId = CreateBoxVolume(
            suffix,
            entry.desc.pos,
            entry.desc.rotDeg,
            localOffset,
            size,
            entry.desc.staticBody
        );
        if (bodyId != 0) {
            entry.volumes.push_back({ bodyId, col, true });
        }
    };

    switch (entry.desc.preset) {
        case MeshCollisionPreset::SingleBox: {
            pushBoxVol("single", { midX, bMin.y + h * 0.5f, midZ }, { w, h, d }, entry.desc.primaryColor);
            break;
        }

        case MeshCollisionPreset::Stepped2: {
            float frontD = d * 0.5f;
            float frontH = h * 0.42f;
            float frontZ = bMax.z - frontD * 0.5f;
            float frontY = bMin.y + frontH * 0.5f;
            pushBoxVol("front", { midX, frontY, frontZ }, { w, frontH, frontD }, entry.desc.primaryColor);

            float backD = d * 0.5f;
            float backH = h * 0.92f;
            float backZ = bMin.z + backD * 0.5f;
            float backY = bMin.y + backH * 0.5f;
            pushBoxVol("back", { midX, backY, backZ }, { w, backH, backD }, entry.desc.accentColor);
            break;
        }

        case MeshCollisionPreset::Architectural4: {
            float frontD = d * 0.35f;
            float frontH = h * 0.32f;
            float frontZ = bMax.z - frontD * 0.5f;
            pushBoxVol("front_base", { midX, bMin.y + frontH * 0.5f, frontZ }, { w * 0.90f, frontH, frontD }, entry.desc.primaryColor);

            float sideW  = w * 0.28f;
            float sideD  = d * 0.65f;
            float sideH  = h * 0.78f;
            float leftX  = bMin.x + sideW * 0.5f;
            float towerZ = bMin.z + sideD * 0.5f;
            pushBoxVol("left_tower", { leftX, bMin.y + sideH * 0.5f, towerZ }, { sideW, sideH, sideD }, entry.desc.accentColor);

            float rightX = bMax.x - sideW * 0.5f;
            pushBoxVol("right_tower", { rightX, bMin.y + sideH * 0.5f, towerZ }, { sideW, sideH, sideD }, entry.desc.accentColor);

            float centerW = fmaxf(0.4f, w * 0.36f);
            float centerD = d * 0.65f;
            float centerH = h * 0.96f;
            pushBoxVol("center_core", { midX, bMin.y + centerH * 0.5f, towerZ }, { centerW, centerH, centerD }, entry.desc.primaryColor);
            break;
        }

        case MeshCollisionPreset::SubMeshes: {
            if (!hasModel) {
                pushBoxVol("fallback", { midX, bMin.y + h * 0.5f, midZ }, { w, h, d }, entry.desc.primaryColor);
                break;
            }
            // A model with hundreds of submeshes would create too many bodies; use the grid instead.
            if (m.meshCount > 64) {
                BuildVertexGridVolumes(entry, m, bMin, bMax);
                break;
            }
            for (int i = 0; i < m.meshCount; ++i) {
                if (!m.meshes[i].vertices || m.meshes[i].vertexCount <= 0) continue;
                BoundingBox sub = GetMeshBoundingBox(m.meshes[i]);
                if (!IsFiniteVec3(sub.min) || !IsFiniteVec3(sub.max)) continue;

                float sw = fmaxf(0.25f, (sub.max.x - sub.min.x) * entry.desc.scale.x);
                float sh = fmaxf(0.25f, (sub.max.y - sub.min.y) * entry.desc.scale.y);
                float sd = fmaxf(0.25f, (sub.max.z - sub.min.z) * entry.desc.scale.z);
                float sx = (sub.min.x + sub.max.x) * 0.5f * entry.desc.scale.x;
                float sy = (sub.min.y + sub.max.y) * 0.5f * entry.desc.scale.y;
                float sz = (sub.min.z + sub.max.z) * 0.5f * entry.desc.scale.z;
                Color col = (i % 2 == 0) ? entry.desc.primaryColor : entry.desc.accentColor;
                pushBoxVol("submesh", { sx, sy, sz }, { sw, sh, sd }, col);
            }
            break;
        }

        case MeshCollisionPreset::VertexGrid: {
            if (!hasModel) {
                pushBoxVol("fallback", { midX, bMin.y + h * 0.5f, midZ }, { w, h, d }, entry.desc.primaryColor);
                break;
            }
            BuildVertexGridVolumes(entry, m, bMin, bMax);
            break;
        }

        case MeshCollisionPreset::MeshExact:
        default: {
            if (hasModel) {
                uint32_t meshBodyId = CreateExactMeshVolume(
                    "mesh_exact",
                    m,
                    entry.desc.pos,
                    entry.desc.rotDeg,
                    entry.desc.scale,
                    entry.desc.staticBody
                );
                if (meshBodyId != 0) {
                    entry.volumes.push_back({ meshBodyId, entry.desc.primaryColor, false });
                    break;
                }
            }
            if (hasModel) {
                BuildVertexGridVolumes(entry, m, bMin, bMax);
            } else {
                pushBoxVol("fallback", { midX, bMin.y + h * 0.5f, midZ }, { w, h, d }, entry.desc.primaryColor);
            }
            break;
        }
    }
}

// Destroys physics bodies and deactivates the world piece associated with an entry.
static void DestroyEntryResources(MeshKitEntry &entry) {
    for (const auto &vol : entry.volumes) {
        if (vol.bodyId != 0) {
            PhysicsKit_DestroyBody(vol.bodyId);
        }
    }
    entry.volumes.clear();

    if (entry.worldPieceId != 0) {
        WorldKit_SetActive(entry.worldPieceId, false);
        entry.worldPieceId = 0;
    }
}

// Rebuilds the ID-to-index lookup map after removing an entry.
static void RebuildMap() {
    g_idToIndex.clear();
    g_idToIndex.reserve(g_entries.size());
    for (size_t i = 0; i < g_entries.size(); ++i) {
        g_idToIndex[g_entries[i].id] = i;
    }
}

} // namespace

// Clears all MeshKit entries and resets the ID counter.
void MeshKit_Init() {
    g_entries.clear();
    g_idToIndex.clear();
    g_nextId = 1;
}

// Destroys all spawned MeshKit entries and resets the ID counter.
void MeshKit_Clear() {
    for (auto &entry : g_entries) {
        DestroyEntryResources(entry);
    }
    g_entries.clear();
    g_idToIndex.clear();
    g_nextId = 1;
}

// Shuts down MeshKit and releases all entry resources.
void MeshKit_Shutdown() {
    MeshKit_Clear();
}

// Spawns a world mesh piece and its collision volumes from desc, returning its ID.
uint32_t MeshKit_Spawn(const MeshKitDesc &desc) {
    MeshKitEntry entry;
    entry.id     = g_nextId++;
    entry.desc   = desc;
    entry.active = true;

    // material nullptr o "" = no forzar un material único: el modelo se dibuja con TODOS los materiales
    // que trae su .mtl (multi-material). Solo un nombre explícito sustituye los del modelo.
    if (entry.desc.material && entry.desc.material[0] == '\0') {
        entry.desc.material = nullptr;
    }

    entry.worldPieceId = WorldKit_AddMesh(
        desc.name ? desc.name : "mesh_kit_piece",
        desc.modelPath,
        desc.pos.x, desc.pos.y, desc.pos.z,
        desc.scale.x, desc.scale.y, desc.scale.z,
        desc.staticBody,
        entry.desc.material,
        false
    );

    BuildVolumesForEntry(entry);

    size_t idx = g_entries.size();
    g_entries.push_back(entry);
    g_idToIndex[entry.id] = idx;
    return entry.id;
}

// Destroys the MeshKit entry with the given ID, returning true if found.
bool MeshKit_Destroy(uint32_t meshKitId) {
    auto it = g_idToIndex.find(meshKitId);
    if (it == g_idToIndex.end()) return false;

    size_t idx = it->second;
    DestroyEntryResources(g_entries[idx]);
    g_entries.erase(g_entries.begin() + static_cast<long>(idx));
    RebuildMap();
    return true;
}

// Enables or disables both the world piece and physics bodies for a MeshKit entry.
bool MeshKit_SetActive(uint32_t meshKitId, bool active) {
    auto it = g_idToIndex.find(meshKitId);
    if (it == g_idToIndex.end()) return false;

    MeshKitEntry &entry = g_entries[it->second];
    entry.active = active;

    if (entry.worldPieceId != 0) {
        WorldKit_SetActive(entry.worldPieceId, active);
    }
    for (const auto &vol : entry.volumes) {
        if (vol.bodyId != 0) {
            PhysicsKit_SetActive(vol.bodyId, active);
        }
    }
    return true;
}

// Per-frame update hook for MeshKit entries.
void MeshKit_Update(float dt) {
    (void)dt;
}

// Draws wireframe debug shapes for active MeshKit physics volumes.
void MeshKit_DrawDebug(Color overrideColor) {
    bool useOverride = (overrideColor.a > 0);
    for (const auto &entry : g_entries) {
        if (!entry.active) continue;

        for (const auto &vol : entry.volumes) {
            if (vol.bodyId == 0 || !vol.drawDebugBox) continue;
            PhysVec3 rawPos{};
            PhysVec3 rawRot{};
            PhysBodyDesc pdesc{};
            if (!PhysicsKit_GetTransform(vol.bodyId, rawPos, rawRot)) continue;
            if (!PhysicsKit_GetBodyDesc(vol.bodyId, pdesc)) continue;

            Color c = useOverride ? overrideColor : vol.color;
            DrawKit_DrawDebugShape(
                ToDebugKind(pdesc.kind),
                ToRay(rawPos),
                ToQuatDeg(rawRot),
                { pdesc.size.x, pdesc.size.y, pdesc.size.z },
                pdesc.radius,
                pdesc.height,
                c
            );
        }
    }
}

// Returns the number of currently registered MeshKit entries.
size_t MeshKit_Count() {
    return g_entries.size();
}
