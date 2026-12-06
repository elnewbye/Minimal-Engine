#ifndef LIGHT_KIT_H
#define LIGHT_KIT_H

#include <raylib.h>
#include <cstdint>

enum class LightKitType {
    Point = 0,
    Directional
};

struct LightKitDesc {
    LightKitType type     = LightKitType::Point;
    Vector3      position = { 0.0f, 0.0f, 0.0f };
    Vector3      target   = { 0.0f, 0.0f, 0.0f };
    Color        color    = WHITE;
    bool         enabled  = true;
};

void     LightKit_Init();
void     LightKit_Shutdown();
void     LightKit_Clear();

uint32_t LightKit_Create(const LightKitDesc &desc);
void     LightKit_Destroy(uint32_t lightId);

void     LightKit_SetPosition(uint32_t lightId, Vector3 pos);
void     LightKit_SetTarget(uint32_t lightId, Vector3 target);
void     LightKit_SetColor(uint32_t lightId, Color color);
void     LightKit_SetEnabled(uint32_t lightId, bool enabled);
bool     LightKit_IsEnabled(uint32_t lightId);

void     LightKit_SyncAll();

#endif
