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
#include "../tools/LightKit.h"
#include "../tools/PropKit.h"
#include <raymath.h>
#include <cmath>
#include <cstdio>

// Set to 0 (or remove the calls) when you no longer need the prop dev mode.
#define SANDBOX_ENABLE_PROP_DEV 1

static LevelLoader s_level;
static bool        s_showHitboxes    = false; // Starts disabled; toggled with V
static bool        s_devMode         = false; // Starts disabled; F3 toggles PropDevKit + jumping
static bool        s_showShadowAtlas = false; // F8: draws the shadow atlas on screen
#if SANDBOX_ENABLE_PROP_DEV
static bool        s_devCursorFree   = false;
#endif

static bool     s_flashlightOn = true;
static uint32_t s_flashlightId = 0;

static float    s_dropTimer    = 0.0f;

// Laugh chaos loop (toggled with KEY_TWO)
static bool  s_laughLoopActive   = false;
static bool  s_babyPeakTriggered = false;
static float s_laughTimer        = 0.0f;
static float s_laughChaos        = 0.0f; // 0.0 -> 1.0 over time
static const char *s_laughNames[3]   = { "risas", "risas_2", "risas_3" };
static const float s_laughVolumes[3] = { 1.40f,   0.55f,     0.55f     };

// Gravel footsteps while walking
static float s_stepTimer = 0.0f;

static Shader s_crtShader      = { 0 };
static int    s_locCrtTime     = -1;
static bool   s_crtEnabled     = true;
static bool   s_shadersEnabled = true;        // F6 or on-screen button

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
    return Settings_GetString(engineCfg, "sandbox_level", "Levels/testbed.lvl");
}

// Sets up the base sandbox physics world without extra props or demo meshes.
static void SetupEmptyPhysicsScene() {
    SbProps_Clear();
    PhysicsKit_Clear();
    PhysicsKit_Init(-9.81f);
}

// Enables or disables PropDevKit and jumping permission.
static void SetDevMode(bool enabled, const char *lvlPath) {
    s_devMode = enabled;
    SbPlayer_SetCanJump(s_devMode);

#if SANDBOX_ENABLE_PROP_DEV
    if (s_devMode) {
        s_devCursorFree = false;
        PropDevKit_Init({ .enabled = true, .savePath = lvlPath });
        InitFlashlight(); // recreate flashlight after PropDevKit_Init (which calls PropKit_Init)
    } else {
        PropDevKit_Shutdown();
        s_devCursorFree = false;
        DisableCursor();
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
    if (Input_Pressed(Act::ReloadLevel))    ReloadScene();
    if (Input_Pressed(Act::ToggleHitboxes)) SbDebug_Toggle();

    // Disabled so the G key does not toggle stray lights.
    // if (Input_Pressed(Act::ToggleLightG))   Display_ToggleLight(2);
    // if (Input_Pressed(Act::ToggleLightB))   Display_ToggleLight(3);

    if (Input_Pressed(Act::ToggleWire))     DrawKit_SetDebugWireframes(!DrawKit_GetDebugWireframes());

    // Audio demo triggers
    if (IsKeyPressed(KEY_ONE)) {
        // 1: Gravel steps near the player (lower volume)
        Vector3 p = SbPlayer_Camera().position;
        Vector3 f = SbPlayer_Forward();
        Audio_PlayAt3D("pasos", p.x + f.x * 2.0f, 0.0f, p.z + f.z * 2.0f, 0.45f, 1.0f, 0.05f);
        TraceLog(LOG_INFO, "Audio trigger [1]: pasos");
    }
    if (IsKeyPressed(KEY_TWO)) {
        s_laughLoopActive = !s_laughLoopActive;
        if (s_laughLoopActive) {
            s_laughTimer        = 0.0f;
            s_laughChaos        = 0.0f;
            s_babyPeakTriggered = false;
            // Fire the first laugh immediately right ahead of the player
            Vector3 p = SbPlayer_Camera().position;
            Vector3 f = SbPlayer_Forward();
            int idx = GetRandomValue(0, 2);
            Audio_PlayAt3D(s_laughNames[idx],
                           p.x + f.x * 5.0f, p.y, p.z + f.z * 5.0f,
                           s_laughVolumes[idx], 0.95f, 0.05f);
        }
        TraceLog(LOG_INFO, "Audio laugh loop [2]: %s", s_laughLoopActive ? "ON" : "OFF");
    }
    if (IsKeyPressed(KEY_THREE)) {
        // 3: Coyotes howling (always follows the player, no distance falloff)
        Audio_Play("coyotes", 1.0f, 1.0f, 0.5f, 0.04f);
        TraceLog(LOG_INFO, "Audio trigger [3]: coyotes");
    }
    if (IsKeyPressed(KEY_FOUR)) {
        // 4: Final trigger (always follows the player, no distance falloff)
        Audio_Play("final_perdida", 1.0f, 1.0f, 0.5f, 0.0f);
        TraceLog(LOG_INFO, "Audio trigger [4]: final_perdida");
    }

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

    // F3: toggle PropDevKit and jumping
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
    DisableCursor();

    s_showHitboxes = false;
    SetDevMode(false, lvlPath);

    InitSandboxCRT();

    // Ambient night crickets (2D loop from the start)
    Audio_SetLoop("noche", 0.45f, 1.0f, false);
    s_dropTimer = 0.0f;

    s_laughLoopActive   = false;
    s_babyPeakTriggered = false;
    s_laughTimer        = 0.0f;
    s_laughChaos        = 0.0f;
    s_stepTimer         = 0.0f;

    return true;
}

// Per-frame sandbox updates and input handling.
static void OnFrame(float dt) {
    HandleSandboxHotkeys();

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

    // Chaotic spatial laugh loop: becomes overwhelming after 5 seconds from all directions
    if (s_laughLoopActive) {
        // Reaches full chaos in ~5 seconds
        s_laughChaos += dt / 5.0f;
        if (s_laughChaos > 1.0f) {
            s_laughChaos = 1.0f;
            // Peak reached: play both baby crying tracks together once, non-spatial
            if (!s_babyPeakTriggered) {
                s_babyPeakTriggered = true;
                Audio_Play("bebe_1", 1.0f, 1.0f, 0.5f, 0.0f);
                Audio_Play("bebe_2", 1.0f, 1.0f, 0.5f, 0.0f);
                TraceLog(LOG_INFO, "Audio peak reached: bebe_1 + bebe_2");
            }
        }

        s_laughTimer += dt;
        // More chaotic: shrinks from 0.65s down to 0.08s
        float baseInterval = 0.65f - (0.57f * s_laughChaos);
        if (s_laughTimer >= baseInterval) {
            s_laughTimer = 0.0f;

            // Heavier bursts: 2 at mid chaos, 3-5 at peak chaos
            int burst = (s_laughChaos > 0.7f) ? GetRandomValue(3, 5)
                      : (s_laughChaos > 0.3f) ? 2 : 1;

            for (int i = 0; i < burst; ++i) {
                int idx = GetRandomValue(0, 2);

                // Shift the spawn center ahead of the player so running forward keeps you inside the chaos
                float forwardLead = 3.5f + 2.0f * s_laughChaos;
                float cx = audioCam.position.x + audioFwd.x * forwardLead;
                float cz = audioCam.position.z + audioFwd.z * forwardLead;

                float angle = (float)GetRandomValue(0, 360) * DEG2RAD;
                float dist  = (float)GetRandomValue(1, 6);
                float lx    = cx + cosf(angle) * dist;
                float ly    = audioCam.position.y + (float)GetRandomValue(-1, 2);
                float lz    = cz + sinf(angle) * dist;

                // Wider, more unhinged pitch variation as chaos hits 1.0
                float pitch       = 1.0f + ((float)GetRandomValue(-30, 30) / 100.0f) * s_laughChaos;
                float pitchJitter = 0.08f + 0.16f * s_laughChaos;
                Audio_PlayAt3D(s_laughNames[idx], lx, ly, lz, s_laughVolumes[idx], pitch, pitchJitter);
            }

            // At high chaos, sneak in a close non-spatial laugh so you can never fully outrun them
            if (s_laughChaos > 0.75f && GetRandomValue(0, 2) == 0) {
                int idx = GetRandomValue(0, 2);
                float pan   = (float)GetRandomValue(10, 90) / 100.0f;
                float pitch = 1.0f + ((float)GetRandomValue(-25, 25) / 100.0f);
                Audio_Play(s_laughNames[idx], s_laughVolumes[idx] * 0.75f, pitch, pan, 0.12f);
            }
        }
    }

    // Gravel footsteps while walking (WASD)
    bool isMoving = IsKeyDown(KEY_W) || IsKeyDown(KEY_A) || IsKeyDown(KEY_S) || IsKeyDown(KEY_D);
    if (isMoving) {
        s_stepTimer += dt;
        if (s_stepTimer >= 0.45f) {
            s_stepTimer = 0.0f;
            Audio_PlayAt3D("pasos", audioCam.position.x, 0.0f, audioCam.position.z, 0.45f, 1.0f, 0.08f);
        }
    } else {
        s_stepTimer = 0.45f; // ready so the next step plays immediately when walking starts
    }

    // Distant water drop every 3 seconds from a random direction (louder)
    s_dropTimer += dt;
    if (s_dropTimer >= 3.0f) {
        s_dropTimer = 0.0f;
        float angle = (float)GetRandomValue(0, 360) * DEG2RAD;
        float dist  = (float)GetRandomValue(10, 18);
        float dx    = audioCam.position.x + cosf(angle) * dist;
        float dy    = audioCam.position.y + (float)GetRandomValue(-1, 2);
        float dz    = audioCam.position.z + sinf(angle) * dist;
        Audio_PlayAt3D("gota", dx, dy, dz, 1.50f, 1.0f, 0.08f);
        TraceLog(LOG_INFO, "Audio drop [gota] at (%.1f, %.1f, %.1f)", dx, dy, dz);
    }

    UpdateFlashlight();
    UpdateSandboxCRT();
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
static void OnRender3D(const Camera &cam) {
    // This callback also runs for each shadow atlas tile: grid and debug overlays
    // must not cast shadows.
    const bool shadowPass = Display_IsShadowPass();

    WorldKit_Draw();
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
    if (s_devMode) {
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
        DrawText("DEV TOOLS  [F3] Cerrar", panelX + pad, panelY + 10, 16, SKYBLUE);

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

        // Button to toggle shaders on/off (also bound to F6)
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

    if (s_showShadowAtlas) {
        int size = 280;
        // Bottom-left, below the Profiler/GPU texts.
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
    s_devMode      = false;
    s_showHitboxes = false;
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
