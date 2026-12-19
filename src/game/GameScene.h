#ifndef GAME_SCENE_H
#define GAME_SCENE_H

#include <raylib.h>

// Contract between the host (Game.cpp, generic) and a concrete game/scene.
// Game.cpp handles window, input, audio, display, scripting, HUD, and the fixed-timestep loop.
// The scene handles everything in the world: physics, kits, level, player, camera, and 3D rendering.
//
// Call order:
//   Game_Init:     onLoad -> Script_Init -> onStart
//   Game_Frame:    Input_Update -> (engine hotkeys) -> onFrame(dt) -> Script_OnUpdate
//                  -> onFixedUpdate(tick) x N (100 Hz) -> onLateUpdate(dt) -> Display_Frame(camera)
//                     (inside 3D render: DrawKit_BeginFrame -> onRender3D(cam) -> DrawKit_EndFrame;
//                      after 3D and before engine HUD: onRender2D)
//   Game_Shutdown: onShutdown -> Script/Hud/Display/Audio
// Any callback can be nullptr, except getCamera.
struct Scene {
    const char *name                        = "scene";
    bool  (*onLoad)()                       = nullptr;  // assets, physics, level (before Script_Init)
    bool  (*onStart)()                      = nullptr;  // create the world: entities, player, camera
    void  (*onShutdown)()                   = nullptr;  // release scene resources
    void  (*onFrame)(float dt)              = nullptr;  // once per frame: game input, camera
    void  (*onFixedUpdate)(float tick)      = nullptr;  // fixed step: physics and simulation
    void  (*onLateUpdate)(float dt)         = nullptr;  // after fixed steps, before drawing (camera)
    void  (*onRender3D)(const Camera &cam)  = nullptr;  // 3D draw (current pass camera: player or light)
    void  (*onRender2D)()                   = nullptr;  // scene HUD / 2D draw
    const Camera &(*getCamera)()            = nullptr;  // camera used for rendering
};

// Selects and returns the active scene defined in GameSceneSelect.cpp.
const Scene *Scene_Select();

#endif
