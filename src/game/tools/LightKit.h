#ifndef LIGHT_KIT_H
#define LIGHT_KIT_H

#include <raylib.h>
#include <cstdint>

enum class LightKitType {
    Point = 0,
    Directional,
    Spot
};

struct LightKitDesc {
    LightKitType type     = LightKitType::Point;
    Vector3      position = { 0.0f, 0.0f, 0.0f };
    Vector3      target   = { 0.0f, 0.0f, 0.0f };
    Color        color    = WHITE;
    bool         enabled  = true;
    bool         castShadow = true;   // entra en el presupuesto de sombras de Display (atlas)
};

// Initializes the light slot table and resets light IDs.
void     LightKit_Init();
// Shuts down LightKit and disables all active lights.
void     LightKit_Shutdown();
// Destroys all lights and disables their hardware slots.
void     LightKit_Clear();

// Allocates a light from desc and returns its ID, or 0 if no slot is available.
uint32_t LightKit_Create(const LightKitDesc &desc);
// Destroys the light matching lightId and frees its slot.
void     LightKit_Destroy(uint32_t lightId);

// Sets the world position of the specified light.
void     LightKit_SetPosition(uint32_t lightId, Vector3 pos);
// Sets the target position of the specified light.
void     LightKit_SetTarget(uint32_t lightId, Vector3 target);
// Sets the color of the specified light.
void     LightKit_SetColor(uint32_t lightId, Color color);
// Enables or disables the specified light.
void     LightKit_SetEnabled(uint32_t lightId, bool enabled);
// Returns whether the specified light is currently enabled.
bool     LightKit_IsEnabled(uint32_t lightId);
// Enables or disables shadow casting for the specified light.
void     LightKit_SetCastShadow(uint32_t lightId, bool cast);
// Returns whether the specified light casts shadows.
bool     LightKit_IsCastingShadow(uint32_t lightId);

// Synchronizes all active lights with the display system.
void     LightKit_SyncAll();

#endif
