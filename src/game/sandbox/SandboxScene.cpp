#include "SandboxScene.h"
#include "../SceneRegistry.h"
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
#include "../tools/LightKit.h"
#include "../tools/PropKit.h"
#include <raymath.h>
#include <cstdio>
#include <cstdlib>

// Set to 0 (or remove the calls) when you no longer need the prop dev mode.
#define SANDBOX_ENABLE_PROP_DEV 1

static LevelLoader s_level;
static bool        s_showHitboxes    = false; // Starts disabled; toggled with V
static bool        s_devMode         = false; // Starts disabled; F3 toggles PropDevKit
static bool        s_showShadowAtlas = false; // F8: draws the shadow atlas on screen
static bool        s_pauseMenuOpen   = false; // ESC: basic pause menu
#if SANDBOX_ENABLE_PROP_DEV
static bool        s_devCursorFree   = false;
#endif

static bool     s_flashlightOn = true;
static uint32_t s_flashlightId = 0;

static Shader s_crtShader      = { 0 };
static int    s_locCrtTime     = -1;
static bool   s_crtEnabled     = false;       // F4
static bool   s_shadersEnabled = true;        // F6 or on-screen button

static void OnShutdown();

// Opens or closes the pause menu and manages cursor visibility.
static void SetPauseMenu(bool open) {
    s_pauseMenuOpen = open;
    if (s_pauseMenuOpen) {
        EnableCursor();
    } else {
#if SANDBOX_ENABLE_PROP_DEV
        if (!s_devMode || !s_devCursorFree) {
            DisableCursor();
        }
#else
        DisableCursor();
#endif
    }
}

// Applies the current shader state (CRT / post-processing).
static void ApplyShadersState() {
    bool active = s_shadersEnabled && s_crtEnabled && (s_crtShader.id != 0);
    Display_SetPostProcessShader(active ? s_crtShader : Shader{ 0 });
}

// Toggles the general shaders state via button or hotkey.
static void ToggleShadersEnabled() {
    s_shadersEnabled = !s_shadersEnabled;
    ApplyShadersState();
    TraceLog(LOG_INFO, "Shaders: %s", s_shadersEnabled ? "ON" : "OFF");
}

// Loads the CRT post-processing shader and registers it with Display.
static void InitSandboxCRT() {
    if (s_crtShader.id != 0) return;

    SettingsTable dispCfg = Settings_Load("Configs/display.cfg");
    const char *shaderDir = Settings_GetString(dispCfg, "shader_dir", Display_GetConfig().shaderDir);

    char vsPath[256] = { 0 };
    char fsPath[256] = { 0 };
    snprintf(vsPath, sizeof(vsPath), "%s/crt_post.vs", shaderDir);
    snprintf(fsPath, sizeof(fsPath), "%s/crt_post.fs", shaderDir);

    s_crtShader = LoadShader(vsPath, fsPath);
    if (s_crtShader.id != 0) {
        s_locCrtTime = GetShaderLocation(s_crtShader, "uTime");
        ApplyShadersState();
    }
}

// Updates the CRT shader time uniform each frame.
static void UpdateSandboxCRT() {
    if (s_crtShader.id == 0 || !s_crtEnabled || !s_shadersEnabled) return;
    if (s_locCrtTime >= 0) {
        float t = (float)GetTime();
        SetShaderValue(s_crtShader, s_locCrtTime, &t, SHADER_UNIFORM_FLOAT);
    }
}

// Detaches and unloads the CRT post-processing shader.
static void ShutdownSandboxCRT() {
    Display_SetPostProcessShader({ 0 });
    if (s_crtShader.id != 0) {
        UnloadShader(s_crtShader);
        s_crtShader  = { 0 };
        s_locCrtTime = -1;
    }
}

static void DestroyFlashlight() {
    if (s_flashlightId != 0) {
        LightKit_Destroy(s_flashlightId);
        s_flashlightId = 0;
        LightKit_SyncAll();
    }
}

static void InitFlashlight() {
    DestroyFlashlight();

    const Camera &cam = SbPlayer_Camera();
    Vector3 fwd = SbPlayer_Forward();
    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam.up));
    Vector3 lightPos = Vector3Add(
        cam.position,
        Vector3Add(
            Vector3Scale(fwd, 0.35f),
            Vector3Add(Vector3Scale(right, 0.35f), Vector3{ 0.0f, -0.25f, 0.0f })
        )
    );

    // Only create the Spot light (no visible sphere prop blocking the camera or shadow pass)
    LightKitDesc desc{};
    desc.type     = LightKitType::Spot;
    desc.position = lightPos;
    desc.target   = Vector3Add(cam.position, Vector3Scale(fwd, 8.0f));
    desc.color    = { 255, 244, 214, 255 };
    desc.enabled  = s_flashlightOn;

    s_flashlightId = LightKit_Create(desc);
    LightKit_SyncAll();
}

static void UpdateFlashlight() {
    if (s_flashlightId == 0) return;

    const Camera &cam = SbPlayer_Camera();
    Vector3 fwd = SbPlayer_Forward();
    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam.up));
    Vector3 lightPos = Vector3Add(
        cam.position,
        Vector3Add(
            Vector3Scale(fwd, 0.35f),
            Vector3Add(Vector3Scale(right, 0.35f), Vector3{ 0.0f, -0.25f, 0.0f })
        )
    );

    LightKit_SetPosition(s_flashlightId, lightPos);
    LightKit_SetTarget(s_flashlightId, Vector3Add(cam.position, Vector3Scale(fwd, 12.0f)));
    LightKit_SetEnabled(s_flashlightId, s_flashlightOn);
    LightKit_SyncAll();
}

// Returns the configured sandbox level path from engine.cfg.
static const char *GetSandboxLevelPath() {
    SettingsTable engineCfg = Settings_Load("Configs/engine.cfg");
    return Settings_GetString(engineCfg, "sandbox_level", "Levels/leveltest.txt");
}

// Piso base para que un mapa vacio se pueda usar. sandbox_floor = 0 lo quita.
static const Vector3 kFloorPos  = { 0.0f, -0.5f, 0.0f };
static const Vector3 kFloorHalf = { 40.0f, 0.5f, 40.0f };
static bool          s_floor    = true;

static void CreateFloor() {
    SettingsTable cfg = Settings_Load("Configs/engine.cfg");
    s_floor = Settings_GetFloat(cfg, "sandbox_floor", 1.0f) > 0.5f;
    if (!s_floor) return;

    PhysBodyDesc d{};
    d.name   = "base_floor";
    d.kind   = PhysBodyKind::Box;
    d.motion = PhysMotionType::Static;
    d.pos    = SbToPhys(kFloorPos);
    d.size   = { kFloorHalf.x * 2.0f, kFloorHalf.y * 2.0f, kFloorHalf.z * 2.0f };
    d.friction = 0.8f;
    PhysicsKit_CreateBody(d);
}

// Sets up the base sandbox physics world without extra props or demo meshes.
static void SetupEmptyPhysicsScene() {
    SbProps_Clear();
    PhysicsKit_Clear();
    PhysicsKit_Init(-9.81f);
    CreateFloor();
}

// Enables or disables PropDevKit.
static void SetDevMode(bool enabled, const char *lvlPath) {
    s_devMode = enabled;
    SbPlayer_SetCanJump(true);

#if SANDBOX_ENABLE_PROP_DEV
    if (s_devMode) {
        s_devCursorFree = false;
        PropDevKit_Init({ .enabled = true, .savePath = lvlPath });
        InitFlashlight(); // recreate flashlight after PropDevKit_Init (which calls PropKit_Init)
    } else {
        PropDevKit_Shutdown();
        s_devCursorFree = false;
        if (!s_pauseMenuOpen) {
            DisableCursor();
        }
        InitFlashlight();
    }
#endif
}

// Reloads the level after resetting the physics world so level bodies remain intact.
static void ReloadScene() {
    const char *lvlPath = GetSandboxLevelPath();
    bool keepDevMode = s_devMode;

    DestroyFlashlight();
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
    SbPlayer_InitCamera();
    SbPlayer_Update();

    s_showHitboxes = false;
    SetDevMode(keepDevMode, lvlPath);
}

// Handles sandbox-specific keyboard shortcuts.
static void HandleSandboxHotkeys() {
    if (IsKeyPressed(KEY_ESCAPE)) {
        SetPauseMenu(!s_pauseMenuOpen);
        return;
    }
    if (s_pauseMenuOpen) return;

    if (Input_Pressed(Act::ReloadLevel))    ReloadScene();

    if (Input_Pressed(Act::ToggleWire))     DrawKit_SetDebugWireframes(!DrawKit_GetDebugWireframes());

    // Flashlight toggle with F
    if (IsKeyPressed(KEY_F)) {
        s_flashlightOn = !s_flashlightOn;
        if (s_flashlightId != 0) {
            LightKit_SetEnabled(s_flashlightId, s_flashlightOn);
            LightKit_SyncAll();
        }
    }

    // Hitbox viewer with V (starts disabled)
    if (IsKeyPressed(KEY_V)) {
        s_showHitboxes = !s_showHitboxes;
    }

    // F3: toggle PropDevKit
    if (IsKeyPressed(KEY_F3)) {
        SetDevMode(!s_devMode, GetSandboxLevelPath());
    }

    // CRT toggle with F4
    if (IsKeyPressed(KEY_F4)) {
        s_crtEnabled = !s_crtEnabled;
        ApplyShadersState();
    }

    // Shaders ON/OFF with F6
    if (IsKeyPressed(KEY_F6)) {
        ToggleShadersEnabled();
    }

    // Shadows ON/OFF with F7
    if (IsKeyPressed(KEY_F7)) {
        Display_SetShadowsEnabled(!Display_ShadowsEnabled());
        TraceLog(LOG_INFO, "Shadows: %s", Display_ShadowsEnabled() ? "ON" : "OFF");
    }

    // Debug shadow atlas with F8
    if (IsKeyPressed(KEY_F8)) {
        s_showShadowAtlas = !s_showShadowAtlas;
    }

#if SANDBOX_ENABLE_PROP_DEV
    if (s_devMode) {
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
    }
#endif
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
    s_pauseMenuOpen = false;
    DisableCursor();

    s_showHitboxes = false;
    SetDevMode(false, lvlPath);

    InitSandboxCRT();

    // Unico sonido de la plantilla: grillos en loop
    Audio_SetLoop("noche", 0.45f, 1.0f, false);

    return true;
}

// Per-frame sandbox updates and input handling.
static void OnFrame(float dt) {
    HandleSandboxHotkeys();
    if (s_pauseMenuOpen) {
        return;
    }

#if SANDBOX_ENABLE_PROP_DEV
    if (!s_devMode || !s_devCursorFree) {
        SbPlayer_Update();
    }
    if (s_devMode) {
        PropDevKit_Update(dt, SbPlayer_Camera());
    }
#else
    (void)dt;
    SbPlayer_Update();
#endif

    // Update 3D audio listener to follow the player camera
    const Camera &audioCam = SbPlayer_Camera();
    Vector3 audioFwd = SbPlayer_Forward();
    Audio_SetListener(audioCam.position.x, audioCam.position.y, audioCam.position.z,
                      audioFwd.x, audioFwd.y, audioFwd.z,
                      audioCam.up.x, audioCam.up.y, audioCam.up.z);
    Audio_Update();

    UpdateFlashlight();
    UpdateSandboxCRT();
}

// Fixed-timestep simulation (100 Hz): advances physics and syncs level entity transforms.
static void OnFixedUpdate(float tick) {
    if (s_pauseMenuOpen) {
        return;
    }

    ActorKit_UpdateAll(tick);
    SbPlayer_ClearJump();
    PhysicsKit_Step(tick);
    s_level.SyncPhysics();
    WorldKit_Update(tick);
}

// Renders the 3D sandbox world, level geometry, and debug overlays.
static void OnRender3D(const Camera &cam) {
    const bool shadowPass = Display_IsShadowPass();

    WorldKit_Draw();
    if (s_floor) DrawKit_DrawBox(kFloorPos, QuaternionIdentity(), kFloorHalf, DARKGRAY, false);
    s_level.DrawWithCamera(Display_LightingShader(), cam);
    SbProps_Draw(0);
#if SANDBOX_ENABLE_PROP_DEV
    if (s_devMode && !shadowPass) {
        PropDevKit_Draw3D();
    }
#endif
    if (s_showHitboxes && !shadowPass) {
        SbDebug_Draw(SbPlayer_Camera().position, SbPlayer_Forward());
    }
}

static void OnRender2D() {
#if SANDBOX_ENABLE_PROP_DEV
    if (s_devMode && !s_pauseMenuOpen) {
        PropDevKit_Draw2D();

        const int pad    = 14;
        const int btnW   = 264;
        const int btnH   = 34;
        const int panelW = btnW + pad * 2;
        const int panelH = 128;
        const int panelX = GetScreenWidth() - panelW - 16;   // bottom-right
        const int panelY = GetScreenHeight() - panelH - 16;

        DrawRectangle(panelX, panelY, panelW, panelH, Color{ 10, 12, 16, 215 });
        DrawRectangleLines(panelX, panelY, panelW, panelH, Color{ 100, 130, 160, 180 });
        DrawText("DEV TOOLS [F3]", panelX + pad, panelY + 10, 15, SKYBLUE);

        Vector2 mp = GetMousePosition();
        int curY = panelY + 38;

        if (PropDevKit_IsEnabled()) {
            Rectangle saveBtn{ (float)(panelX + pad), (float)curY, (float)btnW, (float)btnH };
            bool hover = CheckCollisionPointRec(mp, saveBtn);
            DrawRectangleRec(saveBtn, hover ? ColorBrightness(MAROON, 0.25f) : MAROON);
            DrawRectangleLinesEx(saveBtn, 1.5f, hover ? WHITE : LIGHTGRAY);
            DrawText("Guardar Nivel [F10]", (int)saveBtn.x + 14, (int)saveBtn.y + 9, 17, WHITE);
            if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (PropDevKit_SaveToLevel(s_level, GetSandboxLevelPath())) {
                    ReloadScene();
                }
            }
            curY += btnH + 8;
        }

        Rectangle shaderBtn{ (float)(panelX + pad), (float)curY, (float)btnW, (float)btnH };
        bool hoverShader = CheckCollisionPointRec(mp, shaderBtn);
        Color baseCol = s_shadersEnabled ? DARKGREEN : DARKGRAY;
        DrawRectangleRec(shaderBtn, hoverShader ? ColorBrightness(baseCol, 0.25f) : baseCol);
        DrawRectangleLinesEx(shaderBtn, 1.5f, hoverShader ? WHITE : LIGHTGRAY);
        DrawText(s_shadersEnabled ? "Shaders: ON  [F6]" : "Shaders: OFF [F6]",
                 (int)shaderBtn.x + 14, (int)shaderBtn.y + 9, 17, WHITE);
        if (hoverShader && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            ToggleShadersEnabled();
        }
    }
#endif

    if (s_pauseMenuOpen) {
        int sw = GetScreenWidth();
        int sh = GetScreenHeight();
        DrawRectangle(0, 0, sw, sh, Color{ 0, 0, 0, 165 });

        const int panelW = 300;
        const int panelH = 260;
        const int panelX = (sw - panelW) / 2;
        const int panelY = (sh - panelH) / 2;
        const int pad    = 18;
        const int btnW   = panelW - pad * 2;
        const int btnH   = 40;

        DrawRectangle(panelX, panelY, panelW, panelH, Color{ 14, 16, 22, 240 });
        DrawRectangleLines(panelX, panelY, panelW, panelH, Color{ 120, 140, 170, 200 });
        DrawText("PAUSA", panelX + panelW / 2 - MeasureText("PAUSA", 22) / 2, panelY + 14, 22, WHITE);

        Vector2 mp = GetMousePosition();
        auto drawBtn = [&](int y, const char *label, Color base, bool enabled) {
            Rectangle r{ (float)(panelX + pad), (float)y, (float)btnW, (float)btnH };
            bool hover = enabled && CheckCollisionPointRec(mp, r);
            Color col = !enabled ? Color{ 40, 44, 52, 220 }
                      : hover    ? ColorBrightness(base, 0.25f) : base;
            DrawRectangleRec(r, col);
            DrawRectangleLinesEx(r, 1.5f, hover ? WHITE : GRAY);
            int tw = MeasureText(label, 18);
            DrawText(label, (int)r.x + (btnW - tw) / 2, (int)r.y + 11, 18, enabled ? WHITE : LIGHTGRAY);
            return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        };

        int y = panelY + 54;
        if (drawBtn(y, "Reanudar [ESC]", DARKGREEN, true)) {
            SetPauseMenu(false);
        }
        y += btnH + 10;
        drawBtn(y, "Volumen (Pronto)", DARKGRAY, false);
        y += btnH + 10;
        drawBtn(y, "Controles (Pronto)", DARKGRAY, false);
        y += btnH + 10;
        if (drawBtn(y, "Salir del juego", MAROON, true)) {
            OnShutdown();
            std::fflush(stdout);
            _Exit(0);
        }
    }

    if (s_showShadowAtlas) {
        int size = 280;
        Display_DrawShadowAtlasDebug(20, GetScreenHeight() - size - 30, size);
    }

}

// Cleans up scene entities, level resources, and physics world on shutdown.
static void OnShutdown() {
    double t0 = GetTime();
    auto lap = [&](const char *name) {
        double t = GetTime();
        TraceLog(LOG_INFO, "SHUTDOWN %-12s %.1f ms", name, (t - t0) * 1000.0);
        t0 = t;
    };

    Audio_StopAllLoops();
    ShutdownSandboxCRT();
    DestroyFlashlight();

#if SANDBOX_ENABLE_PROP_DEV
    PropDevKit_Shutdown();
    s_devCursorFree = false;
#endif
    s_devMode       = false;
    s_pauseMenuOpen = false;
    s_showHitboxes  = false;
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
    scene.onRender2D    = OnRender2D;
    scene.getCamera     = GetCamera;
    return &scene;
}

static SceneRegistrar s_registerSandbox("sandbox", "Sandbox", Sandbox_GetScene);
