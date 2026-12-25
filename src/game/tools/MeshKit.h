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
    const char         *material     = nullptr;   // nullptr/"" = usar los materiales propios del modelo (multi-material)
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

// Initializes MeshKit state and resets entry IDs.
void MeshKit_Init();
// Destroys all MeshKit entries and releases their world and physics resources.
void MeshKit_Clear();
// Shuts down MeshKit and cleans up all entries.
void MeshKit_Shutdown();

// Spawns a world mesh piece and collision volumes from desc, returning its ID.
uint32_t MeshKit_Spawn(const MeshKitDesc &desc);
// Destroys the MeshKit entry matching meshKitId, returning true if found.
bool     MeshKit_Destroy(uint32_t meshKitId);
// Enables or disables the world piece and physics bodies for meshKitId.
bool     MeshKit_SetActive(uint32_t meshKitId, bool active);

// Updates MeshKit entries for the current frame.
void MeshKit_Update(float dt);
// Draws wireframe debug shapes for active MeshKit collision volumes.
void MeshKit_DrawDebug(Color overrideColor = { 0, 0, 0, 0 });

// Returns the number of active MeshKit entries.
size_t MeshKit_Count();

#endif
