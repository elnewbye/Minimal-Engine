#include "SandboxScene.h"
#include "SandboxCommon.h"
#include "SandboxPlayer.h"
#include "SandboxProps.h"
#include "SandboxDebug.h"
#include "PropDevKit.h"

#include "LoadSettings.h"
#include "Input.h"
#include "Display.h"
#include "Audio.h"
#include "../../engine/render/LevelLoader.h"
#include "../tools/InputKit.h"
#include "../tools/WorldKit.h"
#include "../tools/PhysicsKit.h"
#include "../tools/ActorKit.h"
#include "../tools/DrawKit.h"

// Cambia a 0 (o quita las llamadas) cuando ya no quieras el modo dev de props.
#define SANDBOX_ENABLE_PROP_DEV 1

static LevelLoader s_level;
static bool        s_showGrid = true;
#if SANDBOX_ENABLE_PROP_DEV
static bool        s_devCursorFree = false;
#endif

// Returns the configured sandbox level path from engine.cfg.
static const char *GetSandboxLevelPath() {
    SettingsTable engineCfg = Settings_Load("Configs/engine.cfg");
    return Settings_GetString(engineCfg, "sandbox_level", "Levels/testbed.lvl");
}

// Sets up the base sandbox physics world without extra props or demo meshes.
static void SetupEmptyPhysicsScene() {
    SbProps_Clear();
    PhysicsKit_Clear();
    PhysicsKit_Init(-9.81f);


}

// Reloads the level after resetting the physics world so level bodies remain intact.
static void ReloadScene() {
    const char *lvlPath = GetSandboxLevelPath();
#if SANDBOX_ENABLE_PROP_DEV
    PropDevKit_Shutdown();
    s_devCursorFree = false;
#endif
    s_level.Unload();
    SbProps_SetupMaterials();
    WorldKit_Clear();
    SetupEmptyPhysicsScene();
    s_level.Load(lvlPath);
    PhysicsKit_OptimizeBroadPhase();
    SbPlayer_Spawn();
#if SANDBOX_ENABLE_PROP_DEV
    PropDevKit_Init({ .enabled = true, .savePath = lvlPath });
#endif
}

// Handles sandbox-specific keyboard shortcuts.
static void HandleSandboxHotkeys() {
    if (Input_Pressed(Act::ReloadLevel))    ReloadScene();
    if (Input_Pressed(Act::ToggleHitboxes)) SbDebug_Toggle();

    if (Input_Pressed(Act::ToggleLightG))   Display_ToggleLight(2);
    if (Input_Pressed(Act::ToggleLightB))   Display_ToggleLight(3);

    if (Input_Pressed(Act::ToggleWire))     DrawKit_SetDebugWireframes(!DrawKit_GetDebugWireframes());
    if (Input_Pressed(Act::ToggleGrid))     s_showGrid = !s_showGrid;

#if SANDBOX_ENABLE_PROP_DEV
    if (IsKeyPressed(KEY_F2)) {
        s_devCursorFree = !s_devCursorFree;
        if (s_devCursorFree) EnableCursor();
        else DisableCursor();
    }
    if (IsKeyPressed(KEY_F10)) {
        if (PropDevKit_SaveToLevel(s_level, GetSandboxLevelPath())) {
            ReloadScene();
        }
    }
#endif
}

// Plays test 3D sound effects at the given position on debug hotkeys.
static void TestAudioHotkeys(Vector3 pos) {
    if (Input_Pressed(Act::Audio1)) {
        Audio_PlayAt3D("src/resources/Sounds/laserSmall_000.ogg", pos.x, pos.y, pos.z, 1.0f, 1.0f);
    }
    if (Input_Pressed(Act::Audio2)) {
        Audio_PlayAt3D("src/resources/Sounds/explosionCrunch_000.ogg", pos.x, pos.y, pos.z, 1.0f, 1.0f);
    }
    if (Input_Pressed(Act::Audio3)) {
        Audio_PlayAt3D("src/resources/Sounds/thrusterFire_004.ogg", pos.x, pos.y, pos.z, 1.0f, 1.0f);
    }
}

// Initializes physics when the sandbox scene loads.
static bool OnLoad() {
    SbProps_SetupMaterials();
    PhysicsKit_Init(-9.81f);
    return true;
}

// Builds the clean physics scene, loads the level after PhysicsKit_Clear, and spawns the player.
static bool OnStart() {
    const char *lvlPath = GetSandboxLevelPath();

    if (!s_level.worldSettings.generatorScript.empty()) {
        // TODO: execute generatorScript and rebuild GPU chunks:
        // Script_RunFile(s_level.worldSettings.generatorScript.c_str());
        // Script_CallGenerate(s_level.worldSettings.seed);
        // s_level.BuildBatchedChunks();
    }

    WorldKit_Clear();
    SetupEmptyPhysicsScene();
    s_level.Load(lvlPath);
    PhysicsKit_OptimizeBroadPhase();

    SbPlayer_Spawn();

    SbPlayer_InitCamera();
    SbPlayer_Update();
    DisableCursor();

#if SANDBOX_ENABLE_PROP_DEV
    s_devCursorFree = false;
    PropDevKit_Init({ .enabled = true, .savePath = lvlPath });
#endif
    return true;
}

// Per-frame sandbox updates and input handling.
static void OnFrame(float dt) {
    HandleSandboxHotkeys();

#if SANDBOX_ENABLE_PROP_DEV
    if (!s_devCursorFree) {
        SbPlayer_Update();
    }
    PropDevKit_Update(dt, SbPlayer_Camera());
#else
    (void)dt;
    SbPlayer_Update();
#endif

    TestAudioHotkeys(SbPlayer_Camera().position);
}

// Fixed-timestep simulation (100 Hz): advances physics and syncs level entity transforms.
static void OnFixedUpdate(float tick) {
    ActorKit_UpdateAll(tick);
    SbPlayer_ClearJump();
    PhysicsKit_Step(tick);
    s_level.SyncPhysics();
    WorldKit_Update(tick);
}

// Renders the 3D sandbox world, level geometry, and debug overlays.
static void OnRender3D() {
    if (s_showGrid) {
        DrawKit_DrawGrid(20, 1.0f);
    }
    WorldKit_Draw();
    s_level.DrawWithCamera(Display_LightingShader(), SbPlayer_Camera());
    SbProps_Draw(0);
#if SANDBOX_ENABLE_PROP_DEV
    PropDevKit_Draw3D();
#endif
    SbDebug_Draw(SbPlayer_Camera().position, SbPlayer_Forward());
}

#if SANDBOX_ENABLE_PROP_DEV
static void OnRender2D() {
    PropDevKit_Draw2D();
    if (PropDevKit_IsEnabled()) {
        Rectangle saveBtn{ 26.0f, 214.0f, 230.0f, 26.0f };
        Vector2 mp = GetMousePosition();
        bool hover = CheckCollisionPointRec(mp, saveBtn);
        DrawRectangleRec(saveBtn, hover ? ColorBrightness(MAROON, 0.2f) : MAROON);
        DrawRectangleLinesEx(saveBtn, 1.5f, hover ? WHITE : LIGHTGRAY);
        DrawText("Guardar Nivel [F5]", (int)saveBtn.x + 10, (int)saveBtn.y + 5, 15, WHITE);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (PropDevKit_SaveToLevel(s_level, GetSandboxLevelPath())) {
                ReloadScene();
            }
        }
    }
}
#endif

// Cleans up scene entities, level resources, and physics world on shutdown.
static void OnShutdown() {
    double t0 = GetTime();
    auto lap = [&](const char *name) {
        double t = GetTime();
        TraceLog(LOG_INFO, "SHUTDOWN %-12s %.1f ms", name, (t - t0) * 1000.0);
        t0 = t;
    };

#if SANDBOX_ENABLE_PROP_DEV
    PropDevKit_Shutdown();
    s_devCursorFree = false;
#endif
    SbPlayer_Reset();
    SbProps_Clear();
    ActorKit_Clear();        lap("ActorKit");
    WorldKit_Clear();        lap("WorldKit");

    // Unload the level before shutting down physics so level bodies are destroyed cleanly.
    s_level.Unload();        lap("LevelUnload");
    PhysicsKit_Shutdown();   lap("PhysicsKit");
}

static const Camera &GetCamera() { return SbPlayer_Camera(); }

const Scene *Sandbox_GetScene() {
    static Scene scene;
    scene.name          = "sandbox";
    scene.onLoad        = OnLoad;
    scene.onStart       = OnStart;
    scene.onShutdown    = OnShutdown;
    scene.onFrame       = OnFrame;
    scene.onFixedUpdate = OnFixedUpdate;
    scene.onRender3D    = OnRender3D;
#if SANDBOX_ENABLE_PROP_DEV
    scene.onRender2D    = OnRender2D;
#endif
    scene.getCamera     = GetCamera;
    return &scene;
}
