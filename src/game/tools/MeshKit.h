#ifndef MESH_KIT_H
#define MESH_KIT_H

#include <cstddef>
#include <cstdint>
#include <raylib.h>

enum class MeshCollisionPreset {
    SingleBox = 0,
    Stepped2,
    Architectural4,
    SubMeshes,
    VertexGrid,
    MeshExact
};

struct MeshKitDesc {
    const char         *name         = "mesh_kit";
    const char         *modelPath    = nullptr;
    const char         *material     = nullptr;
    Vector3             pos          = { 0.0f, 0.0f, 0.0f };
    Vector3             rotDeg       = { 0.0f, 0.0f, 0.0f };
    Vector3             scale        = { 1.0f, 1.0f, 1.0f };
    bool                staticBody   = true;
    int                 gridCellsX   = 6;
    int                 gridCellsZ   = 6;
    MeshCollisionPreset preset       = MeshCollisionPreset::MeshExact;
    Color               primaryColor = LIME;
    Color               accentColor  = GOLD;
};

void MeshKit_Init();
void MeshKit_Clear();
void MeshKit_Shutdown();

uint32_t MeshKit_Spawn(const MeshKitDesc &desc);
bool     MeshKit_Destroy(uint32_t meshKitId);
bool     MeshKit_SetActive(uint32_t meshKitId, bool active);

void MeshKit_Update(float dt);
void MeshKit_DrawDebug(Color overrideColor = { 0, 0, 0, 0 });

size_t MeshKit_Count();

#endif
