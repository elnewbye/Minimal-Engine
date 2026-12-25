#include "LevelLoader.h"
#include "Display.h"
#include "../../game/tools/MeshKit.h"
#include "../../game/tools/PhysicsKit.h"
#include "../../game/tools/DrawKit.h"
#include "../../game/tools/LightKit.h"
#include "Game.h"
#include "rlgl.h"
#include <raymath.h>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace {

struct CachedModelEntry {
    Model model{};
    BoundingBox bounds{ { -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f } };
    Vector3 modelSize = { 1.0f, 1.0f, 1.0f };
    std::vector<float> meshVertices;
    std::vector<uint32_t> meshIndices;
    bool valid = false;
};

struct CachedTextureEntry {
    Texture2D texture{};
    bool valid = false;
};

struct ViewConeData {
    Vector3 camPos;
    Vector3 camForward;
    float cosHalf;
    float sinHalf;
};

struct MtlMaterialInfo {
    Color       diffuseColor = WHITE;
    bool        hasDiffuseColor = false;
    std::string diffuseMapPath;
};

// Lights attached to props saved with surfaceTag "prop_light" or "prop_spot" (same values as PropDevKitConfig defaults).
const Color   kPropLightColor  = { 255, 225, 150, 255 };
const Vector3 kPropLightOffset = { 0.0f, 0.8f, 0.0f };
static const char *kPropLightTag = "prop_light";
static const char *kPropSpotTag  = "prop_spot";

// Computes a forward target point for a spotlight based on position and Euler rotation in degrees.
Vector3 ComputeSpotTarget(Vector3 pos, Vector3 rotDeg) {
    Quaternion q = QuaternionFromEuler(rotDeg.x * DEG2RAD, rotDeg.y * DEG2RAD, rotDeg.z * DEG2RAD);
    Vector3 fwd = Vector3RotateByQuaternion({ 0.0f, 0.0f, -1.0f }, q);
    return Vector3Add(pos, Vector3Scale(fwd, 10.0f));
}

// Scales an RGB color by intensity, clamping each channel to 255.
Color ScaleLightColor(Color c, float intensity) {
    float k = std::max(0.0f, intensity);
    auto ch = [k](unsigned char v) {
        return static_cast<unsigned char>(std::min(255.0f, static_cast<float>(v) * k));
    };
    return Color{ ch(c.r), ch(c.g), ch(c.b), 255 };
}

std::vector<CachedModelEntry> s_modelEntries;
std::unordered_map<std::string, int> s_modelPathToIndex;

std::vector<CachedTextureEntry> s_textureEntries;
std::unordered_map<std::string, int> s_texturePathToIndex;

// Nodo-based: los punteros c_str() que se pasan a MeshKit/WorldKit siguen siendo válidos al insertar más nombres.
std::unordered_set<std::string> s_meshKitMaterialNames;

// Trims whitespace and quotes, returning an empty string for none or null placeholders.
std::string NormalizeTexturePath(const std::string &raw) {
    size_t a = raw.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = raw.find_last_not_of(" \t\r\n");
    std::string trimmed = raw.substr(a, b - a + 1);
    if (!trimmed.empty() && trimmed.front() == '"' && trimmed.back() == '"' && trimmed.size() >= 2) {
        trimmed = trimmed.substr(1, trimmed.size() - 2);
    }
    if (trimmed == "-" || trimmed == "none" || trimmed == "null") return "";
    return trimmed;
}

// Converts uppercase ASCII letters in a string to lowercase.
std::string ToLowerAscii(std::string s) {
    for (char &c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// Checks whether a file path ends with the given lowercase extension.
bool HasExtension(const std::string &path, const char *extLower) {
    std::string lower = ToLowerAscii(path);
    std::string ext(extLower);
    if (lower.size() < ext.size()) return false;
    return lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0;
}

// Replaces the file extension of a path or appends it if none exists.
std::string ReplaceExtension(const std::string &path, const char *newExt) {
    size_t slash = path.find_last_of("/\\");
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
        return path + newExt;
    }
    return path.substr(0, dot) + newExt;
}

// Returns the directory prefix from a file path, including the trailing slash.
std::string GetDirectoryName(const std::string &filePath) {
    size_t pos = filePath.find_last_of("/\\");
    return (pos == std::string::npos) ? "" : filePath.substr(0, pos + 1);
}

// Resolves a relative asset path directly or relative to a base directory.
std::string ResolveRelativePath(const std::string &baseDir, const std::string &relPath) {
    std::string clean = NormalizeTexturePath(relPath);
    if (clean.empty()) return "";
    if (FileExists(clean.c_str())) return clean;
    if (!baseDir.empty()) {
        std::string joined = baseDir + clean;
        if (FileExists(joined.c_str())) return joined;
    }
    return clean;
}

// Parses the diffuse color and diffuse map from the first material in an MTL file.
// Solo se usa cuando el nivel pide EXPLÍCITAMENTE un .mtl como textura (columna texture) o como modelo legacy.
// Los modelos .obj con varios materiales los carga raylib (LoadModel) con todos sus materiales/texturas.
bool ParseMtlFirstMaterial(const std::string &mtlPath, MtlMaterialInfo &outInfo) {
    if (mtlPath.empty() || !FileExists(mtlPath.c_str())) return false;

    std::ifstream in(mtlPath);
    if (!in.is_open()) return false;

    std::string baseDir = GetDirectoryName(mtlPath);
    std::string line;
    bool foundAny = false;

    while (std::getline(in, line)) {
        size_t a = line.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) continue;
        std::string t = line.substr(a);
        if (t.empty() || t[0] == '#') continue;

        std::istringstream iss(t);
        std::string token;
        iss >> token;

        if (token == "newmtl") {
            if (foundAny) break;
            foundAny = true;
        } else if (token == "Kd") {
            float r = 1.0f, g = 1.0f, b = 1.0f;
            if (iss >> r >> g >> b) {
                outInfo.diffuseColor = Color{
                    static_cast<unsigned char>(std::clamp(r, 0.0f, 1.0f) * 255.0f),
                    static_cast<unsigned char>(std::clamp(g, 0.0f, 1.0f) * 255.0f),
                    static_cast<unsigned char>(std::clamp(b, 0.0f, 1.0f) * 255.0f),
                    255
                };
                outInfo.hasDiffuseColor = true;
                foundAny = true;
            }
        } else if (token == "map_Kd") {
            std::string rest;
            std::getline(iss, rest);
            std::string resolved = ResolveRelativePath(baseDir, rest);
            if (!resolved.empty()) {
                outInfo.diffuseMapPath = resolved;
                foundAny = true;
            }
        }
    }
    return foundAny;
}

// Loads and caches a texture (resolving MTL files if needed) and returns its cache index.
int GetOrLoadTextureCached(const std::string &rawPath) {
    std::string texPath = NormalizeTexturePath(rawPath);
    if (texPath.empty()) return -1;

    if (HasExtension(texPath, ".mtl")) {
        MtlMaterialInfo mtl{};
        if (ParseMtlFirstMaterial(texPath, mtl) && !mtl.diffuseMapPath.empty()) {
            texPath = mtl.diffuseMapPath;
        } else {
            return -1;
        }
    }

    auto it = s_texturePathToIndex.find(texPath);
    if (it != s_texturePathToIndex.end()) {
        return it->second;
    }

    CachedTextureEntry entry{};
    if (!FileExists(texPath.c_str())) {
        TraceLog(LOG_WARNING, "LevelLoader: Texture not found '%s'", texPath.c_str());
        int idx = static_cast<int>(s_textureEntries.size());
        s_textureEntries.push_back(entry);
        s_texturePathToIndex[texPath] = idx;
        return idx;
    }

    Texture2D tex = LoadTexture(texPath.c_str());
    if (tex.id == 0) {
        TraceLog(LOG_WARNING, "LevelLoader: Failed to load texture '%s'", texPath.c_str());
        int idx = static_cast<int>(s_textureEntries.size());
        s_textureEntries.push_back(entry);
        s_texturePathToIndex[texPath] = idx;
        return idx;
    }

    entry.texture = tex;
    entry.valid = true;

    int idx = static_cast<int>(s_textureEntries.size());
    s_textureEntries.push_back(entry);
    s_texturePathToIndex[texPath] = idx;
    return idx;
}

// Returns a pointer to a valid cached texture entry by index, or nullptr if invalid.
const CachedTextureEntry *GetTextureEntry(int index) {
    if (index < 0 || index >= static_cast<int>(s_textureEntries.size())) return nullptr;
    return s_textureEntries[index].valid ? &s_textureEntries[index] : nullptr;
}

// Registers and returns a DrawKit material name based on the entity's texture or color.
const char *GetOrRegisterMeshKitMaterial(const LevelEntity &ent) {
    if (ent.texturePath.empty()) {
        return ent.surfaceTag.empty() ? "default" : ent.surfaceTag.c_str();
    }

    std::string resolvedTex = ent.texturePath;
    Color resolvedColor = ent.color;
    if (HasExtension(resolvedTex, ".mtl")) {
        MtlMaterialInfo mtl{};
        if (ParseMtlFirstMaterial(resolvedTex, mtl)) {
            if (!mtl.diffuseMapPath.empty()) resolvedTex = mtl.diffuseMapPath;
            if (mtl.hasDiffuseColor) resolvedColor = mtl.diffuseColor;
        }
    }

    const char *validTex = (!resolvedTex.empty() && FileExists(resolvedTex.c_str())) ? resolvedTex.c_str() : nullptr;
    std::string matName = "lvl_" + (validTex ? std::string(validTex) : std::string("color"));
    auto ins = s_meshKitMaterialNames.insert(std::move(matName));
    if (ins.second) {   // solo se registra la primera vez que aparece ese nombre
        DrawKit_SetMaterial(ins.first->c_str(), validTex, resolvedColor, 1.0f);
    }
    return ins.first->c_str();
}

// Unloads all cached GPU textures and clears the texture cache tables.
void ClearTextureCache() {
    for (auto &entry : s_textureEntries) {
        if (entry.valid && entry.texture.id != 0) {
            UnloadTexture(entry.texture);
            entry.texture = {};
            entry.valid = false;
        }
    }
    s_textureEntries.clear();
    s_texturePathToIndex.clear();
}

// Copies vertex positions and triangle indices from a model into a cache entry for collisions.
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

// Prepara las texturas que raylib cargó para cada material del modelo: tiling (REPEAT), mipmaps y filtrado trilineal.
// Salta la textura blanca por defecto de raylib (compartida por todo) y los mapas de cubo.
void ConfigureModelMaterialTextures(Model &m) {
    if (m.materialCount <= 0 || !m.materials) return;
    const unsigned int defaultTexId = rlGetTextureIdDefault();
    std::unordered_map<unsigned int, int> configured;   // id de textura -> nº de mipmaps tras configurarla

    for (int i = 0; i < m.materialCount; ++i) {
        for (int k = 0; k <= MATERIAL_MAP_HEIGHT; ++k) {   // mapas 2D (los cubemaps/irradiance/prefilter quedan fuera)
            Texture2D &tex = m.materials[i].maps[k].texture;
            if (tex.id == 0 || tex.id == defaultTexId) continue;

            auto it = configured.find(tex.id);
            if (it != configured.end()) {   // la misma textura en otro slot/material: solo sincroniza la copia local
                tex.mipmaps = it->second;
                continue;
            }
            SetTextureWrap(tex, TEXTURE_WRAP_REPEAT);
            GenTextureMipmaps(&tex);
            SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
            configured[tex.id] = tex.mipmaps;
        }
    }
}

// Sustituye temporalmente el difuso de TODOS los materiales por una textura de override manual
// y lo restaura al salir del ámbito (el modelo cacheado es compartido entre entidades).
struct DiffuseOverrideGuard {
    Model *model = nullptr;
    std::vector<Texture2D> saved;

    DiffuseOverrideGuard(Model &m, const CachedTextureEntry *override_) {
        if (!override_ || !override_->valid || m.materialCount <= 0 || !m.materials) return;
        model = &m;
        saved.reserve(static_cast<size_t>(m.materialCount));
        for (int i = 0; i < m.materialCount; ++i) {
            saved.push_back(m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture);
            m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = override_->texture;
        }
    }
    ~DiffuseOverrideGuard() {
        if (!model) return;
        for (size_t i = 0; i < saved.size(); ++i) {
            model->materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = saved[i];
        }
    }
    DiffuseOverrideGuard(const DiffuseOverrideGuard &) = delete;
    DiffuseOverrideGuard &operator=(const DiffuseOverrideGuard &) = delete;
};

// Loads and caches a 3D model along with its bounds, size, and collision mesh data.
int GetOrLoadModelCached(const std::string &modelPath) {
    if (modelPath.empty()) return -1;

    auto it = s_modelPathToIndex.find(modelPath);
    if (it != s_modelPathToIndex.end()) {
        return it->second;
    }

    CachedModelEntry entry{};
    if (!FileExists(modelPath.c_str())) {
        TraceLog(LOG_WARNING, "LevelLoader: Model not found '%s'", modelPath.c_str());
        int idx = static_cast<int>(s_modelEntries.size());
        s_modelEntries.push_back(entry);
        s_modelPathToIndex[modelPath] = idx;
        return idx;
    }

    Model m = LoadModel(modelPath.c_str());
    if (m.meshCount <= 0 || !m.meshes) {
        TraceLog(LOG_WARNING, "LevelLoader: Model has no meshes '%s'", modelPath.c_str());
        if (m.meshes || m.materials) {
            UnloadModel(m);
        }
        int idx = static_cast<int>(s_modelEntries.size());
        s_modelEntries.push_back(entry);
        s_modelPathToIndex[modelPath] = idx;
        return idx;
    }

    // raylib ya cargó TODOS los materiales y texturas del .mtl compañero: no se pisan aquí.
    // El override manual de textura (ent.texturePath) se aplica por entidad al dibujar (DrawDynamicEntities).
    ConfigureModelMaterialTextures(m);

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

    entry.bounds = totalBox;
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

// Returns a pointer to a valid cached model entry by index, or nullptr if invalid.
const CachedModelEntry *GetModelEntry(int index) {
    if (index < 0 || index >= static_cast<int>(s_modelEntries.size())) return nullptr;
    return s_modelEntries[index].valid ? &s_modelEntries[index] : nullptr;
}

// Unloads all cached 3D models and clears their collision buffers.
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

// Computes hitbox dimensions and bounding radius for an entity from its model or primitive type.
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
    } else if (ent.type == "sphere") {
        float diam = std::max({ 0.001f, ent.size.x, ent.size.y, ent.size.z });
        ent.hitboxSize = { diam, diam, diam };
    } else if (ent.type == "cylinder" || ent.type == "capsule") {
        float diamXZ = std::max({ 0.001f, ent.size.x, ent.size.z });
        float hY     = std::max(0.001f, ent.size.y);
        ent.hitboxSize = { diamXZ, hY, diamXZ };
    } else {
        ent.hitboxSize = {
            std::max(0.001f, ent.size.x),
            std::max(0.001f, ent.size.y),
            std::max(0.001f, ent.size.z)
        };
    }

    if (ent.type == "sphere") {
        ent.hitboxRadius = ent.hitboxSize.x * 0.5f;
    } else if (ent.type == "cylinder" || ent.type == "capsule") {
        ent.hitboxRadius = std::max(ent.hitboxSize.x, ent.hitboxSize.z) * 0.5f;
    } else {
        float maxAxis = std::max({ ent.hitboxSize.x, ent.hitboxSize.y, ent.hitboxSize.z });
        ent.hitboxRadius = maxAxis * 0.5f;
    }
}

// Maps an entity type and mass to a physics body shape kind.
PhysBodyKind ResolveBodyKind(const LevelEntity &ent) {
    if (ent.type == "sphere")   return PhysBodyKind::Sphere;
    if (ent.type == "capsule")  return PhysBodyKind::Capsule;
    if (ent.type == "cylinder") return PhysBodyKind::Cylinder;
    if (ent.type == "mesh" && ent.mass <= 0.0f) return PhysBodyKind::Mesh;
    return PhysBodyKind::Box;
}

// Determines whether an entity should be simulated as a dynamic or static physics body.
PhysMotionType ResolveMotionType(const LevelEntity &ent) {
    if (ent.mass > 0.0f) return PhysMotionType::Dynamic;
    return PhysMotionType::Static;
}

// True si el nivel fuerza un material único sobre el modelo (override manual), en vez de usar los del .mtl.
bool HasExplicitModelMaterial(const LevelEntity &ent) {
    if (!ent.texturePath.empty()) return true;
    const std::string &tag = ent.surfaceTag;
    if (tag.empty() || tag == "default") return false;
    return tag.rfind("prop", 0) != 0;   // "prop", "prop_light", "prop_spot": etiquetas del editor, no materiales
}

// Spawns a static MeshKit body or creates a PhysicsKit body for the given entity.
uint32_t CreatePhysicsBodyForEntity(const LevelEntity &ent, const CachedModelEntry *cachedModel,
                                    const char *name, uint32_t ownerId) {
    float sx = (ent.size.x > 0.0f) ? ent.size.x : 1.0f;
    float sy = (ent.size.y > 0.0f) ? ent.size.y : 1.0f;
    float sz = (ent.size.z > 0.0f) ? ent.size.z : 1.0f;

    if (ent.hasModel && !ent.modelPath.empty() && cachedModel && cachedModel->valid && ent.mass <= 0.0f) {
        MeshKitDesc mkDesc{};
        mkDesc.name         = (name && name[0] != '\0') ? name : ent.modelPath.c_str();
        mkDesc.modelPath    = ent.modelPath.c_str();
        // nullptr = usar los materiales propios del modelo (multi-material). Solo se fuerza un material único
        // si el nivel lo pide explícitamente: textura manual, o un surfaceTag distinto de "default" (nombre de material).
        mkDesc.material     = HasExplicitModelMaterial(ent) ? GetOrRegisterMeshKitMaterial(ent) : nullptr;
        mkDesc.pos          = { ent.position.x, ent.position.y, ent.position.z };
        mkDesc.rotDeg       = { ent.rotation.x, ent.rotation.y, ent.rotation.z };
        mkDesc.scale        = { sx, sy, sz };
        mkDesc.staticBody   = true;
        mkDesc.preset       = MeshCollisionPreset::MeshExact;
        mkDesc.primaryColor = ent.color;
        mkDesc.accentColor  = GOLD;
        MeshKit_Spawn(mkDesc);
        return 0;
    }

    PhysBodyDesc desc{};
    desc.name     = name;
    desc.kind     = ResolveBodyKind(ent);
    desc.motion   = ResolveMotionType(ent);
    desc.pos      = PhysVec3{ ent.position.x, ent.position.y, ent.position.z };
    desc.rotDeg   = PhysVec3{ ent.rotation.x, ent.rotation.y, ent.rotation.z };
    desc.size     = PhysVec3{ ent.hitboxSize.x, ent.hitboxSize.y, ent.hitboxSize.z };
    if (desc.kind == PhysBodyKind::Sphere) {
        desc.radius = std::max(0.05f, ent.hitboxSize.x * 0.5f);
        desc.height = desc.radius * 2.0f;
    } else if (desc.kind == PhysBodyKind::Cylinder || desc.kind == PhysBodyKind::Capsule) {
        desc.radius = std::max(0.05f, std::max(ent.hitboxSize.x, ent.hitboxSize.z) * 0.5f);
        desc.height = std::max(0.1f, ent.hitboxSize.y);
    } else {
        desc.radius = std::max(0.05f, ent.hitboxRadius);
        desc.height = std::max(0.1f, ent.hitboxSize.y);
    }
    desc.mass     = (desc.motion == PhysMotionType::Dynamic) ? ent.mass : 0.0f;
    desc.isSensor = ent.isSensor;
    desc.ownerId  = ownerId;

    if (desc.kind == PhysBodyKind::Mesh && cachedModel && cachedModel->valid &&
        !cachedModel->meshVertices.empty() && cachedModel->meshIndices.size() >= 3) {
        Vector3 localCenter = {
            (cachedModel->bounds.min.x + cachedModel->bounds.max.x) * 0.5f,
            (cachedModel->bounds.min.y + cachedModel->bounds.max.y) * 0.5f,
            (cachedModel->bounds.min.z + cachedModel->bounds.max.z) * 0.5f
        };
        std::vector<float> scaledVerts(cachedModel->meshVertices.size());
        for (size_t i = 0; i + 2 < cachedModel->meshVertices.size(); i += 3) {
            scaledVerts[i + 0] = (cachedModel->meshVertices[i + 0] - localCenter.x) * sx;
            scaledVerts[i + 1] = (cachedModel->meshVertices[i + 1] - localCenter.y) * sy;
            scaledVerts[i + 2] = (cachedModel->meshVertices[i + 2] - localCenter.z) * sz;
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

// Renders a primitive entity shape using DrawKit with optional texture and tint.
void DrawPrimitiveWithDrawKit(const LevelEntity &ent, const CachedTextureEntry *texEntry, Color tint) {
    Quaternion rot = QuaternionFromEuler(
        ent.rotation.x * DEG2RAD,
        ent.rotation.y * DEG2RAD,
        ent.rotation.z * DEG2RAD
    );

    float sx = (ent.size.x > 0.0f) ? ent.size.x : 1.0f;
    float sy = (ent.size.y > 0.0f) ? ent.size.y : 1.0f;
    float sz = (ent.size.z > 0.0f) ? ent.size.z : 1.0f;

    bool hasValidTex = (texEntry && texEntry->valid && texEntry->texture.id != 0);
    const char *texPath = (hasValidTex && !ent.texturePath.empty() && FileExists(ent.texturePath.c_str()))
                              ? ent.texturePath.c_str()
                              : nullptr;

    if (ent.type == "sphere") {
        float radius = std::max(0.05f, std::max({ sx, sy, sz }) * 0.5f);
        if (texPath) {
            DrawKit_DrawSphereFile(ent.position, rot, radius, texPath, tint, false);
        } else {
            DrawKit_DrawSphere(ent.position, rot, radius, tint, false);
        }
        return;
    }

    if (ent.type == "cylinder") {
        float radius = std::max(0.05f, std::max(sx, sz) * 0.5f);
        float halfHeight = std::max(0.05f, sy * 0.5f);
        if (texPath) {
            DrawKit_DrawCylinderFile(ent.position, rot, radius, halfHeight, texPath, tint, false);
        } else {
            DrawKit_DrawCylinder(ent.position, rot, radius, halfHeight, tint, false);
        }
        return;
    }

    if (ent.type == "capsule") {
        float radius = std::max(0.05f, std::max(sx, sz) * 0.5f);
        float halfHeight = std::max(0.0f, sy * 0.5f - radius);
        if (texPath) {
            DrawKit_DrawCapsuleFile(ent.position, rot, radius, halfHeight, texPath, tint, false);
        } else {
            DrawKit_DrawCapsule(ent.position, rot, radius, halfHeight, tint, false);
        }
        return;
    }

    Vector3 halfExtents = { sx * 0.5f, sy * 0.5f, sz * 0.5f };
    if (texPath) {
        DrawKit_DrawBoxFile(ent.position, rot, halfExtents, texPath, tint, false);
    } else {
        DrawKit_DrawBox(ent.position, rot, halfExtents, tint, false);
    }
}

// Builds view cone culling parameters from a Camera and screen aspect ratio.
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

// Builds view cone culling parameters from current rlgl modelview and projection matrices.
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

// Tests whether a bounding sphere lies within max distance and inside the view cone.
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

// Constructs an empty LevelLoader instance.
LevelLoader::LevelLoader() {}

// Releases all loaded level resources when LevelLoader is destroyed.
LevelLoader::~LevelLoader() {
    Unload();
}

// Removes leading and trailing whitespace characters from a string.
static std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Parses a #RRGGBB hex color string into an opaque Raylib Color.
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

// Builds and uploads a combined box mesh chunk for a subset of static entities.
static RenderChunk BuildChunkMesh(const std::vector<LevelEntity>& objects,
                                  const std::vector<size_t>& indicesList,
                                  int textureIndex) {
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
    chunk.textureIndex = textureIndex;

    const CachedTextureEntry *texEntry = GetTextureEntry(textureIndex);
    if (texEntry && texEntry->valid) {
        SetMaterialTexture(&chunk.model.materials[0], MATERIAL_MAP_DIFFUSE, texEntry->texture);
    }

    chunk.center = { (bMin.x + bMax.x) * 0.5f, (bMin.y + bMax.y) * 0.5f, (bMin.z + bMax.z) * 0.5f };
    Vector3 ext = { bMax.x - chunk.center.x, bMax.y - chunk.center.y, bMax.z - chunk.center.z };
    chunk.radius = std::sqrt(ext.x * ext.x + ext.y * ext.y + ext.z * ext.z);
    return chunk;
}

// Creates physics bodies for all static and dynamic level entities and optimizes the broad phase.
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

    PhysicsKit_OptimizeBroadPhase();
}

// Updates dynamic entity transforms from their simulated physics body transforms.
void LevelLoader::SyncPhysics() {
    bool lightMoved = false;
    for (LevelEntity &ent : dynamicObjects) {
        if (ent.physBodyId == 0 || ent.mass <= 0.0f) continue;
        PhysVec3 pos{};
        PhysVec3 rot{};
        if (PhysicsKit_GetTransform(ent.physBodyId, pos, rot)) {
            ent.position = { pos.x, pos.y, pos.z };
            ent.rotation = { rot.x, rot.y, rot.z };
            if (ent.lightId != 0) {
                Vector3 lPos = ent.isSensor ? ent.position : Vector3Add(ent.position, kPropLightOffset);
                LightKit_SetPosition(ent.lightId, lPos);
                if (ent.surfaceTag == kPropSpotTag) {
                    LightKit_SetTarget(ent.lightId, ComputeSpotTarget(lPos, ent.rotation));
                }
                lightMoved = true;
            }
        }
    }
    if (lightMoved) LightKit_SyncAll();
}

// Creates LightKit lights for "@light"/"@spot" directives and for entities tagged "prop_light"/"prop_spot".
void LevelLoader::SpawnLights() {
    DestroyLights();

    for (LevelLight &l : lights) {
        LightKitDesc desc{};
        desc.type     = l.isSpot ? LightKitType::Spot : LightKitType::Point;
        desc.position = l.position;
        desc.target   = l.target;
        desc.color    = ScaleLightColor(l.color, l.intensity);
        desc.enabled  = true;
        l.lightId = LightKit_Create(desc);
        if (l.lightId == 0) {
            TraceLog(LOG_WARNING, "LevelLoader: no free light slot for %s at (%.1f, %.1f, %.1f)",
                     l.isSpot ? "@spot" : "@light", l.position.x, l.position.y, l.position.z);
        }
    }

    auto spawnPropLights = [](std::vector<LevelEntity> &list) {
        for (LevelEntity &ent : list) {
            bool isPoint = (ent.surfaceTag == kPropLightTag);
            bool isSpot  = (ent.surfaceTag == kPropSpotTag);
            if (!isPoint && !isSpot) continue;

            LightKitDesc desc{};
            desc.type     = isSpot ? LightKitType::Spot : LightKitType::Point;
            desc.position = ent.isSensor ? ent.position : Vector3Add(ent.position, kPropLightOffset);
            desc.target   = isSpot ? ComputeSpotTarget(desc.position, ent.rotation) : Vector3{ 0.0f, 0.0f, 0.0f };
            desc.color    = ent.color; // Respeta el color/intensidad guardado desde PropDevKit
            desc.enabled  = true;
            ent.lightId = LightKit_Create(desc);
            if (ent.lightId == 0) {
                TraceLog(LOG_WARNING, "LevelLoader: no free light slot for %s at (%.1f, %.1f, %.1f)",
                         ent.surfaceTag.c_str(), ent.position.x, ent.position.y, ent.position.z);
            }
        }
    };
    spawnPropLights(worldObjects);
    spawnPropLights(dynamicObjects);
}

// Destroys every LightKit light owned by this level (safe to call repeatedly).
void LevelLoader::DestroyLights() {
    for (LevelLight &l : lights) {
        if (l.lightId != 0) LightKit_Destroy(l.lightId);
        l.lightId = 0;
    }
    for (LevelEntity &ent : worldObjects) {
        if (ent.lightId != 0) LightKit_Destroy(ent.lightId);
        ent.lightId = 0;
    }
    for (LevelEntity &ent : dynamicObjects) {
        if (ent.lightId != 0) LightKit_Destroy(ent.lightId);
        ent.lightId = 0;
    }
}

// Loads a level file, parses directives and entities, builds chunks, and registers physics bodies.
bool LevelLoader::Load(const std::string& filename) {
    Unload();

    std::ifstream file(filename);
    if (!file.is_open()) {
        TraceLog(LOG_WARNING, "LevelLoader: Failed to open %s", filename.c_str());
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
            } else if (directive == "@light") {
                std::string lx, ly, lz, lcol, lint;
                if (std::getline(ss, lx, '|') &&
                    std::getline(ss, ly, '|') &&
                    std::getline(ss, lz, '|') &&
                    std::getline(ss, lcol, '|')) {
                    LevelLight light{};
                    light.isSpot   = false;
                    light.position = { strtof(lx.c_str(), nullptr), strtof(ly.c_str(), nullptr), strtof(lz.c_str(), nullptr) };
                    light.color    = ParseHexColor(lcol);
                    if (std::getline(ss, lint, '|') && !Trim(lint).empty()) {
                        light.intensity = strtof(lint.c_str(), nullptr);
                    }
                    lights.push_back(light);
                }
            } else if (directive == "@spot") {
                std::string lx, ly, lz, tx, ty, tz, lcol, lint;
                if (std::getline(ss, lx, '|') &&
                    std::getline(ss, ly, '|') &&
                    std::getline(ss, lz, '|') &&
                    std::getline(ss, tx, '|') &&
                    std::getline(ss, ty, '|') &&
                    std::getline(ss, tz, '|') &&
                    std::getline(ss, lcol, '|')) {
                    LevelLight light{};
                    light.isSpot   = true;
                    light.position = { strtof(lx.c_str(), nullptr), strtof(ly.c_str(), nullptr), strtof(lz.c_str(), nullptr) };
                    light.target   = { strtof(tx.c_str(), nullptr), strtof(ty.c_str(), nullptr), strtof(tz.c_str(), nullptr) };
                    light.color    = ParseHexColor(lcol);
                    if (std::getline(ss, lint, '|') && !Trim(lint).empty()) {
                        light.intensity = strtof(lint.c_str(), nullptr);
                    }
                    lights.push_back(light);
                }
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

            std::string sSurface, sMass, sSensor, sModel, sRot, sTex;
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
            if (std::getline(ss, sTex, '|')) {
                ent.texturePath = NormalizeTexturePath(sTex);
            }

            // Compat: un nivel antiguo puede apuntar al .mtl; el modelo real es el .obj hermano.
            // Los materiales y texturas del .mtl los carga raylib con el modelo: NO se copian a texturePath/color
            // (texturePath es solo un override manual explícito del nivel).
            if (HasExtension(ent.modelPath, ".mtl")) {
                std::string objCandidate = ReplaceExtension(ent.modelPath, ".obj");
                if (FileExists(objCandidate.c_str())) {
                    ent.modelPath = objCandidate;
                } else {
                    ent.modelPath.clear();
                }
            }

            if (!ent.texturePath.empty()) {
                ent.cachedTextureIndex = GetOrLoadTextureCached(ent.texturePath);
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
    SpawnLights();

    TraceLog(LOG_INFO, "LevelLoader: %d static (%d GPU chunks) + %d dynamic/sensors/models + %d lights",
             (int)worldObjects.size(), (int)batchedChunks.size(), (int)dynamicObjects.size(), (int)lights.size());
    return true;
}

// Writes world settings, saved lights, and entities out to a level file.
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
    for (const auto& light : lights) {
        char hexBuf[16];
        snprintf(hexBuf, sizeof(hexBuf), "#%02X%02X%02X", light.color.r, light.color.g, light.color.b);
        if (light.isSpot) {
            out << "@spot | " << light.position.x << " | " << light.position.y << " | " << light.position.z
                << " | " << light.target.x << " | " << light.target.y << " | " << light.target.z
                << " | " << hexBuf << " | " << light.intensity << "\n";
        } else {
            out << "@light | " << light.position.x << " | " << light.position.y << " | " << light.position.z
                << " | " << hexBuf << " | " << light.intensity << "\n";
        }
    }
    out << "\n";

    auto writeEntity = [&](const LevelEntity& e) {
        char hexBuf[16];
        snprintf(hexBuf, sizeof(hexBuf), "#%02X%02X%02X", e.color.r, e.color.g, e.color.b);
        std::string texOut = e.texturePath.empty() ? "-" : e.texturePath;
        out << e.type << " | "
            << e.position.x << " | " << e.position.y << " | " << e.position.z << " | "
            << e.size.x     << " | " << e.size.y     << " | " << e.size.z     << " | "
            << hexBuf       << " | " << e.surfaceTag << " | " << e.mass       << " | "
            << (e.isSensor ? 1 : 0) << " | " << e.modelPath << " | "
            << e.rotation.x << "," << e.rotation.y << "," << e.rotation.z << " | "
            << texOut << "\n";
    };

    for (const auto& e : worldObjects)   writeEntity(e);
    for (const auto& e : dynamicObjects) writeEntity(e);
    return true;
}

// Groups static boxes by octant and texture into batched GPU mesh chunks.
void LevelLoader::BuildBatchedChunks() {
    for (auto& chunk : batchedChunks) {
        if (chunk.textureIndex >= 0 && chunk.model.materialCount > 0 && chunk.model.materials) {
            chunk.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture.id = 0;
        }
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

    std::unordered_map<uint64_t, std::vector<size_t>> buckets;
    for (size_t i = 0; i < worldObjects.size(); i++) {
        const auto& obj = worldObjects[i];
        const auto& p = obj.position;
        uint64_t oct = ((p.x >= centroid.x) ? 1ULL : 0ULL)
                     | ((p.y >= centroid.y) ? 2ULL : 0ULL)
                     | ((p.z >= centroid.z) ? 4ULL : 0ULL);
        uint64_t texKey = static_cast<uint64_t>(static_cast<uint32_t>(obj.cachedTextureIndex + 1));
        uint64_t bucketKey = (oct << 32) | texKey;
        buckets[bucketKey].push_back(i);
    }

    const size_t MAX_BOXES_PER_CHUNK = 2500;
    for (auto& kv : buckets) {
        int texIdx = static_cast<int>(kv.first & 0xFFFFFFFFULL) - 1;
        auto& group = kv.second;
        for (size_t start = 0; start < group.size(); start += MAX_BOXES_PER_CHUNK) {
            size_t end = std::min(group.size(), start + MAX_BOXES_PER_CHUNK);
            std::vector<size_t> slice(group.begin() + start, group.begin() + end);
            batchedChunks.push_back(BuildChunkMesh(worldObjects, slice, texIdx));
        }
    }
}

// Renders visible dynamic entities, 3D models, and sensors inside the camera view cone.
void LevelLoader::DrawDynamicEntities(Shader vectorShader, const Camera& camera, float maxDist) {
    // En el pase de sombras se recorta con las matrices de la luz (rlgl), no con la cámara del jugador.
    bool hasCamera = !Display_IsShadowPass() &&
                     (Vector3Length(Vector3Subtract(camera.target, camera.position)) > 1e-5f);
    ViewConeData cone = hasCamera ? BuildConeFromCamera(camera) : BuildConeFromMatrices();
    Shader activeModelShader = Display_LightingShader();

    for (const auto& ent : dynamicObjects) {
        float radius = std::max(0.1f, ent.hitboxRadius);
        if (!IsSphereVisibleInCone(cone, ent.position, radius, maxDist)) continue;

        const CachedTextureEntry *texEntry = GetTextureEntry(ent.cachedTextureIndex);

        if (ent.hasModel && !ent.modelPath.empty()) {
            const CachedModelEntry *entry = GetModelEntry(ent.cachedModelIndex);
            if (!entry || !entry->valid) continue;

            if (ent.mass <= 0.0f) continue;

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

            Vector3 localCenter = {
                (entry->bounds.min.x + entry->bounds.max.x) * 0.5f,
                (entry->bounds.min.y + entry->bounds.max.y) * 0.5f,
                (entry->bounds.min.z + entry->bounds.max.z) * 0.5f
            };

            Matrix matCenter = MatrixTranslate(-localCenter.x, -localCenter.y, -localCenter.z);
            Matrix matScale  = MatrixScale(scale.x, scale.y, scale.z);
            Matrix matRot    = MatrixRotateXYZ({
                ent.rotation.x * DEG2RAD,
                ent.rotation.y * DEG2RAD,
                ent.rotation.z * DEG2RAD
            });
            Matrix matTrans  = MatrixTranslate(ent.position.x, ent.position.y, ent.position.z);

            m.transform = MatrixMultiply(
                MatrixMultiply(MatrixMultiply(matCenter, matScale), matRot),
                matTrans
            );
            {
                // Sin override manual (texEntry == nullptr) el modelo usa los materiales de su .mtl.
                DiffuseOverrideGuard overrideGuard(m, texEntry);
                DrawModel(m, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, ent.color);
            }
            continue;
        }

        Color tint = ent.color;
        // No dibujar las esferas/nodos de luz (siguen iluminando con LightKit)
        if (ent.isSensor && (ent.surfaceTag == kPropLightTag || ent.surfaceTag == kPropSpotTag)) {
            continue;
        }

        DrawPrimitiveWithDrawKit(ent, texEntry, tint);
    }
}

// Draws the level using a default empty camera struct.
void LevelLoader::Draw(Shader vectorShader) {
    DrawWithCamera(vectorShader, {});
}

// Sorts and draws visible batched chunks front-to-back followed by dynamic entities.
void LevelLoader::DrawWithCamera(Shader vectorShader, const Camera& camera) {
    // En el pase de sombras se recorta con las matrices de la luz (rlgl), no con la cámara del jugador.
    bool hasCamera = !Display_IsShadowPass() &&
                     (Vector3Length(Vector3Subtract(camera.target, camera.position)) > 1e-5f);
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
            const CachedTextureEntry *texEntry = GetTextureEntry(chunk.textureIndex);
            if (texEntry && texEntry->valid) {
                chunk.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texEntry->texture;
            }
            DrawModel(chunk.model, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
        }
    }

    DrawDynamicEntities(vectorShader, camera, maxDist);
}

// Destroys physics bodies, chunks, entities, caches, and resets world settings.
void LevelLoader::Unload() {
    DestroyLights();
    MeshKit_Clear();
    DrawKit_ClearMaterials();
    for (const auto& ent : worldObjects) {
        if (ent.physBodyId != 0) PhysicsKit_DestroyBody(ent.physBodyId);
    }
    for (const auto& ent : dynamicObjects) {
        if (ent.physBodyId != 0) PhysicsKit_DestroyBody(ent.physBodyId);
    }
    for (auto& chunk : batchedChunks) {
        if (chunk.textureIndex >= 0 && chunk.model.materialCount > 0 && chunk.model.materials) {
            chunk.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture.id = 0;
        }
        UnloadModel(chunk.model);
    }
    batchedChunks.clear();
    worldObjects.clear();
    dynamicObjects.clear();
    lights.clear();
    s_meshKitMaterialNames.clear();
    worldSettings = LevelWorldSettings{};
    ClearModelCache();
    ClearTextureCache();
}
