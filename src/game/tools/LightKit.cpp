#include "LightKit.h"
#include "Display.h"
#include "rlights.h"
#include <algorithm>
#include <vector>

namespace {

struct LightSlot {
    bool         active   = false;
    uint32_t     id       = 0;
    int          hwIndex  = -1;
    LightKitType type     = LightKitType::Point;
    Vector3      position = { 0.0f, 0.0f, 0.0f };
    Vector3      target   = { 0.0f, 0.0f, 0.0f };
    Color        color    = WHITE;
    bool         enabled  = true;
    bool         castShadow = true;
};

static std::vector<LightSlot> s_lights;
static uint32_t               s_nextId = 1;

// Converts a LightKitType enum value into the corresponding hardware light type constant.
static int ToHwLightType(LightKitType type) {
    switch (type) {
        case LightKitType::Directional: return LIGHT_DIRECTIONAL; // 0
        case LightKitType::Spot:        return 2;                 // Spotlight
        case LightKitType::Point:
        default:                        return LIGHT_POINT;       // 1
    }
}

// Finds an active light slot by ID, or returns nullptr if not found.
static LightSlot *FindById(uint32_t id) {
    for (LightSlot &l : s_lights) {
        if (l.active && l.id == id) return &l;
    }
    return nullptr;
}

// Finds the first unused hardware light slot index, or returns -1 if none are free.
static int AllocateHwIndex() {
    int maxLights = Display_MaxLights();
    for (int idx = 0; idx < maxLights; ++idx) {
        bool used = false;
        for (const LightSlot &l : s_lights) {
            if (l.active && l.hwIndex == idx) {
                used = true;
                break;
            }
        }
        if (!used) return idx;
    }
    return -1;
}

} // namespace

// Clears all light slots and resets the light ID counter.
void LightKit_Init() {
    s_lights.clear();
    s_nextId = 1;
}

// Disables and clears all lights when shutting down LightKit.
void LightKit_Shutdown() {
    LightKit_Clear();
}

// Disables all active hardware lights and removes all light slots.
void LightKit_Clear() {
    for (LightSlot &l : s_lights) {
        if (l.active && l.hwIndex >= 0) {
            Display_SyncLight(l.hwIndex, ToHwLightType(l.type), l.position, l.target, l.color, false);
        }
    }
    s_lights.clear();
}

// Allocates a hardware light slot, creates a light from desc, and returns its ID (or 0 on failure).
uint32_t LightKit_Create(const LightKitDesc &desc) {
    // Descarta las luces destruidas para que la tabla no crezca con cada recarga de nivel (los IDs no se reutilizan).
    s_lights.erase(std::remove_if(s_lights.begin(), s_lights.end(),
                                  [](const LightSlot &l) { return !l.active; }),
                   s_lights.end());

    int hwIdx = AllocateHwIndex();
    if (hwIdx < 0) return 0;

    LightSlot slot{};
    slot.active   = true;
    slot.id       = s_nextId++;
    slot.hwIndex  = hwIdx;
    slot.type     = desc.type;
    slot.position = desc.position;
    slot.target   = desc.target;
    slot.color    = desc.color;
    slot.enabled  = desc.enabled;
    slot.castShadow = desc.castShadow;

    s_lights.push_back(slot);
    Display_SetLightCastShadow(slot.hwIndex, slot.castShadow);
    Display_SyncLight(slot.hwIndex, ToHwLightType(slot.type), slot.position, slot.target, slot.color, slot.enabled);
    return slot.id;
}

// Disables and deactivates the light matching lightId if it exists.
void LightKit_Destroy(uint32_t lightId) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    if (l->hwIndex >= 0) {
        Display_SyncLight(l->hwIndex, ToHwLightType(l->type), l->position, l->target, l->color, false);
    }
    l->active = false;
}

// Updates the world position of the specified light.
void LightKit_SetPosition(uint32_t lightId, Vector3 pos) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->position = pos;
}

// Updates the target position of the specified light.
void LightKit_SetTarget(uint32_t lightId, Vector3 target) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->target = target;
}

// Updates the color of the specified light.
void LightKit_SetColor(uint32_t lightId, Color color) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->color = color;
}

// Enables or disables the specified light.
void LightKit_SetEnabled(uint32_t lightId, bool enabled) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->enabled = enabled;
}

// Returns whether the specified light is currently enabled.
bool LightKit_IsEnabled(uint32_t lightId) {
    const LightSlot *l = FindById(lightId);
    return l ? l->enabled : false;
}

// Enables or disables shadow casting for the specified light.
void LightKit_SetCastShadow(uint32_t lightId, bool cast) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->castShadow = cast;
    if (l->hwIndex >= 0) Display_SetLightCastShadow(l->hwIndex, cast);
}

// Returns whether the specified light casts shadows.
bool LightKit_IsCastingShadow(uint32_t lightId) {
    const LightSlot *l = FindById(lightId);
    return l ? l->castShadow : false;
}

// Pushes all active light states to the display renderer.
void LightKit_SyncAll() {
    for (const LightSlot &l : s_lights) {
        if (l.active && l.hwIndex >= 0) {
            Display_SetLightCastShadow(l.hwIndex, l.castShadow);
            Display_SyncLight(l.hwIndex, ToHwLightType(l.type), l.position, l.target, l.color, l.enabled);
        }
    }
}
