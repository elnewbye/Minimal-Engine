#include "DrawKit.h"
#include <raymath.h>
#include <rlgl.h>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

static constexpr const char *kDefaultTexturePath = "Textures/a.png";

struct DrawKitMaterial {
    std::string texturePath;
    Texture2D   texture{ 0 };
    Color       tint{ WHITE };
    float       uvScale = 1.0f;
};

struct PrimitiveCache {
    bool   initialized     = false;
    Shader shader{ 0 };
    bool   debugWireframes = false;
    bool   gridEnabled     = true;
    int    gridSlices      = 20;
    float  gridSpacing     = 1.0f;

    Mesh   cubeMesh{ 0 };
    Mesh   sphereMesh{ 0 };
    Mesh   cylinderMesh{ 0 };
    Model  cubeModel{ 0 };
    Model  sphereModel{ 0 };
    Model  cylinderModel{ 0 };

    std::unordered_map<std::string, Texture2D>       textureCache;
    std::unordered_map<std::string, DrawKitMaterial> materials;
    std::unordered_map<std::string, Model>           modelCache;
};

static PrimitiveCache s_dk;

// Returns the given texture if valid, or falls back to the default texture.
static Texture2D ResolveDefaultOrGivenTexture(Texture2D tex) {
    if (tex.id != 0) return tex;
    Texture2D fallback = DrawKit_GetTexture(kDefaultTexturePath);
    return (fallback.id != 0) ? fallback : Texture2D{ 0 };
}

// Flips vertical texture coordinates on a mesh and uploads the updated buffer.
static void FlipMeshTexcoordsV(Mesh &mesh) {
    if (!mesh.texcoords || mesh.vertexCount <= 0) return;
    for (int i = 0; i < mesh.vertexCount; i++) {
        mesh.texcoords[i * 2 + 1] = 1.0f - mesh.texcoords[i * 2 + 1];
    }
    UpdateMeshBuffer(mesh, 1, mesh.texcoords, mesh.vertexCount * 2 * sizeof(float), 0);
}

// Assigns a shader to all materials on a model.
static void ApplyShaderToModel(Model &m, Shader sh) {
    if (sh.id == 0 || m.materialCount <= 0 || !m.materials) return;
    for (int i = 0; i < m.materialCount; i++) {
        m.materials[i].shader = sh;
    }
}

// Applies a diffuse texture and tint color to all materials on a model.
static void ApplySurfaceToModel(Model &m, Texture2D tex, Color tint) {
    if (m.materialCount <= 0 || !m.materials) return;
    Texture2D mappedTex = (tex.id != 0) ? tex : Texture2D{ 0 };
    for (int i = 0; i < m.materialCount; i++) {
        m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = mappedTex;
        m.materials[i].maps[MATERIAL_MAP_DIFFUSE].color   = tint;
    }
}

struct WireSeg { float ax, ay, az, bx, by, bz; };
static std::vector<WireSeg> s_wireSphere;
static std::vector<WireSeg> s_wireCylinder;

// Generates unit wireframe line segments for spheres and cylinders.
static void BuildWireData() {
    const float kTwoPi = 6.28318530718f;
    const int   segs   = 16;

    // Appends a horizontal ring of line segments at height y and radius r.
    auto ringY = [&](std::vector<WireSeg> &v, float y, float r) {
        for (int i = 0; i < segs; i++) {
            float a0 = kTwoPi * (float)i / segs, a1 = kTwoPi * (float)(i + 1) / segs;
            v.push_back({ cosf(a0) * r, y, sinf(a0) * r, cosf(a1) * r, y, sinf(a1) * r });
        }
    };
    // Appends a unit circle ring in the XY plane.
    auto ringXY = [&](std::vector<WireSeg> &v) {
        for (int i = 0; i < segs; i++) {
            float a0 = kTwoPi * (float)i / segs, a1 = kTwoPi * (float)(i + 1) / segs;
            v.push_back({ cosf(a0), sinf(a0), 0.0f, cosf(a1), sinf(a1), 0.0f });
        }
    };
    // Appends a unit circle ring in the YZ plane.
    auto ringYZ = [&](std::vector<WireSeg> &v) {
        for (int i = 0; i < segs; i++) {
            float a0 = kTwoPi * (float)i / segs, a1 = kTwoPi * (float)(i + 1) / segs;
            v.push_back({ 0.0f, cosf(a0), sinf(a0), 0.0f, cosf(a1), sinf(a1) });
        }
    };

    ringY(s_wireSphere, 0.0f, 1.0f);
    ringY(s_wireSphere,  0.6f, 0.8f);
    ringY(s_wireSphere, -0.6f, 0.8f);
    ringXY(s_wireSphere);
    ringYZ(s_wireSphere);

    ringY(s_wireCylinder,  0.5f, 1.0f);
    ringY(s_wireCylinder, -0.5f, 1.0f);
    for (int i = 0; i < 8; i++) {
        float a = kTwoPi * (float)i / 8.0f;
        s_wireCylinder.push_back({ cosf(a), -0.5f, sinf(a), cosf(a), 0.5f, sinf(a) });
    }
}

// Draws scaled and translated wireframe segments in immediate mode.
static void EmitWire(const std::vector<WireSeg> &segs, float cx, float cy, float cz,
                     float sx, float sy, float sz, Color c) {
    if (s_wireSphere.empty()) BuildWireData();
    rlCheckRenderBatchLimit((int)segs.size() * 2);
    rlBegin(RL_LINES);
    rlColor4ub(c.r, c.g, c.b, c.a);
    for (const WireSeg &w : segs) {
        rlVertex3f(cx + w.ax * sx, cy + w.ay * sy, cz + w.az * sz);
        rlVertex3f(cx + w.bx * sx, cy + w.by * sy, cz + w.bz * sz);
    }
    rlEnd();
}

// Binds or disables the texture on rlgl texture slot 0.
static void BindTextureSlot0(Texture2D tex) {
    rlActiveTextureSlot(0);
    if (tex.id != 0) {
        rlEnableTexture(tex.id);
    } else {
        rlDisableTexture();
    }
}

// Resets primitive models to default white surface and unbinds texture slot 0.
static void ResetAllModelsSurface() {
    ApplySurfaceToModel(s_dk.cubeModel, { 0 }, WHITE);
    ApplySurfaceToModel(s_dk.sphereModel, { 0 }, WHITE);
    ApplySurfaceToModel(s_dk.cylinderModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

// Pushes a world position and quaternion rotation matrix onto the model-view stack.
static inline void BeginOrientedTransform(Vector3 pos, Quaternion rot) {
    float x = rot.x, y = rot.y, z = rot.z, w = rot.w;
    float x2 = x + x, y2 = y + y, z2 = z + z;
    float xx = x * x2, xy = x * y2, xz = x * z2;
    float yy = y * y2, yz = y * z2, zz = z * z2;
    float wx = w * x2, wy = w * y2, wz = w * z2;

    float m[16] = {
        1.0f - (yy + zz), xy + wz,          xz - wy,          0.0f,
        xy - wz,          1.0f - (xx + zz), yz + wx,          0.0f,
        xz + wy,          yz - wx,          1.0f - (xx + yy), 0.0f,
        pos.x,            pos.y,            pos.z,            1.0f
    };

    rlPushMatrix();
    rlMultMatrixf(m);
}

// Pops the oriented transform matrix from the model-view stack.
static inline void EndOrientedTransform() {
    rlPopMatrix();
}

// Renders an oriented box with optional texture, UV scaling, tint color, and wireframe overlay.
static void DrawBoxInternal(Vector3 pos, Quaternion rot, Vector3 halfExtents, Texture2D tex, Color color, float uvScale, bool forceWireframe) {
    if (!s_dk.initialized) return;

    float sx = halfExtents.x * 2.0f;
    float sy = halfExtents.y * 2.0f;
    float sz = halfExtents.z * 2.0f;
    float safeUv = (uvScale > 0.0001f) ? uvScale : 1.0f;
    Texture2D activeTex = ResolveDefaultOrGivenTexture(tex);

    ApplySurfaceToModel(s_dk.cubeModel, activeTex, color);
    BindTextureSlot0(activeTex);

    if (activeTex.id != 0 && fabsf(safeUv - 1.0f) > 0.0001f) {
        rlMatrixMode(RL_TEXTURE);
        rlPushMatrix();
        rlScalef(safeUv, safeUv, 1.0f);
        rlMatrixMode(RL_MODELVIEW);
    }

    BeginOrientedTransform(pos, rot);
    DrawModelEx(s_dk.cubeModel, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { sx, sy, sz }, color);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        DrawCubeWires({ 0.0f, 0.0f, 0.0f }, sx * 1.015f, sy * 1.015f, sz * 1.015f, wireCol);
    }
    EndOrientedTransform();

    if (activeTex.id != 0 && fabsf(safeUv - 1.0f) > 0.0001f) {
        rlMatrixMode(RL_TEXTURE);
        rlPopMatrix();
        rlMatrixMode(RL_MODELVIEW);
    }

    ApplySurfaceToModel(s_dk.cubeModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

// Renders an oriented cylinder with optional texture, tint color, and wireframe overlay.
static void DrawCylinderInternal(Vector3 pos, Quaternion rot, float radius, float halfHeight, Texture2D tex, Color color, bool forceWireframe) {
    if (!s_dk.initialized) return;

    float h = halfHeight * 2.0f;
    Texture2D activeTex = ResolveDefaultOrGivenTexture(tex);

    ApplySurfaceToModel(s_dk.cylinderModel, activeTex, color);
    BindTextureSlot0(activeTex);

    BeginOrientedTransform(pos, rot);
    DrawModelEx(s_dk.cylinderModel, { 0.0f, -halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, h, radius }, color);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        EmitWire(s_wireCylinder, 0, 0, 0, radius * 1.015f, h * 1.008f, radius * 1.015f, wireCol);
    }
    EndOrientedTransform();

    ApplySurfaceToModel(s_dk.cylinderModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

// Renders an oriented sphere with optional texture, tint color, and wireframe overlay.
static void DrawSphereInternal(Vector3 pos, Quaternion rot, float radius, Texture2D tex, Color color, bool forceWireframe) {
    if (!s_dk.initialized) return;

    Texture2D activeTex = ResolveDefaultOrGivenTexture(tex);

    ApplySurfaceToModel(s_dk.sphereModel, activeTex, color);
    BindTextureSlot0(activeTex);

    BeginOrientedTransform(pos, rot);
    DrawModelEx(s_dk.sphereModel, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, radius, radius }, color);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        float rw = radius * 1.015f;
        EmitWire(s_wireSphere, 0, 0, 0, rw, rw, rw, wireCol);
    }
    EndOrientedTransform();

    ApplySurfaceToModel(s_dk.sphereModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

// Renders an oriented capsule composed of a cylinder body and two end spheres.
static void DrawCapsuleInternal(Vector3 pos, Quaternion rot, float radius, float halfHeight, Texture2D tex, Color color, bool forceWireframe) {
    if (!s_dk.initialized) return;

    float cylH = halfHeight * 2.0f;
    Texture2D activeTex = ResolveDefaultOrGivenTexture(tex);

    ApplySurfaceToModel(s_dk.cylinderModel, activeTex, color);
    ApplySurfaceToModel(s_dk.sphereModel, activeTex, color);
    BindTextureSlot0(activeTex);

    BeginOrientedTransform(pos, rot);
    if (cylH > 0.0001f) {
        DrawModelEx(s_dk.cylinderModel, { 0.0f, -halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                    { radius, cylH, radius }, color);
    }
    DrawModelEx(s_dk.sphereModel, { 0.0f,  halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, radius, radius }, color);
    DrawModelEx(s_dk.sphereModel, { 0.0f, -halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, radius, radius }, color);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        float rw = radius * 1.015f;
        if (cylH > 0.0001f) {
            EmitWire(s_wireCylinder, 0, 0, 0, rw, cylH, rw, wireCol);
        }
        EmitWire(s_wireSphere, 0,  halfHeight, 0, rw, rw, rw, wireCol);
        EmitWire(s_wireSphere, 0, -halfHeight, 0, rw, rw, rw, wireCol);
    }
    EndOrientedTransform();

    ApplySurfaceToModel(s_dk.cylinderModel, { 0 }, WHITE);
    ApplySurfaceToModel(s_dk.sphereModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

// Loads and renders a cached 3D model with optional texture override, tint, and bounding box.
static void DrawModelInternal(
    const char *modelPath,
    Vector3 pos,
    Quaternion rot,
    Vector3 scale,
    Texture2D overrideTex,
    Color tint,
    bool forceWireframe
) {
    if (!s_dk.initialized) return;

    Model m = DrawKit_GetModel(modelPath);
    if (m.meshCount == 0) return;

    ApplyShaderToModel(m, s_dk.shader);

    // Solo sobrescribimos TODOS los materiales si existe un override manual real.
    // Si overrideTex.id == 0, dejamos intactos los materiales/texturas que raylib cargó del .mtl.
    std::vector<Texture2D> savedTex;
    std::vector<Color>     savedCol;
    const bool hasOverride = (overrideTex.id != 0);

    if (hasOverride && m.materialCount > 0 && m.materials) {
        savedTex.reserve(m.materialCount);
        savedCol.reserve(m.materialCount);
        for (int i = 0; i < m.materialCount; i++) {
            savedTex.push_back(m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture);
            savedCol.push_back(m.materials[i].maps[MATERIAL_MAP_DIFFUSE].color);
            m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = overrideTex;
            m.materials[i].maps[MATERIAL_MAP_DIFFUSE].color   = tint;
        }
        BindTextureSlot0(overrideTex);
    }

    BeginOrientedTransform(pos, rot);
    DrawModelEx(m, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f, scale, tint);

    if (forceWireframe || s_dk.debugWireframes) {
        BoundingBox box = GetModelBoundingBox(m);
        Vector3 minV = { box.min.x * scale.x, box.min.y * scale.y, box.min.z * scale.z };
        Vector3 maxV = { box.max.x * scale.x, box.max.y * scale.y, box.max.z * scale.z };
        DrawBoundingBox({ minV, maxV }, forceWireframe ? GREEN : BLACK);
    }
    EndOrientedTransform();

    // Restaurar materiales originales del modelo cacheado
    if (hasOverride) {
        for (size_t i = 0; i < savedTex.size(); i++) {
            m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = savedTex[i];
            m.materials[i].maps[MATERIAL_MAP_DIFFUSE].color   = savedCol[i];
        }
        BindTextureSlot0({ 0 });
    }
}

// Looks up a named material entry in the cache, or returns nullptr if missing.
static const DrawKitMaterial *ResolveMaterial(const char *name) {
    if (!name || name[0] == '\0') return nullptr;
    auto it = s_dk.materials.find(name);
    if (it == s_dk.materials.end()) return nullptr;
    return &it->second;
}

} // namespace

// Initializes primitive meshes, models, and default shader state for DrawKit.
void DrawKit_Init(Shader defaultShader) {
    if (s_dk.initialized) return;

    s_dk.shader          = defaultShader;
    s_dk.debugWireframes = false;
    s_dk.gridEnabled     = true;
    s_dk.gridSlices      = 20;
    s_dk.gridSpacing     = 1.0f;

    s_dk.cubeMesh = GenMeshCube(1.0f, 1.0f, 1.0f);
    FlipMeshTexcoordsV(s_dk.cubeMesh);
    s_dk.cubeModel = LoadModelFromMesh(s_dk.cubeMesh);
    s_dk.cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    s_dk.sphereMesh = GenMeshSphere(1.0f, 12, 12);
    FlipMeshTexcoordsV(s_dk.sphereMesh);
    s_dk.sphereModel = LoadModelFromMesh(s_dk.sphereMesh);
    s_dk.sphereModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    s_dk.cylinderMesh = GenMeshCylinder(1.0f, 1.0f, 16);
    FlipMeshTexcoordsV(s_dk.cylinderMesh);
    s_dk.cylinderModel = LoadModelFromMesh(s_dk.cylinderMesh);
    s_dk.cylinderModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    ApplyShaderToModel(s_dk.cubeModel, s_dk.shader);
    ApplyShaderToModel(s_dk.sphereModel, s_dk.shader);
    ApplyShaderToModel(s_dk.cylinderModel, s_dk.shader);

    s_dk.initialized = true;
}

// Releases cached materials, textures, models, and primitive meshes.
void DrawKit_Shutdown() {
    if (!s_dk.initialized) return;

    DrawKit_ClearMaterials();
    DrawKit_UnloadTextures();
    DrawKit_UnloadModels();

    UnloadModel(s_dk.cubeModel);
    UnloadModel(s_dk.sphereModel);
    UnloadModel(s_dk.cylinderModel);

    s_dk.cubeModel     = { 0 };
    s_dk.sphereModel   = { 0 };
    s_dk.cylinderModel = { 0 };
    s_dk.cubeMesh      = { 0 };
    s_dk.sphereMesh    = { 0 };
    s_dk.cylinderMesh  = { 0 };
    s_dk.shader        = { 0 };
    s_dk.initialized   = false;
}

// Updates the active primitive shader if changed and resets model surfaces at frame start.
void DrawKit_BeginFrame(Shader activeShader) {
    if (!s_dk.initialized) return;
    if (activeShader.id != 0 && activeShader.id != s_dk.shader.id) {
        s_dk.shader = activeShader;
        ApplyShaderToModel(s_dk.cubeModel, s_dk.shader);
        ApplyShaderToModel(s_dk.sphereModel, s_dk.shader);
        ApplyShaderToModel(s_dk.cylinderModel, s_dk.shader);
    }
    ResetAllModelsSurface();
}

// Resets primitive model surfaces and texture state at frame end.
void DrawKit_EndFrame() {
    ResetAllModelsSurface();
}

// Sets the default shader and applies it to primitive models when initialized.
void DrawKit_SetDefaultShader(Shader shader) {
    if (s_dk.shader.id == shader.id) return;
    s_dk.shader = shader;
    if (s_dk.initialized) {
        ApplyShaderToModel(s_dk.cubeModel, s_dk.shader);
        ApplyShaderToModel(s_dk.sphereModel, s_dk.shader);
        ApplyShaderToModel(s_dk.cylinderModel, s_dk.shader);
    }
}

// Returns the currently configured default shader.
Shader DrawKit_GetDefaultShader() {
    return s_dk.shader;
}

// Enables or disables automatic wireframe overlays on drawn primitives and models.
void DrawKit_SetDebugWireframes(bool enabled) {
    s_dk.debugWireframes = enabled;
}

// Returns whether debug wireframes are currently enabled.
bool DrawKit_GetDebugWireframes() {
    return s_dk.debugWireframes;
}

// Configures reference grid visibility, slice count, and cell spacing.
void DrawKit_SetGridEnabled(bool enabled, int slices, float spacing) {
    s_dk.gridEnabled = enabled;
    if (slices > 0)     s_dk.gridSlices  = slices;
    if (spacing > 0.0f) s_dk.gridSpacing = spacing;
}

// Returns whether the reference grid is enabled.
bool DrawKit_IsGridEnabled() {
    return s_dk.gridEnabled;
}

// Loads and caches a texture from disk, or returns a previously cached copy.
Texture2D DrawKit_GetTexture(const char *texturePath) {
    if (!s_dk.initialized || !texturePath || texturePath[0] == '\0') return { 0 };

    auto it = s_dk.textureCache.find(texturePath);
    if (it != s_dk.textureCache.end()) {
        return it->second;
    }

    if (!FileExists(texturePath)) {
        TraceLog(LOG_WARNING, "[DrawKit] Textura no encontrada: %s", texturePath);
        return { 0 };
    }

    Texture2D tex = LoadTexture(texturePath);
    if (tex.id == 0) {
        TraceLog(LOG_WARNING, "[DrawKit] Error al cargar textura: %s", texturePath);
        return { 0 };
    }

    SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
    s_dk.textureCache[texturePath] = tex;
    return tex;
}

// Unloads all cached textures and clears the texture cache.
void DrawKit_UnloadTextures() {
    for (auto &pair : s_dk.textureCache) {
        if (pair.second.id != 0) {
            UnloadTexture(pair.second);
        }
    }
    s_dk.textureCache.clear();
}

// Loads and caches a 3D model from disk with the default shader applied.
Model DrawKit_GetModel(const char *modelPath) {
    if (!s_dk.initialized || !modelPath || modelPath[0] == '\0') return { 0 };

    auto it = s_dk.modelCache.find(modelPath);
    if (it != s_dk.modelCache.end()) {
        return it->second;
    }

    if (!FileExists(modelPath)) {
        TraceLog(LOG_WARNING, "[DrawKit] Modelo no encontrado: %s", modelPath);
        return { 0 };
    }

    Model m = LoadModel(modelPath);
    if (m.meshCount == 0) {
        TraceLog(LOG_WARNING, "[DrawKit] Error al cargar modelo: %s", modelPath);
        return { 0 };
    }

    ApplyShaderToModel(m, s_dk.shader);

    unsigned int defaultTexId = rlGetTextureIdDefault();
    for (int i = 0; i < m.materialCount; i++) {
        Texture2D &tex = m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture;
        if (tex.id != 0 && tex.id != defaultTexId) {
            SetTextureWrap(tex, TEXTURE_WRAP_REPEAT);
            SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
        }
    }

    s_dk.modelCache[modelPath] = m;
    return m;
}

// Unloads all cached 3D models and clears the model cache.
void DrawKit_UnloadModels() {
    for (auto &pair : s_dk.modelCache) {
        if (pair.second.meshCount > 0) {
            UnloadModel(pair.second);
        }
    }
    s_dk.modelCache.clear();
}

// Registers or replaces a named material with texture, tint, and UV scale.
bool DrawKit_SetMaterial(const char *name, const char *texturePath, Color tint, float uvScale) {
    if (!name || name[0] == '\0') return false;

    DrawKitMaterial mat;
    mat.tint    = tint;
    mat.uvScale = (uvScale > 0.0001f) ? uvScale : 1.0f;

    if (texturePath && texturePath[0] != '\0') {
        mat.texturePath = texturePath;
        mat.texture     = DrawKit_GetTexture(texturePath);
    }

    s_dk.materials[name] = mat;
    return true;
}

// Updates or clears the texture of an existing named material.
bool DrawKit_SetMaterialTexture(const char *name, const char *texturePath) {
    auto it = s_dk.materials.find(name ? name : "");
    if (it == s_dk.materials.end()) return false;

    if (!texturePath || texturePath[0] == '\0') {
        it->second.texturePath.clear();
        it->second.texture = { 0 };
        return true;
    }

    Texture2D tex = DrawKit_GetTexture(texturePath);
    if (tex.id == 0) return false;

    it->second.texturePath = texturePath;
    it->second.texture     = tex;
    return true;
}

// Updates the tint color of an existing named material.
bool DrawKit_SetMaterialTint(const char *name, Color tint) {
    auto it = s_dk.materials.find(name ? name : "");
    if (it == s_dk.materials.end()) return false;
    it->second.tint = tint;
    return true;
}

// Updates the UV tiling scale of an existing named material.
bool DrawKit_SetMaterialUvScale(const char *name, float uvScale) {
    auto it = s_dk.materials.find(name ? name : "");
    if (it == s_dk.materials.end()) return false;
    it->second.uvScale = (uvScale > 0.0001f) ? uvScale : 1.0f;
    return true;
}

// Returns whether a material with the given name is registered.
bool DrawKit_HasMaterial(const char *name) {
    return ResolveMaterial(name) != nullptr;
}

// Removes all registered named materials.
void DrawKit_ClearMaterials() {
    s_dk.materials.clear();
}

// Draws an oriented solid box with a color and optional wireframe.
void DrawKit_DrawBox(Vector3 pos, Quaternion rot, Vector3 halfExtents, Color color, bool forceWireframe) {
    DrawBoxInternal(pos, rot, halfExtents, { 0 }, color, 1.0f, forceWireframe);
}

// Draws an oriented solid cylinder with a color and optional wireframe.
void DrawKit_DrawCylinder(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe) {
    DrawCylinderInternal(pos, rot, radius, halfHeight, { 0 }, color, forceWireframe);
}

// Draws an oriented solid sphere with a color and optional wireframe.
void DrawKit_DrawSphere(Vector3 pos, Quaternion rot, float radius, Color color, bool forceWireframe) {
    DrawSphereInternal(pos, rot, radius, { 0 }, color, forceWireframe);
}

// Draws an oriented solid capsule with a color and optional wireframe.
void DrawKit_DrawCapsule(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe) {
    DrawCapsuleInternal(pos, rot, radius, halfHeight, { 0 }, color, forceWireframe);
}

// Draws an oriented box using a named material's texture, tint, and UV scale.
void DrawKit_DrawBoxMat(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawBox(pos, rot, halfExtents, WHITE, forceWireframe);
        return;
    }
    DrawBoxInternal(pos, rot, halfExtents, mat->texture, mat->tint, mat->uvScale, forceWireframe);
}

// Draws an oriented cylinder using a named material's texture and tint.
void DrawKit_DrawCylinderMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawCylinder(pos, rot, radius, halfHeight, WHITE, forceWireframe);
        return;
    }
    DrawCylinderInternal(pos, rot, radius, halfHeight, mat->texture, mat->tint, forceWireframe);
}

// Draws an oriented sphere using a named material's texture and tint.
void DrawKit_DrawSphereMat(Vector3 pos, Quaternion rot, float radius, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawSphere(pos, rot, radius, WHITE, forceWireframe);
        return;
    }
    DrawSphereInternal(pos, rot, radius, mat->texture, mat->tint, forceWireframe);
}

// Draws an oriented capsule using a named material's texture and tint.
void DrawKit_DrawCapsuleMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawCapsule(pos, rot, radius, halfHeight, WHITE, forceWireframe);
        return;
    }
    DrawCapsuleInternal(pos, rot, radius, halfHeight, mat->texture, mat->tint, forceWireframe);
}

// Draws an oriented box textured from a file path with tint and optional wireframe.
void DrawKit_DrawBoxFile(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawBoxInternal(pos, rot, halfExtents, tex, tint, 1.0f, forceWireframe);
}

// Draws an oriented cylinder textured from a file path with tint and optional wireframe.
void DrawKit_DrawCylinderFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawCylinderInternal(pos, rot, radius, halfHeight, tex, tint, forceWireframe);
}

// Draws an oriented sphere textured from a file path with tint and optional wireframe.
void DrawKit_DrawSphereFile(Vector3 pos, Quaternion rot, float radius, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawSphereInternal(pos, rot, radius, tex, tint, forceWireframe);
}

// Draws an oriented capsule textured from a file path with tint and optional wireframe.
void DrawKit_DrawCapsuleFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawCapsuleInternal(pos, rot, radius, halfHeight, tex, tint, forceWireframe);
}

// Draws a cached 3D model with transform, scale, tint, and optional wireframe bounds.
void DrawKit_DrawModel(
    const char *modelPath,
    Vector3 pos,
    Quaternion rot,
    Vector3 scale,
    Color tint,
    bool forceWireframe
) {
    DrawModelInternal(modelPath, pos, rot, scale, { 0 }, tint, forceWireframe);
}

// Draws a cached 3D model using a named material's texture and tint.
void DrawKit_DrawModelMat(
    const char *modelPath,
    Vector3 pos,
    Quaternion rot,
    Vector3 scale,
    const char *materialName,
    bool forceWireframe
) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawModelInternal(modelPath, pos, rot, scale, { 0 }, WHITE, forceWireframe);
        return;
    }
    DrawModelInternal(modelPath, pos, rot, scale, mat->texture, mat->tint, forceWireframe);
}

// Draws an oriented 3D wireframe debug shape for the specified primitive kind.
void DrawKit_DrawDebugShape(
    DrawDebugShapeKind kind,
    Vector3 pos,
    Quaternion rot,
    Vector3 size,
    float radius,
    float height,
    Color color
) {
    if (!s_dk.initialized) return;

    BeginOrientedTransform(pos, rot);

    switch (kind) {
        case DrawDebugShapeKind::Box: {
            DrawCubeWires({ 0.0f, 0.0f, 0.0f }, size.x, size.y, size.z, color);
            break;
        }
        case DrawDebugShapeKind::Sphere: {
            EmitWire(s_wireSphere, 0, 0, 0, radius, radius, radius, color);
            break;
        }
        case DrawDebugShapeKind::Cylinder: {
            EmitWire(s_wireCylinder, 0, 0, 0, radius, height, radius, color);
            break;
        }
        case DrawDebugShapeKind::Capsule: {
            float cylH = fmaxf(0.1f, height - radius * 2.0f);
            float half = cylH * 0.5f;
            EmitWire(s_wireCylinder, 0, 0, 0, radius, cylH, radius, color);
            EmitWire(s_wireSphere, 0,  half, 0, radius, radius, radius, color);
            EmitWire(s_wireSphere, 0, -half, 0, radius, radius, radius, color);
            break;
        }
        default: {
            DrawCubeWires({ 0.0f, 0.0f, 0.0f }, size.x, size.y, size.z, color);
            break;
        }
    }

    EndOrientedTransform();
}

// Draws a ground reference grid with the given slice count and cell spacing.
void DrawKit_DrawGrid(int slices, float spacing) {
    if (!s_dk.initialized) return;
    DrawGrid(slices, spacing);
}

// Begins a 3D frame with activeShader, draws the grid if enabled, and ends the frame.
void DrawKit_Flush3D(Shader activeShader) {
    if (!s_dk.initialized) return;
    DrawKit_BeginFrame(activeShader);
    if (s_dk.gridEnabled) {
        DrawKit_DrawGrid(s_dk.gridSlices, s_dk.gridSpacing);
    }
    DrawKit_EndFrame();
}