#include "DrawKit.h"
#include <raymath.h>
#include <rlgl.h>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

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

static void FlipMeshTexcoordsV(Mesh &mesh) {
    if (!mesh.texcoords || mesh.vertexCount <= 0) return;
    for (int i = 0; i < mesh.vertexCount; i++) {
        mesh.texcoords[i * 2 + 1] = 1.0f - mesh.texcoords[i * 2 + 1];
    }
    UpdateMeshBuffer(mesh, 1, mesh.texcoords, mesh.vertexCount * 2 * sizeof(float), 0);
}

static void ApplyShaderToModel(Model &m, Shader sh) {
    if (sh.id == 0 || m.materialCount <= 0 || !m.materials) return;
    for (int i = 0; i < m.materialCount; i++) {
        m.materials[i].shader = sh;
    }
}

static void ApplySurfaceToModel(Model &m, Texture2D tex, Color tint) {
    if (m.materialCount <= 0 || !m.materials) return;
    Texture2D mappedTex = (tex.id != 0) ? tex : Texture2D{ 0 };
    for (int i = 0; i < m.materialCount; i++) {
        m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = mappedTex;
        m.materials[i].maps[MATERIAL_MAP_DIFFUSE].color   = tint;
    }
}

static void ApplyModelSurface(Model &m, Texture2D tex, Color tint, Shader sh) {
    if (m.materialCount <= 0 || !m.materials) return;
    for (int i = 0; i < m.materialCount; i++) {
        if (sh.id != 0) {
            m.materials[i].shader = sh;
        }
        if (tex.id != 0) {
            m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = tex;
        }
        m.materials[i].maps[MATERIAL_MAP_DIFFUSE].color = tint;
    }
}

struct WireSeg { float ax, ay, az, bx, by, bz; };
static std::vector<WireSeg> s_wireSphere;    // radio 1, centrado en el origen
static std::vector<WireSeg> s_wireCylinder;  // radio 1, altura 1, y en [-0.5, 0.5]

static void BuildWireData() {
    const float kTwoPi = 6.28318530718f;
    const int   segs   = 16;

    auto ringY = [&](std::vector<WireSeg> &v, float y, float r) {
        for (int i = 0; i < segs; i++) {
            float a0 = kTwoPi * (float)i / segs, a1 = kTwoPi * (float)(i + 1) / segs;
            v.push_back({ cosf(a0) * r, y, sinf(a0) * r, cosf(a1) * r, y, sinf(a1) * r });
        }
    };
    auto ringXY = [&](std::vector<WireSeg> &v) {
        for (int i = 0; i < segs; i++) {
            float a0 = kTwoPi * (float)i / segs, a1 = kTwoPi * (float)(i + 1) / segs;
            v.push_back({ cosf(a0), sinf(a0), 0.0f, cosf(a1), sinf(a1), 0.0f });
        }
    };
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

static void BindTextureSlot0(Texture2D tex) {
    rlActiveTextureSlot(0);
    if (tex.id != 0) {
        rlEnableTexture(tex.id);
    } else {
        rlDisableTexture();
    }
}

static void ResetAllModelsSurface() {
    ApplySurfaceToModel(s_dk.cubeModel, { 0 }, WHITE);
    ApplySurfaceToModel(s_dk.sphereModel, { 0 }, WHITE);
    ApplySurfaceToModel(s_dk.cylinderModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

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

static inline void EndOrientedTransform() {
    rlPopMatrix();
}

static void DrawBoxInternal(Vector3 pos, Quaternion rot, Vector3 halfExtents, Texture2D tex, Color color, float uvScale, bool forceWireframe) {
    if (!s_dk.initialized) return;

    float sx = halfExtents.x * 2.0f;
    float sy = halfExtents.y * 2.0f;
    float sz = halfExtents.z * 2.0f;
    float safeUv = (uvScale > 0.0001f) ? uvScale : 1.0f;

    ApplySurfaceToModel(s_dk.cubeModel, tex, color);
    BindTextureSlot0(tex);

    if (tex.id != 0 && fabsf(safeUv - 1.0f) > 0.0001f) {
        rlMatrixMode(RL_TEXTURE);
        rlPushMatrix();
        rlScalef(safeUv, safeUv, 1.0f);
        rlMatrixMode(RL_MODELVIEW);
    }

    BeginOrientedTransform(pos, rot);
    DrawModelEx(s_dk.cubeModel, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { sx, sy, sz }, WHITE);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        DrawCubeWires({ 0.0f, 0.0f, 0.0f }, sx * 1.015f, sy * 1.015f, sz * 1.015f, wireCol);
    }
    EndOrientedTransform();

    if (tex.id != 0 && fabsf(safeUv - 1.0f) > 0.0001f) {
        rlMatrixMode(RL_TEXTURE);
        rlPopMatrix();
        rlMatrixMode(RL_MODELVIEW);
    }

    ApplySurfaceToModel(s_dk.cubeModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

static void DrawCylinderInternal(Vector3 pos, Quaternion rot, float radius, float halfHeight, Texture2D tex, Color color, bool forceWireframe) {
    if (!s_dk.initialized) return;

    float h = halfHeight * 2.0f;

    ApplySurfaceToModel(s_dk.cylinderModel, tex, color);
    BindTextureSlot0(tex);

    BeginOrientedTransform(pos, rot);
    DrawModelEx(s_dk.cylinderModel, { 0.0f, -halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, h, radius }, WHITE);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        EmitWire(s_wireCylinder, 0, 0, 0, radius * 1.015f, h * 1.008f, radius * 1.015f, wireCol);
    }
    EndOrientedTransform();

    ApplySurfaceToModel(s_dk.cylinderModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

static void DrawSphereInternal(Vector3 pos, Quaternion rot, float radius, Texture2D tex, Color color, bool forceWireframe) {
    if (!s_dk.initialized) return;

    ApplySurfaceToModel(s_dk.sphereModel, tex, color);
    BindTextureSlot0(tex);

    BeginOrientedTransform(pos, rot);
    DrawModelEx(s_dk.sphereModel, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, radius, radius }, WHITE);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        float rw = radius * 1.015f;
        EmitWire(s_wireSphere, 0, 0, 0, rw, rw, rw, wireCol);
    }
    EndOrientedTransform();

    ApplySurfaceToModel(s_dk.sphereModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

static void DrawCapsuleInternal(Vector3 pos, Quaternion rot, float radius, float halfHeight, Texture2D tex, Color color, bool forceWireframe) {
    if (!s_dk.initialized) return;

    float cylH = halfHeight * 2.0f;

    ApplySurfaceToModel(s_dk.cylinderModel, tex, color);
    ApplySurfaceToModel(s_dk.sphereModel, tex, color);
    BindTextureSlot0(tex);

    BeginOrientedTransform(pos, rot);
    DrawModelEx(s_dk.cylinderModel, { 0.0f, -halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, cylH, radius }, WHITE);
    DrawModelEx(s_dk.sphereModel, { 0.0f,  halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, radius, radius }, WHITE);
    DrawModelEx(s_dk.sphereModel, { 0.0f, -halfHeight, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f,
                { radius, radius, radius }, WHITE);

    if (forceWireframe || s_dk.debugWireframes) {
        Color wireCol = forceWireframe ? GREEN : BLACK;
        float rw = radius * 1.015f;
        EmitWire(s_wireCylinder, 0, 0, 0, rw, cylH, rw, wireCol);
        EmitWire(s_wireSphere, 0,  halfHeight, 0, rw, rw, rw, wireCol);
        EmitWire(s_wireSphere, 0, -halfHeight, 0, rw, rw, rw, wireCol);
    }
    EndOrientedTransform();

    ApplySurfaceToModel(s_dk.cylinderModel, { 0 }, WHITE);
    ApplySurfaceToModel(s_dk.sphereModel, { 0 }, WHITE);
    BindTextureSlot0({ 0 });
}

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

    ApplyModelSurface(m, overrideTex, tint, s_dk.shader);
    if (overrideTex.id != 0) {
        BindTextureSlot0(overrideTex);
    }

    BeginOrientedTransform(pos, rot);
    DrawModelEx(m, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 0.0f, scale, WHITE);

    if (forceWireframe || s_dk.debugWireframes) {
        BoundingBox box = GetModelBoundingBox(m);
        Vector3 minV = { box.min.x * scale.x, box.min.y * scale.y, box.min.z * scale.z };
        Vector3 maxV = { box.max.x * scale.x, box.max.y * scale.y, box.max.z * scale.z };
        DrawBoundingBox({ minV, maxV }, forceWireframe ? GREEN : BLACK);
    }
    EndOrientedTransform();

    if (overrideTex.id != 0) {
        BindTextureSlot0({ 0 });
    }
}

static const DrawKitMaterial *ResolveMaterial(const char *name) {
    if (!name || name[0] == '\0') return nullptr;
    auto it = s_dk.materials.find(name);
    if (it == s_dk.materials.end()) return nullptr;
    return &it->second;
}

} // namespace

void DrawKit_Init(Shader defaultShader) {
    if (s_dk.initialized) return;

    s_dk.shader        = defaultShader;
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

void DrawKit_EndFrame() {
    ResetAllModelsSurface();
}

void DrawKit_SetDefaultShader(Shader shader) {
    if (s_dk.shader.id == shader.id) return;
    s_dk.shader = shader;
    if (s_dk.initialized) {
        ApplyShaderToModel(s_dk.cubeModel, s_dk.shader);
        ApplyShaderToModel(s_dk.sphereModel, s_dk.shader);
        ApplyShaderToModel(s_dk.cylinderModel, s_dk.shader);
    }
}

Shader DrawKit_GetDefaultShader() {
    return s_dk.shader;
}

void DrawKit_SetDebugWireframes(bool enabled) {
    s_dk.debugWireframes = enabled;
}

bool DrawKit_GetDebugWireframes() {
    return s_dk.debugWireframes;
}

void DrawKit_SetGridEnabled(bool enabled, int slices, float spacing) {
    s_dk.gridEnabled = enabled;
    if (slices > 0)     s_dk.gridSlices  = slices;
    if (spacing > 0.0f) s_dk.gridSpacing = spacing;
}

bool DrawKit_IsGridEnabled() {
    return s_dk.gridEnabled;
}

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

void DrawKit_UnloadTextures() {
    for (auto &pair : s_dk.textureCache) {
        if (pair.second.id != 0) {
            UnloadTexture(pair.second);
        }
    }
    s_dk.textureCache.clear();
}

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
    s_dk.modelCache[modelPath] = m;
    return m;
}

void DrawKit_UnloadModels() {
    for (auto &pair : s_dk.modelCache) {
        if (pair.second.meshCount > 0) {
            UnloadModel(pair.second);
        }
    }
    s_dk.modelCache.clear();
}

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

bool DrawKit_SetMaterialTint(const char *name, Color tint) {
    auto it = s_dk.materials.find(name ? name : "");
    if (it == s_dk.materials.end()) return false;
    it->second.tint = tint;
    return true;
}

bool DrawKit_SetMaterialUvScale(const char *name, float uvScale) {
    auto it = s_dk.materials.find(name ? name : "");
    if (it == s_dk.materials.end()) return false;
    it->second.uvScale = (uvScale > 0.0001f) ? uvScale : 1.0f;
    return true;
}

bool DrawKit_HasMaterial(const char *name) {
    return ResolveMaterial(name) != nullptr;
}

void DrawKit_ClearMaterials() {
    s_dk.materials.clear();
}

void DrawKit_DrawBox(Vector3 pos, Quaternion rot, Vector3 halfExtents, Color color, bool forceWireframe) {
    DrawBoxInternal(pos, rot, halfExtents, { 0 }, color, 1.0f, forceWireframe);
}

void DrawKit_DrawCylinder(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe) {
    DrawCylinderInternal(pos, rot, radius, halfHeight, { 0 }, color, forceWireframe);
}

void DrawKit_DrawSphere(Vector3 pos, Quaternion rot, float radius, Color color, bool forceWireframe) {
    DrawSphereInternal(pos, rot, radius, { 0 }, color, forceWireframe);
}

void DrawKit_DrawCapsule(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe) {
    DrawCapsuleInternal(pos, rot, radius, halfHeight, { 0 }, color, forceWireframe);
}

void DrawKit_DrawBoxMat(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawBox(pos, rot, halfExtents, WHITE, forceWireframe);
        return;
    }
    DrawBoxInternal(pos, rot, halfExtents, mat->texture, mat->tint, mat->uvScale, forceWireframe);
}

void DrawKit_DrawCylinderMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawCylinder(pos, rot, radius, halfHeight, WHITE, forceWireframe);
        return;
    }
    DrawCylinderInternal(pos, rot, radius, halfHeight, mat->texture, mat->tint, forceWireframe);
}

void DrawKit_DrawSphereMat(Vector3 pos, Quaternion rot, float radius, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawSphere(pos, rot, radius, WHITE, forceWireframe);
        return;
    }
    DrawSphereInternal(pos, rot, radius, mat->texture, mat->tint, forceWireframe);
}

void DrawKit_DrawCapsuleMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe) {
    const DrawKitMaterial *mat = ResolveMaterial(materialName);
    if (!mat) {
        DrawKit_DrawCapsule(pos, rot, radius, halfHeight, WHITE, forceWireframe);
        return;
    }
    DrawCapsuleInternal(pos, rot, radius, halfHeight, mat->texture, mat->tint, forceWireframe);
}

void DrawKit_DrawBoxFile(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawBoxInternal(pos, rot, halfExtents, tex, tint, 1.0f, forceWireframe);
}

void DrawKit_DrawCylinderFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawCylinderInternal(pos, rot, radius, halfHeight, tex, tint, forceWireframe);
}

void DrawKit_DrawSphereFile(Vector3 pos, Quaternion rot, float radius, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawSphereInternal(pos, rot, radius, tex, tint, forceWireframe);
}

void DrawKit_DrawCapsuleFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint, bool forceWireframe) {
    Texture2D tex = DrawKit_GetTexture(texturePath);
    DrawCapsuleInternal(pos, rot, radius, halfHeight, tex, tint, forceWireframe);
}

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

void DrawKit_DrawGrid(int slices, float spacing) {
    if (!s_dk.initialized) return;
    DrawGrid(slices, spacing);
}

void DrawKit_Flush3D(Shader activeShader) {
    if (!s_dk.initialized) return;
    DrawKit_BeginFrame(activeShader);
    if (s_dk.gridEnabled) {
        DrawKit_DrawGrid(s_dk.gridSlices, s_dk.gridSpacing);
    }
    DrawKit_EndFrame();
}
