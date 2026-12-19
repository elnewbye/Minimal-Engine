// Generic engine host. Does not depend on any specific game or mode.
// Manages: window, input, audio, display, scripting, HUD, profiler, and fixed-timestep loop.
// Game-specific content (world, player, physics, level) lives in a Scene (see GameScene.h).
#include <cmath>
#include <cstdio>
#include <cstdint>

#include "Game.h"
#include "GameScene.h"
#include "LoadSettings.h"
#include "Input.h"
#include "tools/InputKit.h"
#include "tools/PhysicsKit.h"
#include "LevelLoader.h"
#include "Scripting.h"
#include "Display.h"
#include "tools/DrawKit.h"
#include "tools/ObjGuard.h"
#include "Profiler.h"
#include "Audio.h"
#include "hud.h"
#include <raylib.h>

FC_ALIGNED static uint8_t s_PersistentMem[16 * 1024 * 1024];
FC_ALIGNED static uint8_t s_FrameMem[2 * 1024 * 1024];

fc::MemoryArena g_PersistentArena;
fc::MemoryArena g_FrameArena;

float delayTime;

static const Scene *s_scene       = nullptr;
static LevelLoader *s_activeLevel = nullptr;
static float        accumulator   = 0.0f;
static const float  TICK          = 1.0f / 100.0f;

static int  s_winWidth   = 1920;
static int  s_winHeight  = 980;
static int  s_maxFps     = 144;
static bool s_fullscreen = true;

// Registers or clears the active LevelLoader so the engine can sync its dynamic bodies.
void Game_SetActiveLevel(LevelLoader *level) {
    s_activeLevel = level;
}

// Returns the currently registered LevelLoader, if any.
LevelLoader *Game_GetActiveLevel() {
    return s_activeLevel;
}

// Applies fullscreen or windowed mode and refreshes the display render target.
static void ApplyFullscreenState(bool enable) {
    if (enable == IsWindowFullscreen()) return;

    if (enable) {
        int mon = GetCurrentMonitor();
        int mw  = (s_winWidth  > 0) ? s_winWidth  : GetMonitorWidth(mon);
        int mh  = (s_winHeight > 0) ? s_winHeight : GetMonitorHeight(mon);
        SetWindowSize(mw, mh);
        ToggleFullscreen();
    } else {
        ToggleFullscreen();
        int w = (s_winWidth  > 0) ? s_winWidth  : 1280;
        int h = (s_winHeight > 0) ? s_winHeight : 720;
        SetWindowSize(w, h);
    }

    s_fullscreen = IsWindowFullscreen();
    Display_ReloadTarget(Display_GetConfig().renderScale);
}

// Fallback camera used when the active scene does not provide getCamera.
static const Camera &FallbackCamera() {
    static Camera cam = { { 0.0f, 2.0f, 8.0f }, { 0.0f, 2.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, 70.0f, CAMERA_PERSPECTIVE };
    return cam;
}

// Initializes arenas, window, subsystems, scripting, and the selected scene.
bool Game_Init() {
    g_PersistentArena.Init(s_PersistentMem, sizeof(s_PersistentMem));
    g_FrameArena.Init(s_FrameMem, sizeof(s_FrameMem));

    SettingsTable engineCfg = Settings_Load("Configs/engine.cfg");
    s_winWidth              = (int)Settings_GetFloat(engineCfg, "window_width",  1920.0f);
    s_winHeight             = (int)Settings_GetFloat(engineCfg, "window_height", 980.0f);
    s_maxFps                = (int)Settings_GetFloat(engineCfg, "max_fps",       144.0f);
    s_fullscreen            = Settings_GetFloat(engineCfg, "fullscreen", 0.0f) > 0.5f;
    bool        msaa4x      = Settings_GetFloat(engineCfg, "msaa_4x",    1.0f) > 0.5f;
    const char *winTitle    = Settings_GetString(engineCfg, "window_title", "Minimal Engine - Sandbox");
    const char *dispCfg     = Settings_GetString(engineCfg, "display_cfg",  "Configs/display.cfg");
    const char *audioCfg    = Settings_GetString(engineCfg, "audio_cfg",    "Configs/audio.txt");
    const char *hudCfg      = Settings_GetString(engineCfg, "hud_cfg",      "Configs/hud.cfg");
    // "script_file" is the generic setting; "sandbox_script" is kept for backwards compatibility.
    const char *scriptFile  = Settings_GetString(engineCfg, "script_file",
                                  Settings_GetString(engineCfg, "sandbox_script", "scripts/testbed.lua"));

    unsigned int flags = 0;
    if (msaa4x)       flags |= FLAG_MSAA_4X_HINT;
    if (s_fullscreen) flags |= FLAG_FULLSCREEN_MODE;
    if (flags != 0)   SetConfigFlags(flags);

    int initW = (s_winWidth  > 0) ? s_winWidth  : 1920;
    int initH = (s_winHeight > 0) ? s_winHeight : 1080;
    InitWindow(initW, initH, winTitle);
     SetExitKey(KEY_NULL);

    if (s_fullscreen && (s_winWidth <= 0 || s_winHeight <= 0)) {
        int mon = GetCurrentMonitor();
        SetWindowSize(GetMonitorWidth(mon), GetMonitorHeight(mon));
    }

    SetTargetFPS(s_maxFps);

    InputKit_Init();      // Default actions + Configs/input.cfg overrides
    ObjGuard::Install();  // Sanitize .obj files before Raylib parses them

    Audio_Init(audioCfg);
    Display_Init(dispCfg); // Display_Init also initializes DrawKit
    Hud_Init(hudCfg);

    s_scene = Scene_Select();
    if (!s_scene) {
        TraceLog(LOG_ERROR, "[Game] Scene_Select() returned nullptr");
        return false;
    }
    TraceLog(LOG_INFO, "[Game] Scene: %s", s_scene->name ? s_scene->name : "?");

    if (s_scene->onLoad && !s_scene->onLoad()) return false;

    Script_Init(scriptFile);

    if (s_scene->onStart && !s_scene->onStart()) return false;

    // Submits 3D scene geometry through DrawKit using the active lighting shader and pass camera.
    Display_SetRender3DCallback([](const Camera &cam) {
        DrawKit_BeginFrame(Display_LightingShader());
        if (s_scene && s_scene->onRender3D) s_scene->onRender3D(cam);
        DrawKit_EndFrame();
    });
    // Submits 2D scene overlay rendering for the current frame.
    Display_SetRender2DCallback([]() {
        if (s_scene && s_scene->onRender2D) s_scene->onRender2D();
    });

    return true;
}

// Shuts down the active scene, level reference, physics kit, and core engine subsystems.
void Game_Shutdown() {
    double t0 = GetTime();
    // Logs elapsed milliseconds since the previous shutdown step.
    auto lap = [&](const char *name) {
        double t = GetTime();
        TraceLog(LOG_INFO, "SHUTDOWN %-12s %.1f ms", name, (t - t0) * 1000.0);
        t0 = t;
    };

    if (s_scene && s_scene->onShutdown) s_scene->onShutdown();
    s_activeLevel = nullptr;
    lap("Scene");

    PhysicsKit_Shutdown();   lap("PhysicsKit");
    Script_Shutdown();       lap("Script");
    Hud_Shutdown();          lap("Hud");
    Display_Shutdown();      lap("Display");   // Also calls DrawKit_Shutdown()
    Audio_Shutdown();        lap("Audio");
    CloseWindow();
}

// Handles engine-level hotkeys that operate across all scenes.
static void HandleEngineHotkeys(float delta) {
    if (Input_Pressed(Act::DebugProfiler)) Profiler_Toggle();
    if (Input_Pressed(Act::Fullscreen))    ApplyFullscreenState(!IsWindowFullscreen());
    Script_Poll(delta, Input_Pressed(Act::ReloadScript));
}

// Advances input, audio, scripts, fixed-step scene/level physics, and frame rendering.
void Game_Frame() {
    g_FrameArena.Reset();

    delayTime = (float)GetTime();
    float delta = fminf(GetFrameTime(), 0.25f);
    accumulator += delta;

    Input_Update(); // Update input first so downstream systems read current-frame actions
    Audio_Update();
    HandleEngineHotkeys(delta);

    if (s_scene && s_scene->onFrame) s_scene->onFrame(delta);

    Profiler_Begin(PROF_SCRIPT);
    Script_OnUpdate(delta);
    Profiler_End(PROF_SCRIPT);

    Profiler_Begin(PROF_PHYSICS);
    int steps = 0;
    while (accumulator >= TICK && steps < 2) {
        if (s_scene && s_scene->onFixedUpdate) s_scene->onFixedUpdate(TICK);
        if (s_activeLevel) s_activeLevel->SyncPhysics();
        accumulator -= TICK;
        steps++;
    }
    if (accumulator > TICK) accumulator = 0.0f;
    Profiler_End(PROF_PHYSICS);

    if (s_scene && s_scene->onLateUpdate) s_scene->onLateUpdate(delta);

    const Camera &cam = (s_scene && s_scene->getCamera) ? s_scene->getCamera() : FallbackCamera();
    Display_Frame(cam, s_maxFps);
}
