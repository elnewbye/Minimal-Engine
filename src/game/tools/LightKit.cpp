#include "LightKit.h"
#include "Display.h"
#include "rlights.h"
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
};

static std::vector<LightSlot> s_lights;
static uint32_t               s_nextId = 1;

static int ToHwLightType(LightKitType type) {
    return (type == LightKitType::Directional) ? LIGHT_DIRECTIONAL : LIGHT_POINT;
}

static LightSlot *FindById(uint32_t id) {
    for (LightSlot &l : s_lights) {
        if (l.active && l.id == id) return &l;
    }
    return nullptr;
}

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

void LightKit_Init() {
    s_lights.clear();
    s_nextId = 1;
}

void LightKit_Shutdown() {
    LightKit_Clear();
}

void LightKit_Clear() {
    for (LightSlot &l : s_lights) {
        if (l.active && l.hwIndex >= 0) {
            Display_SyncLight(l.hwIndex, ToHwLightType(l.type), l.position, l.target, l.color, false);
        }
    }
    s_lights.clear();
}

uint32_t LightKit_Create(const LightKitDesc &desc) {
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

    s_lights.push_back(slot);
    Display_SyncLight(slot.hwIndex, ToHwLightType(slot.type), slot.position, slot.target, slot.color, slot.enabled);
    return slot.id;
}

void LightKit_Destroy(uint32_t lightId) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    if (l->hwIndex >= 0) {
        Display_SyncLight(l->hwIndex, ToHwLightType(l->type), l->position, l->target, l->color, false);
    }
    l->active = false;
}

void LightKit_SetPosition(uint32_t lightId, Vector3 pos) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->position = pos;
}

void LightKit_SetTarget(uint32_t lightId, Vector3 target) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->target = target;
}

void LightKit_SetColor(uint32_t lightId, Color color) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->color = color;
}

void LightKit_SetEnabled(uint32_t lightId, bool enabled) {
    LightSlot *l = FindById(lightId);
    if (!l) return;
    l->enabled = enabled;
}

bool LightKit_IsEnabled(uint32_t lightId) {
    const LightSlot *l = FindById(lightId);
    return l ? l->enabled : false;
}

void LightKit_SyncAll() {
    for (const LightSlot &l : s_lights) {
        if (l.active && l.hwIndex >= 0) {
            Display_SyncLight(l.hwIndex, ToHwLightType(l.type), l.position, l.target, l.color, l.enabled);
        }
    }
}
