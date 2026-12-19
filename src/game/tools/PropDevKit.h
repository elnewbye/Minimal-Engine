#ifndef PROP_DEV_KIT_H
#define PROP_DEV_KIT_H

#include <raylib.h>
#include <cstdint>
#include "PhysicsKit.h"

class LevelLoader;

struct PropDevKitConfig {
    bool        enabled      = true;
    Vector3     spawnOffset  = { 0.0f, 1.5f, 4.0f };
    Color       defaultColor = ORANGE;
    Color       lightColor   = { 255, 225, 150, 255 };
    Vector3     lightOffset  = { 0.0f, 0.8f, 0.0f };
    const char *savePath     = nullptr;
};

// Initializes PropDevKit state, texture presets, and PropKit.
void     PropDevKit_Init(const PropDevKitConfig &cfg = {});
// Clears active props, cached presets, and shuts down PropDevKit.
void     PropDevKit_Shutdown();
// Enables or disables PropDevKit updates and rendering.
void     PropDevKit_SetEnabled(bool enabled);
// Returns true if PropDevKit is initialized and enabled.
bool     PropDevKit_IsEnabled();

// Returns the currently selected prop ID, or 0 if none is selected.
uint32_t PropDevKit_GetSelectedPropId();
// Sets the currently selected prop ID.
void     PropDevKit_SelectProp(uint32_t propId);

// Spawns a prop of the given shape at pos with optional light emission and selects it.
// emitsLight props are small; pinned props spawn static (they do not fall).
uint32_t PropDevKit_SpawnShape(PhysBodyKind kind, Vector3 pos, bool emitsLight = false, bool pinned = false);
// Toggles the selected prop between static (pinned in place) and dynamic.
bool     PropDevKit_TogglePinSelected();
// Toggles the point light state on the selected prop and synchronizes lights.
bool     PropDevKit_ToggleSelectedLight();
// Toggles a focused spotlight on the selected prop and synchronizes lights.
bool     PropDevKit_ToggleSelectedSpot();
// Scales the selected prop's dimensions by factor while preserving transform and light state.
bool     PropDevKit_ScaleSelected(float factor);
// Adds deltaDeg (in degrees) to the selected prop's rotation.
bool     PropDevKit_RotateSelected(Vector3 deltaDeg);
// Cycles the selected prop to the next available texture preset.
bool     PropDevKit_CycleSelectedTexture();
// Cycles the selected prop to the next preset tint color.
bool     PropDevKit_CycleSelectedColor();
// Appends active props to loader and saves the level to overridePath or cfg.savePath.
bool     PropDevKit_SaveToLevel(LevelLoader &loader, const char *overridePath = nullptr);

// Updates PropDevKit hotkeys, selection/dragging, and prop simulation.
void     PropDevKit_Update(float dt, const Camera &cam);
// Draws 3D props with selection highlights and debug outlines.
void     PropDevKit_Draw3D();
// Draws the 2D Prop Dev Kit control panel and status overlay.
void     PropDevKit_Draw2D();

#endif
