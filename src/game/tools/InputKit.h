#ifndef INPUT_KIT_H
#define INPUT_KIT_H

#include <raylib.h>
#include "Input.h"

// InputKit: connects the action system (Input.h) with the game.
// Defines actions with default keyboard/mouse/gamepad bindings, loads/saves them in
// Configs/input.cfg, and provides high-level helpers (mouse + right-stick look).
//
// Game usage:   if (Input_Pressed(Act::Jump)) ...      float f = Input_Axis(Act::MoveForward);

// Action names (constants to avoid typos).
namespace Act {
    // Player
    constexpr const char *MoveForward  = "move_forward";   // axis: W/S, left stick Y
    constexpr const char *MoveRight    = "move_right";     // axis: D/A, left stick X
    constexpr const char *LookX        = "look_x";         // axis: arrow keys, right stick X
    constexpr const char *LookY        = "look_y";         // axis: arrow keys, right stick Y
    constexpr const char *Jump         = "jump";
    constexpr const char *Boost        = "boost";
    constexpr const char *Fire         = "fire";           // launch held object
    constexpr const char *Drop         = "drop";           // drop held object
    constexpr const char *SpawnProp    = "spawn_prop";
    constexpr const char *CycleShape   = "cycle_shape";
    constexpr const char *ToggleCursor = "toggle_cursor";
    // Dev / debug
    constexpr const char *DebugProfiler  = "debug_profiler";
    constexpr const char *Fullscreen     = "fullscreen";
    constexpr const char *ReloadLevel    = "reload_level";
    constexpr const char *ReloadScript   = "reload_script";
    constexpr const char *ToggleModel    = "toggle_model";
    constexpr const char *CyclePreset    = "cycle_preset";
    constexpr const char *ToggleHitboxes = "toggle_hitboxes";
    constexpr const char *ToggleWire     = "toggle_wire";
    constexpr const char *ToggleGrid     = "toggle_grid";
    constexpr const char *ToggleLightG   = "toggle_light_g";
    constexpr const char *ToggleLightB   = "toggle_light_b";
    constexpr const char *Audio1         = "audio_test_1";
    constexpr const char *Audio2         = "audio_test_2";
    constexpr const char *Audio3         = "audio_test_3";
}

// Loads Configs/input.cfg if present, fills in missing default actions, and saves if changed; call after InitWindow().
void InputKit_Init(const char *cfgPath = "Configs/input.cfg");

// Definition of an action and its default bindings (so each scene can register its own).
struct InputKitDef {
    const char *name;
    InputKind   kind;
    int         keyPos, keyNeg;       // 0  = no key
    int         mousePos, mouseNeg;   // -1 = no mouse button
    int         padBtnPos, padBtnNeg; // -1 = no gamepad button
    int         padAxis;              // -1 = no gamepad axis
    float       padScale;
    bool        padTrigger;
};

// Registers any missing action definitions and saves input.cfg if any were added.
void InputKit_Ensure(const InputKitDef *defs, int count, const char *cfgPath = "Configs/input.cfg");

// Returns camera rotation deltas in radians for this frame (x = right (+), y = down (+)) from mouse and right stick/arrows.
Vector2 InputKit_Look(float dt, bool mouseActive);

// Sets mouse look sensitivity in radians per pixel.
void InputKit_SetMouseSensitivity(float radiansPerPixel);
// Sets gamepad look speed in radians per second at full stick deflection.
void InputKit_SetPadLookSpeed(float radiansPerSecond);

#endif
