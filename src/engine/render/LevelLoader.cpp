#include "LevelLoader.h"
#include "Display.h"
#include "../../game/tools/PhysicsKit.h"
#include "Game.h"
#include "rlgl.h"
#include <raymath.h>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace {

struct CachedModelEntry {
    Model model{};
    Vector3 modelSize = { 1.0f, 1.0f, 1.0f };
    std::vector<float> meshVertices;
    std::vector<uint32_t> meshIndices;
    bool valid = false;
};

std::vector<CachedModelEntry> s_modelEntries;
std::unordered_map<std::string, int> s_modelPathToIndex;

void ExtractMeshCollisionData(const Model& m, CachedModelEntry& out) {
    out.meshVertices.clear();
    out.meshIndices.clear();

    uint32_t baseVertex = 0;
    for (int i = 0; i < m.meshCount; ++i) {
        const Mesh& mesh = m.meshes[i];
        if (!mesh.vertices || mesh.vertexCount <= 0) continue;

        for (int v = 0; v < mesh.vertexCount; ++v) {
            out.meshVertices.push_back(mesh.vertices[v * 3 + 0]);
            out.meshVertices.push_back(mesh.vertices[v * 3 + 1]);
            out.meshVertices.push_back(mesh.vertices[v * 3 + 2]);
        }

        if (mesh.indices && mesh.triangleCount > 0) {
            for (int t = 0; t < mesh.triangleCount * 3; ++t) {
                out.meshIndices.push_back(baseVertex + static_cast<uint32_t>(mesh.indices[t]));
            }
        } else if (mesh.vertexCount >= 3) {
            for (int v = 0; v + 2 < mesh.vertexCount; v += 3) {
                out.meshIndices.push_back(baseVertex + static_cast<uint32_t>(v + 0));
                out.meshIndices.push_back(baseVertex + static_cast<uint32_t>(v + 1));
                out.meshIndices.push_back(baseVertex + static_cast<uint32_t>(v + 2));
            }
        }

        baseVertex += static_cast<uint32_t>(mesh.vertexCount);
    }
}

int GetOrLoadModelCached(const std::string &modelPath) {
    if (modelPath.empty()) return -1;

    auto it = s_modelPathToIndex.find(modelPath);
    if (it != s_modelPathToIndex.end()) {
        return it->second;
    }

    CachedModelEntry entry{};
    if (!FileExists(modelPath.c_str())) {
        TraceLog(LOG_WARNING, "LevelLoader: Modelo no encontrado '%s'", modelPath.c_str());
        int idx = static_cast<int>(s_modelEntries.size());
        s_modelEntries.push_back(entry);
        s_modelPathToIndex[modelPath] = idx;
        return idx;
    }

    Model m = LoadModel(modelPath.c_str());
    if (m.meshCount <= 0 || !m.meshes) {
        TraceLog(LOG_WARNING, "LevelLoader: Modelo sin meshes '%s'", modelPath.c_str());
        if (m.meshes || m.materials) {
            UnloadModel(m);
        }
        int idx = static_cast<int>(s_modelEntries.size());
        s_modelEntries.push_back(entry);
        s_modelPathToIndex[modelPath] = idx;
        return idx;
    }

    BoundingBox totalBox = GetMeshBoundingBox(m.meshes[0]);
    for (int i = 1; i < m.meshCount; i++) {
        BoundingBox mb = GetMeshBoundingBox(m.meshes[i]);
        totalBox.min.x = std::min(totalBox.min.x, mb.min.x);
        totalBox.min.y = std::min(totalBox.min.y, mb.min.y);
        totalBox.min.z = std::min(totalBox.min.z, mb.min.z);
        totalBox.max.x = std::max(totalBox.max.x, mb.max.x);
        totalBox.max.y = std::max(totalBox.max.y, mb.max.y);
        totalBox.max.z = std::max(totalBox.max.z, mb.max.z);
    }

    entry.model = m;
    entry.modelSize = {
        std::max(0.001f, totalBox.max.x - totalBox.min.x),
        std::max(0.001f, totalBox.max.y - totalBox.min.y),
        std::max(0.001f, totalBox.max.z - totalBox.min.z)
    };
    ExtractMeshCollisionData(m, entry);
    entry.valid = true;

    int idx = static_cast<int>(s_modelEntries.size());
    s_modelEntries.push_back(std::move(entry));
    s_modelPathToIndex[modelPath] = idx;
    return idx;
}

const CachedModelEntry *GetModelEntry(int index) {
    if (index < 0 || index >= static_cast<int>(s_modelEntries.size())) return nullptr;
    return s_modelEntries[index].valid ? &s_modelEntries[index] : nullptr;
}

void ClearModelCache() {
    for (auto &entry : s_modelEntries) {
        if (entry.valid) {
            UnloadModel(entry.model);
            entry.valid = false;
        }
        entry.meshVertices.clear();
        entry.meshIndices.clear();
    }
    s_modelEntries.clear();
    s_modelPathToIndex.clear();
}

void ComputeEntityHitbox(LevelEntity &ent, const CachedModelEntry *cachedModel) {
    Vector3 scale = {
        (ent.size.x > 0.0f) ? ent.size.x : 1.0f,
        (ent.size.y > 0.0f) ? ent.size.y : 1.0f,
        (ent.size.z > 0.0f) ? ent.size.z : 1.0f
    };

    if (cachedModel && cachedModel->valid) {
        ent.hitboxSize = {
            std::max(0.001f, cachedModel->modelSize.x * scale.x),
            std::max(0.001f, cachedModel->modelSize.y * scale.y),
            std::max(0.001f, cachedModel->modelSize.z * scale.z)
        };
    } else {
        ent.hitboxSize = {
            std::max(0.001f, ent.size.x),
            std::max(0.001f, ent.size.y),
            std::max(0.001f, ent.size.z)
        };
    }

    float maxAxis = std::max({ ent.hitboxSize.x, ent.hitboxSize.y, ent.hitboxSize.z });
    ent.hitboxRadius = maxAxis * 0.5f;
}

PhysBodyKind ResolveBodyKind(const LevelEntity &ent) {
    if (ent.type == "sphere")   return PhysBodyKind::Sphere;
    if (ent.type == "capsule")  return PhysBodyKind::Capsule;
    if (ent.type == "cylinder") return PhysBodyKind::Cylinder;
    if (ent.type == "mesh")     return PhysBodyKind::Mesh;
    return PhysBodyKind::Box;
}

PhysMotionType ResolveMotionType(const LevelEntity &ent) {
    if (ent.mass > 0.0f && ent.type != "mesh") return PhysMotionType::Dynamic;
    return PhysMotionType::Static;
}

uint32_t CreatePhysicsBodyForEntity(const LevelEntity &ent, const CachedModelEntry *cachedModel,
                                    const char *name, uint32_t ownerId) {
    PhysBodyDesc desc{};
    desc.name     = name;
    desc.kind     = ResolveBodyKind(ent);
    desc.motion   = ResolveMotionType(ent);
    desc.pos      = PhysVec3{ ent.position.x, ent.position.y, ent.position.z };
    desc.rotDeg   = PhysVec3{ ent.rotation.x, ent.rotation.y, ent.rotation.z };
    desc.size     = PhysVec3{ ent.hitboxSize.x, ent.hitboxSize.y, ent.hitboxSize.z };
    desc.radius   = std::max(0.05f, ent.hitboxRadius);
    desc.height   = std::max(0.1f, ent.hitboxSize.y);
    desc.mass     = (desc.motion == PhysMotionType::Dynamic) ? ent.mass : 0.0f;
    desc.isSensor = ent.isSensor;
    desc.ownerId  = ownerId;

    if (desc.kind == PhysBodyKind::Mesh && cachedModel && cachedModel->valid &&
        !cachedModel->meshVertices.empty() && cachedModel->meshIndices.size() >= 3) {
        std::vector<float> scaledVerts(cachedModel->meshVertices.size());
        float sx = (ent.size.x > 0.0f) ? ent.size.x : 1.0f;
        float sy = (ent.size.y > 0.0f) ? ent.size.y : 1.0f;
        float sz = (ent.size.z > 0.0f) ? ent.size.z : 1.0f;
        for (size_t i = 0; i + 2 < cachedModel->meshVertices.size(); i += 3) {
            scaledVerts[i + 0] = cachedModel->meshVertices[i + 0] * sx;
            scaledVerts[i + 1] = cachedModel->meshVertices[i + 1] * sy;
            scaledVerts[i + 2] = cachedModel->meshVertices[i + 2] * sz;
        }
        return PhysicsKit_CreateMeshBody(
            desc,
            scaledVerts.data(),
            scaledVerts.size() / 3,
            cachedModel->meshIndices.data(),
            cachedModel->meshIndices.size()
        );
    }

    return PhysicsKit_CreateBody(desc);
}

struct ViewConeData {
    Vector3 camPos;
    Vector3 camForward;
    float cosHalf;
    float sinHalf;
};

ViewConeData BuildConeFromCamera(const Camera& camera) {
    ViewConeData out{};
    out.camPos = camera.position;
    Vector3 fwd = Vector3Subtract(camera.target, camera.position);
    float len = Vector3Length(fwd);
    out.camForward = (len > 1e-5f) ? Vector3Scale(fwd, 1.0f / len) : Vector3{ 0.0f, 0.0f, -1.0f };

    float fovRad = camera.fovy * DEG2RAD;
    float aspect = (GetScreenHeight() > 0)
                       ? (static_cast<float>(GetScreenWidth()) / static_cast<float>(GetScreenHeight()))
                       : (16.0f / 9.0f);
    float tanHalfV = tanf(fovRad * 0.5f);
    float tanHalfH = tanHalfV * aspect;
    float tanDiag  = sqrtf(tanHalfH * tanHalfH + tanHalfV * tanHalfV);
    out.cosHalf  = 1.0f / sqrtf(1.0f + tanDiag * tanDiag);
    out.sinHalf  = tanDiag * out.cosHalf;
    return out;
}

ViewConeData BuildConeFromMatrices() {
    Matrix mv   = rlGetMatrixModelview();
    Matrix proj = rlGetMatrixProjection();

    ViewConeData out{};
    out.camPos = {
        -(mv.m0 * mv.m12 + mv.m1 * mv.m13 + mv.m2 * mv.m14),
        -(mv.m4 * mv.m12 + mv.m5 * mv.m13 + mv.m6 * mv.m14),
        -(mv.m8 * mv.m12 + mv.m9 * mv.m13 + mv.m10 * mv.m14)
    };
    Vector3 fwd = { -mv.m2, -mv.m6, -mv.m10 };
    float len = Vector3Length(fwd);
    out.camForward = (len > 1e-5f) ? Vector3Scale(fwd, 1.0f / len) : Vector3{ 0.0f, 0.0f, -1.0f };

    float invHalfW = (proj.m0 > 0.001f) ? (1.0f / proj.m0) : 1.0f;
    float invHalfH = (proj.m5 > 0.001f) ? (1.0f / proj.m5) : 1.0f;
    float tanDiag  = sqrtf(invHalfW * invHalfW + invHalfH * invHalfH);
    out.cosHalf  = 1.0f / sqrtf(1.0f + tanDiag * tanDiag);
    out.sinHalf  = tanDiag * out.cosHalf;
    return out;
}

bool IsSphereVisibleInCone(const ViewConeData& cone, Vector3 center, float radius, float maxDist) {
    float dx = center.x - cone.camPos.x;
    float dy = center.y - cone.camPos.y;
    float dz = center.z - cone.camPos.z;
    float distSq = dx * dx + dy * dy + dz * dz;

    float maxRange = maxDist + radius;
    if (distSq > maxRange * maxRange) return false;

    if (distSq > radius * radius) {
        float forwardDist = dx * cone.camForward.x + dy * cone.camForward.y + dz * cone.camForward.z;
        if (forwardDist < -radius) return false;

        if (!fc::IsSphereInCone(
                center.x, center.y, center.z, radius,
                cone.camPos.x, cone.camPos.y, cone.camPos.z,
                cone.camForward.x, cone.camForward.y, cone.camForward.z,
                maxRange * maxRange, cone.cosHalf)) {
            return false;
        }
    }
    return true;
}

} // namespace

LevelLoader::LevelLoader() {}

LevelLoader::~LevelLoader() {
    Unload();
}

static std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static Color ParseHexColor(const std::string& hexStr) {
    unsigned int hex = 0xFFFFFF;
    size_t hashPos = hexStr.find('#');
    if (hashPos != std::string::npos) {
        sscanf(hexStr.c_str() + hashPos + 1, "%x", &hex);
    }
    return (Color){
        (unsigned char)((hex >> 16) & 0xFF),
        (unsigned char)((hex >> 8)  & 0xFF),
        (unsigned char)( hex        & 0xFF),
        255
    };
}

static RenderChunk BuildChunkMesh(const std::vector<LevelEntity>& objects,
                                  const std::vector<size_t>& indicesList) {
    const Vector3 faceVerts[6][4] = {
        { {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f} },
        { { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f} },
        { { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f} },
        { {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f} },
        { {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f} },
        { {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f} }
    };

    const Vector3 faceNormals[6] = {
        {  0.0f,  0.0f,  1.0f },
        {  0.0f,  0.0f, -1.0f },
        {  1.0f,  0.0f,  0.0f },
        { -1.0f,  0.0f,  0.0f },
        {  0.0f,  1.0f,  0.0f },
        {  0.0f, -1.0f,  0.0f }
    };

    const Vector2 faceUVs[4] = {
        { 0.0f, 0.0f },
        { 1.0f, 0.0f },
        { 1.0f, 1.0f },
        { 0.0f, 1.0f }
    };

    size_t count = indicesList.size();
    Mesh mesh = { 0 };
    mesh.vertexCount   = (int)(count * 24);
    mesh.triangleCount = (int)(count * 12);

    mesh.vertices  = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
    mesh.texcoords = (float*)MemAlloc(mesh.vertexCount * 2 * sizeof(float));
    mesh.normals   = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
    mesh.colors    = (unsigned char*)MemAlloc(mesh.vertexCount * 4 * sizeof(unsigned char));
    mesh.indices   = (unsigned short*)MemAlloc(mesh.triangleCount * 3 * sizeof(unsigned short));

    Vector3 bMin = {  1e30f,  1e30f,  1e30f };
    Vector3 bMax = { -1e30f, -1e30f, -1e30f };

    int vIdx = 0;
    int iIdx = 0;

    for (size_t idx : indicesList) {
        const LevelEntity& box = objects[idx];
        Color col = box.color;

        Vector3 half = { box.size.x * 0.5f, box.size.y * 0.5f, box.size.z * 0.5f };
        bMin.x = std::min(bMin.x, box.position.x - half.x);
        bMin.y = std::min(bMin.y, box.position.y - half.y);
        bMin.z = std::min(bMin.z, box.position.z - half.z);
        bMax.x = std::max(bMax.x, box.position.x + half.x);
        bMax.y = std::max(bMax.y, box.position.y + half.y);
        bMax.z = std::max(bMax.z, box.position.z + half.z);

        for (int f = 0; f < 6; f++) {
            unsigned short baseVert = (unsigned short)vIdx;

            for (int v = 0; v < 4; v++) {
                mesh.vertices[vIdx * 3 + 0] = box.position.x + faceVerts[f][v].x * box.size.x;
                mesh.vertices[vIdx * 3 + 1] = box.position.y + faceVerts[f][v].y * box.size.y;
                mesh.vertices[vIdx * 3 + 2] = box.position.z + faceVerts[f][v].z * box.size.z;

                mesh.texcoords[vIdx * 2 + 0] = faceUVs[v].x;
                mesh.texcoords[vIdx * 2 + 1] = faceUVs[v].y;

                mesh.normals[vIdx * 3 + 0] = faceNormals[f].x;
                mesh.normals[vIdx * 3 + 1] = faceNormals[f].y;
                mesh.normals[vIdx * 3 + 2] = faceNormals[f].z;

                mesh.colors[vIdx * 4 + 0] = col.r;
                mesh.colors[vIdx * 4 + 1] = col.g;
                mesh.colors[vIdx * 4 + 2] = col.b;
                mesh.colors[vIdx * 4 + 3] = col.a;

                vIdx++;
            }

            mesh.indices[iIdx++] = baseVert + 0;
            mesh.indices[iIdx++] = baseVert + 1;
            mesh.indices[iIdx++] = baseVert + 2;
            mesh.indices[iIdx++] = baseVert + 0;
            mesh.indices[iIdx++] = baseVert + 2;
            mesh.indices[iIdx++] = baseVert + 3;
        }
    }

    UploadMesh(&mesh, false);

    RenderChunk chunk{};
    chunk.model = LoadModelFromMesh(mesh);
    chunk.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    chunk.center = { (bMin.x + bMax.x) * 0.5f, (bMin.y + bMax.y) * 0.5f, (bMin.z + bMax.z) * 0.5f };
    Vector3 ext = { bMax.x - chunk.center.x, bMax.y - chunk.center.y, bMax.z - chunk.center.z };
    chunk.radius = std::sqrt(ext.x * ext.x + ext.y * ext.y + ext.z * ext.z);
    return chunk;
}

void LevelLoader::RegisterPhysicsBodies() {
    for (size_t i = 0; i < worldObjects.size(); ++i) {
        LevelEntity &ent = worldObjects[i];
        ent.physBodyId = CreatePhysicsBodyForEntity(ent, nullptr, "level_static", static_cast<uint32_t>(i + 1));
    }

    uint32_t baseOwner = static_cast<uint32_t>(worldObjects.size() + 1000);
    for (size_t i = 0; i < dynamicObjects.size(); ++i) {
        LevelEntity &ent = dynamicObjects[i];
        const CachedModelEntry *cached = GetModelEntry(ent.cachedModelIndex);
        const char *label = ent.modelPath.empty() ? "level_dynamic" : ent.modelPath.c_str();
        ent.physBodyId = CreatePhysicsBodyForEntity(ent, cached, label, baseOwner + static_cast<uint32_t>(i));
    }
}

void LevelLoader::SyncPhysics() {
    for (LevelEntity &ent : dynamicObjects) {
        if (ent.physBodyId == 0 || ent.mass <= 0.0f) continue;
        PhysVec3 pos{};
        PhysVec3 rot{};
        if (PhysicsKit_GetTransform(ent.physBodyId, pos, rot)) {
            ent.position = { pos.x, pos.y, pos.z };
            ent.rotation = { rot.x, rot.y, rot.z };
        }
    }
}

bool LevelLoader::Load(const std::string& filename) {
    Unload();

    std::ifstream file(filename);
    if (!file.is_open()) {
        TraceLog(LOG_WARNING, "LevelLoader: No se pudo abrir %s", filename.c_str());
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == '#') continue;

        if (line[0] == '@') {
            std::stringstream ss(line);
            std::string directive, arg1, arg2, arg3;
            std::getline(ss, directive, '|');
            directive = Trim(directive);

            if (directive == "@gravity" &&
                std::getline(ss, arg1, '|') &&
                std::getline(ss, arg2, '|') &&
                std::getline(ss, arg3, '|')) {
                worldSettings.gravity = {
                    strtof(arg1.c_str(), nullptr),
                    strtof(arg2.c_str(), nullptr),
                    strtof(arg3.c_str(), nullptr)
                };
            } else if (directive == "@seed" && std::getline(ss, arg1, '|')) {
                worldSettings.seed = (uint32_t)strtoul(Trim(arg1).c_str(), nullptr, 10);
            } else if (directive == "@generator" && std::getline(ss, arg1, '|')) {
                worldSettings.generatorScript = Trim(arg1);
            }
            continue;
        }

        std::stringstream ss(line);
        std::string type, sx, sy, sz, sw, sh, sd, hexCol;

        if (std::getline(ss, type, '|') &&
            std::getline(ss, sx,   '|') &&
            std::getline(ss, sy,   '|') &&
            std::getline(ss, sz,   '|') &&
            std::getline(ss, sw,   '|') &&
            std::getline(ss, sh,   '|') &&
            std::getline(ss, sd,   '|') &&
            std::getline(ss, hexCol, '|')) {

            LevelEntity ent{};
            ent.type       = Trim(type);
            ent.position.x = strtof(sx.c_str(), nullptr);
            ent.position.y = strtof(sy.c_str(), nullptr);
            ent.position.z = strtof(sz.c_str(), nullptr);
            ent.size.x     = strtof(sw.c_str(), nullptr);
            ent.size.y     = strtof(sh.c_str(), nullptr);
            ent.size.z     = strtof(sd.c_str(), nullptr);
            ent.color      = ParseHexColor(hexCol);

            std::string sSurface, sMass, sSensor, sModel, sRot;
            if (std::getline(ss, sSurface, '|') && !Trim(sSurface).empty()) {
                ent.surfaceTag = Trim(sSurface);
            }
            if (std::getline(ss, sMass, '|') && !Trim(sMass).empty()) {
                ent.mass = strtof(sMass.c_str(), nullptr);
            }
            if (std::getline(ss, sSensor, '|') && !Trim(sSensor).empty()) {
                std::string flag = Trim(sSensor);
                ent.isSensor = (flag == "1" || flag == "true" || ent.type == "sensor");
            } else {
                ent.isSensor = (ent.type == "sensor");
            }
            if (std::getline(ss, sModel, '|') && !Trim(sModel).empty()) {
                ent.modelPath = Trim(sModel);
            }
            if (std::getline(ss, sRot, '|') && !Trim(sRot).empty()) {
                std::stringstream rss(sRot);
                std::string rx, ry, rz;
                if (std::getline(rss, rx, ',') && std::getline(rss, ry, ',') && std::getline(rss, rz, ',')) {
                    ent.rotation = { strtof(rx.c_str(), nullptr), strtof(ry.c_str(), nullptr), strtof(rz.c_str(), nullptr) };
                }
            }

            const CachedModelEntry *cachedModel = nullptr;
            if (!ent.modelPath.empty()) {
                ent.cachedModelIndex = GetOrLoadModelCached(ent.modelPath);
                cachedModel = GetModelEntry(ent.cachedModelIndex);
                ent.hasModel = (cachedModel != nullptr);
            }

            ComputeEntityHitbox(ent, cachedModel);

            bool isStaticBatchBox = (ent.type == "box" && ent.mass <= 0.0f && !ent.isSensor && !ent.hasModel);
            if (isStaticBatchBox) {
                worldObjects.push_back(std::move(ent));
            } else {
                dynamicObjects.push_back(std::move(ent));
            }
        }
    }

    BuildBatchedChunks();
    RegisterPhysicsBodies();

    TraceLog(LOG_INFO, "LevelLoader: %d estáticos (%d chunks GPU) + %d dinámicos/sensores/modelos",
             (int)worldObjects.size(), (int)batchedChunks.size(), (int)dynamicObjects.size());
    return true;
}

bool LevelLoader::Save(const std::string& filename) const {
    std::ofstream out(filename);
    if (!out.is_open()) return false;

    out << "@gravity | " << worldSettings.gravity.x << " | "
                         << worldSettings.gravity.y << " | "
                         << worldSettings.gravity.z << "\n";
    out << "@seed | " << worldSettings.seed << "\n";
    if (!worldSettings.generatorScript.empty()) {
        out << "@generator | " << worldSettings.generatorScript << "\n";
    }
    out << "\n";

    auto writeEntity = [&](const LevelEntity& e) {
        char hexBuf[16];
        snprintf(hexBuf, sizeof(hexBuf), "#%02X%02X%02X", e.color.r, e.color.g, e.color.b);
        out << e.type << " | "
            << e.position.x << " | " << e.position.y << " | " << e.position.z << " | "
            << e.size.x     << " | " << e.size.y     << " | " << e.size.z     << " | "
            << hexBuf       << " | " << e.surfaceTag << " | " << e.mass       << " | "
            << (e.isSensor ? 1 : 0) << " | " << e.modelPath << " | "
            << e.rotation.x << "," << e.rotation.y << "," << e.rotation.z << "\n";
    };

    for (const auto& e : worldObjects)   writeEntity(e);
    for (const auto& e : dynamicObjects) writeEntity(e);
    return true;
}

void LevelLoader::BuildBatchedChunks() {
    for (auto& chunk : batchedChunks) {
        UnloadModel(chunk.model);
    }
    batchedChunks.clear();

    if (worldObjects.empty()) return;

    Vector3 centroid = { 0.0f, 0.0f, 0.0f };
    for (const auto& b : worldObjects) {
        centroid.x += b.position.x;
        centroid.y += b.position.y;
        centroid.z += b.position.z;
    }
    float invN = 1.0f / (float)worldObjects.size();
    centroid.x *= invN;
    centroid.y *= invN;
    centroid.z *= invN;

    std::vector<size_t> octants[8];
    for (size_t i = 0; i < worldObjects.size(); i++) {
        const auto& p = worldObjects[i].position;
        int oct = ((p.x >= centroid.x) ? 1 : 0)
                | ((p.y >= centroid.y) ? 2 : 0)
                | ((p.z >= centroid.z) ? 4 : 0);
        octants[oct].push_back(i);
    }

    const size_t MAX_BOXES_PER_CHUNK = 2500;
    for (int o = 0; o < 8; o++) {
        if (octants[o].empty()) continue;
        for (size_t start = 0; start < octants[o].size(); start += MAX_BOXES_PER_CHUNK) {
            size_t end = std::min(octants[o].size(), start + MAX_BOXES_PER_CHUNK);
            std::vector<size_t> slice(octants[o].begin() + start, octants[o].begin() + end);
            batchedChunks.push_back(BuildChunkMesh(worldObjects, slice));
        }
    }
}

void LevelLoader::Draw(Shader vectorShader) {
    DrawWithCamera(vectorShader, {});
}

void LevelLoader::DrawWithCamera(Shader vectorShader, const Camera& camera) {
    bool hasCamera = (Vector3Length(Vector3Subtract(camera.target, camera.position)) > 1e-5f);
    ViewConeData cone = hasCamera ? BuildConeFromCamera(camera) : BuildConeFromMatrices();
    const float maxDist = Display_GetConfig().fogDistance;

    const size_t chunkCount = batchedChunks.size();
    if (chunkCount > 0) {
        struct VisibleChunk {
            size_t index;
            float distSq;
        };

        VisibleChunk* visible = g_FrameArena.PushArray<VisibleChunk>(chunkCount);
        int visibleCount = 0;

        for (size_t i = 0; i < chunkCount; i++) {
            const auto& chunk = batchedChunks[i];
            if (!IsSphereVisibleInCone(cone, chunk.center, chunk.radius, maxDist)) continue;

            float dx = chunk.center.x - cone.camPos.x;
            float dy = chunk.center.y - cone.camPos.y;
            float dz = chunk.center.z - cone.camPos.z;
            visible[visibleCount++] = { i, dx * dx + dy * dy + dz * dz };
        }

        std::sort(visible, visible + visibleCount, [](const VisibleChunk& a, const VisibleChunk& b) {
            return a.distSq < b.distSq;
        });

        for (int v = 0; v < visibleCount; v++) {
            auto& chunk = batchedChunks[visible[v].index];
            if (chunk.model.materials[0].shader.id != vectorShader.id) {
                chunk.model.materials[0].shader = vectorShader;
            }
            DrawModel(chunk.model, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
        }
    }

    Shader activeModelShader = Display_LightingShader();
    for (const auto& ent : dynamicObjects) {
        if (!ent.hasModel || ent.modelPath.empty()) continue;
        const CachedModelEntry *entry = GetModelEntry(ent.cachedModelIndex);
        if (!entry || !entry->valid) continue;

        float radius = std::max(0.1f, ent.hitboxRadius);
        if (!IsSphereVisibleInCone(cone, ent.position, radius, maxDist)) continue;

        Model &m = const_cast<CachedModelEntry*>(entry)->model;
        if (activeModelShader.id > 0 && m.materialCount > 0 && m.materials &&
            m.materials[0].shader.id != activeModelShader.id) {
            for (int i = 0; i < m.materialCount; i++) {
                m.materials[i].shader = activeModelShader;
            }
        }

        Vector3 scale = {
            (ent.size.x > 0.0f) ? ent.size.x : 1.0f,
            (ent.size.y > 0.0f) ? ent.size.y : 1.0f,
            (ent.size.z > 0.0f) ? ent.size.z : 1.0f
        };

        Matrix matScale = MatrixScale(scale.x, scale.y, scale.z);
        Matrix matRot   = MatrixRotateXYZ({
            ent.rotation.x * DEG2RAD,
            ent.rotation.y * DEG2RAD,
            ent.rotation.z * DEG2RAD
        });
        Matrix matTrans = MatrixTranslate(ent.position.x, ent.position.y, ent.position.z);
        m.transform = MatrixMultiply(MatrixMultiply(matScale, matRot), matTrans);
        DrawModel(m, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, ent.color);
    }
}

void LevelLoader::Unload() {
    for (const auto& ent : worldObjects) {
        if (ent.physBodyId != 0) PhysicsKit_DestroyBody(ent.physBodyId);
    }
    for (const auto& ent : dynamicObjects) {
        if (ent.physBodyId != 0) PhysicsKit_DestroyBody(ent.physBodyId);
    }
    for (auto& chunk : batchedChunks) {
        UnloadModel(chunk.model);
    }
    batchedChunks.clear();
    worldObjects.clear();
    dynamicObjects.clear();
    worldSettings = LevelWorldSettings{};
    ClearModelCache();
}
