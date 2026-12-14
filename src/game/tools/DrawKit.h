#pragma once

#include <raylib.h>

enum class DrawDebugShapeKind {
    Box = 0,
    Cylinder,
    Sphere,
    Capsule
};

// Initializes primitive geometry, cached models, and default shader state.
void DrawKit_Init(Shader defaultShader);
// Unloads cached assets and releases primitive meshes and models.
void DrawKit_Shutdown();

// Prepares primitive surfaces and updates the active shader at frame start.
void DrawKit_BeginFrame(Shader activeShader);
// Resets primitive surface settings and unbinds textures at frame end.
void DrawKit_EndFrame();

// Sets the default shader used by DrawKit primitives and models.
void   DrawKit_SetDefaultShader(Shader shader);
// Returns the currently configured default shader.
Shader DrawKit_GetDefaultShader();

// Enables or disables wireframe overlays on drawn primitives and models.
void DrawKit_SetDebugWireframes(bool enabled);
// Returns whether wireframe overlays are currently enabled.
bool DrawKit_GetDebugWireframes();

// Configures ground grid visibility, slice count, and spacing.
void DrawKit_SetGridEnabled(bool enabled, int slices = 20, float spacing = 1.0f);
// Returns whether the ground grid is enabled.
bool DrawKit_IsGridEnabled();

// Gestion de texturas por ruta (cacheadas) y materiales editables
// Loads and caches a texture by file path, or returns it if already loaded.
Texture2D DrawKit_GetTexture(const char *texturePath);
// Unloads all cached textures and clears the texture cache.
void      DrawKit_UnloadTextures();

// Creates or updates a named material with texture, tint, and UV scale.
bool DrawKit_SetMaterial(const char *name, const char *texturePath = nullptr, Color tint = WHITE, float uvScale = 1.0f);
// Sets or clears the texture of an existing named material.
bool DrawKit_SetMaterialTexture(const char *name, const char *texturePath);
// Sets the tint color of an existing named material.
bool DrawKit_SetMaterialTint(const char *name, Color tint);
// Sets the UV tiling scale of an existing named material.
bool DrawKit_SetMaterialUvScale(const char *name, float uvScale);
// Returns whether a material with the given name exists.
bool DrawKit_HasMaterial(const char *name);
// Removes all registered named materials.
void DrawKit_ClearMaterials();

// Primitivas base por color (compatibilidad directa)
// Draws an oriented solid box with a color and optional wireframe.
void DrawKit_DrawBox(Vector3 pos, Quaternion rot, Vector3 halfExtents, Color color, bool forceWireframe = false);
// Draws an oriented solid cylinder with a color and optional wireframe.
void DrawKit_DrawCylinder(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe = false);
// Draws an oriented solid sphere with a color and optional wireframe.
void DrawKit_DrawSphere(Vector3 pos, Quaternion rot, float radius, Color color, bool forceWireframe = false);
// Draws an oriented solid capsule with a color and optional wireframe.
void DrawKit_DrawCapsule(Vector3 pos, Quaternion rot, float radius, float halfHeight, Color color, bool forceWireframe = false);

// Primitivas por material registrado
// Draws an oriented box using a registered material's surface properties.
void DrawKit_DrawBoxMat(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *materialName, bool forceWireframe = false);
// Draws an oriented cylinder using a registered material's surface properties.
void DrawKit_DrawCylinderMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe = false);
// Draws an oriented sphere using a registered material's surface properties.
void DrawKit_DrawSphereMat(Vector3 pos, Quaternion rot, float radius, const char *materialName, bool forceWireframe = false);
// Draws an oriented capsule using a registered material's surface properties.
void DrawKit_DrawCapsuleMat(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *materialName, bool forceWireframe = false);

// Primitivas por ruta de archivo directa (cacheada)
// Draws an oriented box textured from a file path with tint and optional wireframe.
void DrawKit_DrawBoxFile(Vector3 pos, Quaternion rot, Vector3 halfExtents, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);
// Draws an oriented cylinder textured from a file path with tint and optional wireframe.
void DrawKit_DrawCylinderFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);
// Draws an oriented sphere textured from a file path with tint and optional wireframe.
void DrawKit_DrawSphereFile(Vector3 pos, Quaternion rot, float radius, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);
// Draws an oriented capsule textured from a file path with tint and optional wireframe.
void DrawKit_DrawCapsuleFile(Vector3 pos, Quaternion rot, float radius, float halfHeight, const char *texturePath, Color tint = WHITE, bool forceWireframe = false);

// Gestion de modelos 3D por ruta (cacheados)
// Loads and caches a 3D model by file path, or returns it if already loaded.
Model DrawKit_GetModel(const char *modelPath);
// Unloads all cached 3D models and clears the model cache.
void  DrawKit_UnloadModels();

// Draws a cached 3D model with transform, scale, tint, and optional wireframe bounds.
void DrawKit_DrawModel(
    const char *modelPath,
    Vector3 pos,
    Quaternion rot,
    Vector3 scale = { 1.0f, 1.0f, 1.0f },
    Color tint = WHITE,
    bool forceWireframe = false
);

// Draws a cached 3D model using a registered material's surface properties.
void DrawKit_DrawModelMat(
    const char *modelPath,
    Vector3 pos,
    Quaternion rot,
    Vector3 scale = { 1.0f, 1.0f, 1.0f },
    const char *materialName = nullptr,
    bool forceWireframe = false
);

// Draws a 3D wireframe debug shape for the specified primitive kind.
void DrawKit_DrawDebugShape(
    DrawDebugShapeKind kind,
    Vector3 pos,
    Quaternion rot,
    Vector3 size,
    float radius,
    float height,
    Color color
);

// Draws a reference grid with the specified slice count and cell spacing.
void DrawKit_DrawGrid(int slices, float spacing);
// Begins a 3D frame, draws the reference grid if enabled, and ends the frame.
void DrawKit_Flush3D(Shader activeShader);
