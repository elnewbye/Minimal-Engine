#include "SandboxMeshDemo.h"
#include "../tools/MeshKit.h"
#include "../tools/PhysicsKit.h"
#include <raylib.h>
#include <cstdint>

// 0: SingleBox, 1: Stepped2, 2: Architectural4, 3: SubMeshes, 4: VertexGrid, 5: MeshExact
static bool     s_toggleObj     = false;
static int      s_presetIndex   = 5;
static uint32_t s_activeMeshKit = 0;

static MeshCollisionPreset GetCurrentPreset() {
    switch (s_presetIndex) {
        case 0:  return MeshCollisionPreset::SingleBox;
        case 1:  return MeshCollisionPreset::Stepped2;
        case 2:  return MeshCollisionPreset::Architectural4;
        case 3:  return MeshCollisionPreset::SubMeshes;
        case 4:  return MeshCollisionPreset::VertexGrid;
        case 5:
        default: return MeshCollisionPreset::MeshExact;
    }
}

static const char *GetPresetName(MeshCollisionPreset preset) {
    switch (preset) {
        case MeshCollisionPreset::SingleBox:      return "SingleBox";
        case MeshCollisionPreset::Stepped2:       return "Stepped2";
        case MeshCollisionPreset::Architectural4: return "Architectural4";
        case MeshCollisionPreset::SubMeshes:      return "SubMeshes";
        case MeshCollisionPreset::VertexGrid:     return "VertexGrid";
        case MeshCollisionPreset::MeshExact:
        default:                                  return "MeshExact";
    }
}

void SbMesh_Spawn() {
    MeshKit_Clear();
    s_activeMeshKit = 0;

    bool useAltModel = s_toggleObj;
    MeshCollisionPreset preset = GetCurrentPreset();
    MeshKitDesc desc{};
    desc.name         = useAltModel ? "kit_mesh_aaa"    : "kit_mesh_church";
    desc.modelPath    = useAltModel ? "bldings/aaa.obj" : "bldings/church.obj";
    desc.material     = "perro";
    desc.pos          = { 0.0f, 0.0f, -8.0f };
    desc.rotDeg       = { 0.0f, 0.0f, 0.0f };
    desc.scale        = { 1.0f, 1.0f, 1.0f };
    desc.staticBody   = true;
    desc.gridCellsX   = 6;
    desc.gridCellsZ   = 6;
    desc.preset       = preset;
    desc.primaryColor = useAltModel ? YELLOW  : LIME;
    desc.accentColor  = useAltModel ? SKYBLUE : GOLD;

    s_activeMeshKit = MeshKit_Spawn(desc);
    PhysicsKit_OptimizeBroadPhase();
    TraceLog(LOG_INFO, "[MeshKit] Modelo: %s | Preset: %s", desc.modelPath, GetPresetName(preset));
}

void SbMesh_ToggleModel() {
    s_toggleObj = !s_toggleObj;
    if (s_toggleObj && s_presetIndex == 5) {
        s_presetIndex = 4; // Evita MeshExact en aaa.obj (herencia de cuando raylib fallaba con ese modelo)
    }
    SbMesh_Spawn();
}

void SbMesh_CyclePreset() {
    s_presetIndex = (s_presetIndex + 1) % 6;
    SbMesh_Spawn();
}
