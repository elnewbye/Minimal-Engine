#ifndef PROP_KIT_H
#define PROP_KIT_H

#include <raylib.h>
#include <cstddef>
#include <cstdint>
#include "../tools/PhysicsKit.h"

struct PropKitDesc {
    const char    *name         = "prop";
    PhysBodyKind   kind         = PhysBodyKind::Cylinder;
    PhysMotionType motion       = PhysMotionType::Dynamic;

    Vector3        pos          = { 0.0f, 0.0f, 0.0f };
    Vector3        rotDeg       = { 0.0f, 0.0f, 0.0f };
    Vector3        halfExtents  = { 0.5f, 0.5f, 0.5f }; // x = radius (cylinder/sphere/capsule), y = half height
    Vector3        scale        = { 1.0f, 1.0f, 1.0f };

    Color          color        = SKYBLUE;
    const char    *materialName = nullptr;
    const char    *textureFile  = nullptr;
    const char    *modelPath    = nullptr;

    bool           isSensor     = false;
    bool           interactable = true;
    uint32_t       ownerId      = 0;

    // Optional point light attached to the prop
    bool           emitsLight   = false;
    bool           lightEnabled = true;
    Color          lightColor   = { 255, 230, 170, 255 };
    Vector3        lightOffset  = { 0.0f, 0.75f, 0.0f };
};

struct PropKitInstance {
    uint32_t       id           = 0;
    uint32_t       bodyId       = 0;
    uint32_t       lightId      = 0;
    PropKitDesc    desc;
    Vector3        pos          = { 0.0f, 0.0f, 0.0f };
    Vector3        rotDeg       = { 0.0f, 0.0f, 0.0f };
    bool           active       = true;
};

// Clears all prop instances and resets prop IDs.
void PropKit_Init();
// Destroys all props and their associated physics bodies and lights.
void PropKit_Clear();
// Shuts down PropKit and releases all prop resources.
void PropKit_Shutdown();

// Spawns a prop with a physics body and optional light from desc, returning its ID.
uint32_t PropKit_Spawn(const PropKitDesc &desc);
// Destroys the prop matching propId and frees its resources.
bool     PropKit_Destroy(uint32_t propId);
// Activates or deactivates a prop, its physics body, and its light.
bool     PropKit_SetActive(uint32_t propId, bool active);

// Transform and light
// Sets the position and Euler rotation (in degrees) of a prop and its physics body.
bool PropKit_SetTransform(uint32_t propId, Vector3 pos, Vector3 rotDeg);
// Gets the current position and Euler rotation (in degrees) of a prop.
bool PropKit_GetTransform(uint32_t propId, Vector3 &outPos, Vector3 &outRotDeg);
// Enables or disables light emission on a prop.
bool PropKit_SetLightEnabled(uint32_t propId, bool enabled);
// Returns true if the prop has light emission currently enabled.
bool PropKit_IsLightEnabled(uint32_t propId);
// Updates the color of a prop's attached light.
bool PropKit_SetLightColor(uint32_t propId, Color color);

// Useful queries for gameplay / interaction / saving
// Returns a read-only pointer to the prop matching propId, or nullptr if not found.
const PropKitInstance *PropKit_GetById(uint32_t propId);
// Returns a read-only pointer to the prop associated with bodyId, or nullptr if not found.
const PropKitInstance *PropKit_GetByBodyId(uint32_t bodyId);
// Returns the total number of registered props.
size_t                 PropKit_Count();
// Returns a read-only pointer to the prop at index, or nullptr if out of bounds.
const PropKitInstance *PropKit_Get(size_t index);

// Synchronizes prop transforms from physics and updates attached lights.
void PropKit_Update(float dt);
// Draws active props along with optional hitboxes, selection outlines, and light gizmos.
void PropKit_Draw(uint32_t heldBodyId = 0, uint32_t selectedPropId = 0, bool drawHitboxes = false);

#endif
