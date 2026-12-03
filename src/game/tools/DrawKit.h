#pragma once

#include <raylib.h>

enum class DrawDebugShapeKind {
    Box = 0,
    Cylinder,
    Sphere,
    Capsule
};

void DrawKit_Init(Shader defaultShader);
void DrawKit_Shutdown();

void DrawKit_BeginFrame(Shader activeShader);
void DrawKit_EndFrame();

void   DrawKit_SetDefaultShader(Shader shader);
Shader DrawKit_GetDefaultShader();

void DrawKit_SetDebugWireframes(bool enabled);
bool DrawKit_GetDebugWireframes();

void DrawKit_SetGridEnabled(bool enabled, int slices = 20, float spacing = 1.0f);
bool DrawKit_IsGridEnabled();

// Gestion de texturas por ruta (cacheadas) y materiales editables
Texture2D DrawKit_GetTexture(const char *texturePath);
void      DrawKit_UnloadTextures();

bool DrawKit_SetMaterial(const char *name, const char *texturePath = nullptr, Color tint = WHITE, float uvScale = 1.0f);
bool DrawKit_SetMaterialTexture(const char *name, const char *texturePath);
bool DrawKit_SetMaterialTint(const char *name, Color tint);
bool DrawKit_SetMaterialUvScale(const char *name, float uvScale);
bool DrawKit_HasMaterial(const char *name);
void DrawKit_ClearMaterials();

// Primitivas base por color (compatibilidad directa)
void DrawKit_DrawBox(Vector3 pos, Quaternion rot, Vector3 halfExtents, Color color, bool forceWireframe = false);
void DrawKit_DrawCylinder(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe = false);
void DrawKit_DrawSphere(Vector3 pos, Quaternion rot, float radius, Color color, bool forceWireframe = false);
void DrawKit_DrawCapsule(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe = false);

// Primitivas por material registrado
void DrawKit_DrawBoxMat(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *materialName, bool forceWireframe = false);
void DrawKit_DrawCylinderMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe = false);
void DrawKit_DrawSphereMat(Vector3 pos, Quaternion rot, float radius, const char *materialName, bool forceWireframe = false);
void DrawKit_DrawCapsuleMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe = false);

// Primitivas por ruta de archivo directa (cacheada)
void DrawKit_DrawBoxFile(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);
void DrawKit_DrawCylinderFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);
void DrawKit_DrawSphereFile(Vector3 pos, Quaternion rot, float radius, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);
void DrawKit_DrawCapsuleFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);

// Gestion de modelos 3D por ruta (cacheados)
Model DrawKit_GetModel(const char *modelPath);
void  DrawKit_UnloadModels();

void DrawKit_DrawModel(
    const char *modelPath,
    Vector3 pos,
    Quaternion rot,
    Vector3 scale = { 1.0f, 1.0f, 1.0f },
    Color tint = WHITE,
    bool forceWireframe = false
);

void DrawKit_DrawModelMat(
    const char *modelPath,
    Vector3 pos,
    Quaternion rot,
    Vector3 scale = { 1.0f, 1.0f, 1.0f },
    const char *materialName = nullptr,
    bool forceWireframe = false
);

void DrawKit_DrawDebugShape(
    DrawDebugShapeKind kind,
    Vector3 pos,
    Quaternion rot,
    Vector3 size,
    float radius,
    float height,
    Color color
);

void DrawKit_DrawGrid(int slices, float spacing);
void DrawKit_Flush3D(Shader activeShader);
