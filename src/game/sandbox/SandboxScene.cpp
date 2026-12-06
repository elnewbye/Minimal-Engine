#include "SandboxScene.h"
#include "SandboxCommon.h"
#include "SandboxPlayer.h"
#include "SandboxProps.h"
#include "SandboxGravityGun.h"
#include "SandboxDebug.h"
#include "SandboxMeshDemo.h"

#include "LoadSettings.h"
#include "Input.h"
#include "Display.h"
#include "Audio.h"
#include "LevelLoader.h"
#include "../tools/InputKit.h"
#include "../tools/WorldKit.h"
#include "../tools/PhysicsKit.h"
#include "../tools/MeshKit.h"
#include "../tools/ActorKit.h"
#include "../tools/DrawKit.h"

void SbBots_Clear();
void SbBots_SpawnWave(int count);
void SbBots_FixedStep(float dt, Vector3 playerPos);
void SbBots_Draw();

static LevelLoader s_level;
static bool        s_showGrid = true;

// ---------------------------------------------------------------------------
// Armado del mundo de prueba
// ---------------------------------------------------------------------------
static void SetupTestPhysicsScene() {
    SbGun_Reset();
    SbBots_Clear();
    SbProps_Clear();
    MeshKit_Clear();
    PhysicsKit_Clear();
    PhysicsKit_Init(-9.81f);

    WorldKit_AddFloor("kit_ground", 0.0f, 0.0f, 0.0f, 1200.0f, 1200.0f, 1.0f, 0x4A5568FF);

    SbProps_SpawnTestSet();
    SbBots_SpawnWave(5);
}

// F5: recarga nivel y reconstruye el mundo.
// NOTA: SetupTestPhysicsScene() hace PhysicsKit_Clear(), asi que los cuerpos que creo
// s_level.Load() se borran (el nivel se ve pero no colisiona). Ver SandboxScene::OnStart.
static void ReloadScene() {
    SettingsTable engineCfg = Settings_Load("Configs/engine.cfg");
    const char *lvlPath = Settings_GetString(engineCfg, "sandbox_level", "Levels/testbed.lvl");
    s_level.Unload();
    s_level.Load(lvlPath);
    SbProps_SetupMaterials();
    WorldKit_Clear();
    SetupTestPhysicsScene();
    SbMesh_Spawn();
    SbPlayer_Spawn();
}

// ---------------------------------------------------------------------------
// Atajos de desarrollo propios del sandbox
// ---------------------------------------------------------------------------
static void HandleSandboxHotkeys() {
    if (Input_Pressed(Act::ReloadLevel))    ReloadScene();
    if (Input_Pressed(Act::ToggleModel))    SbMesh_ToggleModel();
    if (Input_Pressed(Act::CyclePreset))    SbMesh_CyclePreset();
    if (Input_Pressed(Act::ToggleHitboxes)) SbDebug_Toggle();

    if (Input_Pressed(Act::ToggleLightG))   Display_ToggleLight(2);
    if (Input_Pressed(Act::ToggleLightB))   Display_ToggleLight(3);

    if (Input_Pressed(Act::ToggleWire))     DrawKit_SetDebugWireframes(!DrawKit_GetDebugWireframes());
    if (Input_Pressed(Act::ToggleGrid))     s_showGrid = !s_showGrid;
}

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

// ---------------------------------------------------------------------------
// Ciclo de vida (llamado por Game.cpp)
// ---------------------------------------------------------------------------
static bool OnLoad() {
    SbProps_SetupMaterials();
    PhysicsKit_Init(-9.81f);
    MeshKit_Init();

    SettingsTable engineCfg = Settings_Load("Configs/engine.cfg");
    const char *lvlPath = Settings_GetString(engineCfg, "sandbox_level", "Levels/testbed.lvl");
    s_level.Load(lvlPath);
    PhysicsKit_OptimizeBroadPhase();
    return true;
}

static bool OnStart() {
    if (!s_level.worldSettings.generatorScript.empty()) {
        // TODO: execute generatorScript and rebuild GPU chunks:
        // Script_RunFile(s_level.worldSettings.generatorScript.c_str());
        // Script_CallGenerate(s_level.worldSettings.seed);
        // s_level.BuildBatchedChunks();
    }

    WorldKit_Clear();
    SetupTestPhysicsScene();
    SbMesh_Spawn();
    SbPlayer_Spawn();

    SbPlayer_InitCamera();
    SbPlayer_Update();
    DisableCursor();
    return true;
}

static void OnFrame(float dt) {
    SbGun_Tick(dt);
    HandleSandboxHotkeys();

    SbPlayer_Update();
    TestAudioHotkeys(SbPlayer_Camera().position);

    SbGun_Update(SbPlayer_Camera().position, SbPlayer_Forward());
}

// Paso fijo (100 Hz): el orden importa.
static void OnFixedUpdate(float tick) {
    SbGun_FixedStep(SbPlayer_Camera().position, SbPlayer_Forward());

    PhysVec3 pPos{}, pRot{};
    Vector3 playerPos = SbPlayer_Camera().position;
    if (SbPlayer_BodyId() != 0 && PhysicsKit_GetTransform(SbPlayer_BodyId(), pPos, pRot)) {
        playerPos = SbToRay(pPos);
    }
    SbBots_FixedStep(tick, playerPos);

    ActorKit_UpdateAll(tick);
    SbPlayer_ClearJump();      // el salto encolado ya fue consumido por ActorKit
    PhysicsKit_Step(tick);
    WorldKit_Update(tick);
    MeshKit_Update(tick);
}

static void OnRender3D() {
    if (s_showGrid) {
        DrawKit_DrawGrid(20, 1.0f);
    }
    WorldKit_Draw();
    s_level.DrawWithCamera(Display_LightingShader(), SbPlayer_Camera());
    SbProps_Draw(SbGun_Held());
    SbBots_Draw();
    SbDebug_Draw(SbPlayer_Camera().position, SbPlayer_Forward());
}

static void OnShutdown() {
    double t0 = GetTime();
    auto lap = [&](const char *name) {
        double t = GetTime();
        TraceLog(LOG_INFO, "SHUTDOWN %-12s %.1f ms", name, (t - t0) * 1000.0);
        t0 = t;
    };

    SbGun_Reset();
    SbBots_Clear();
    SbPlayer_Reset();
    SbProps_Clear();
    ActorKit_Clear();        lap("ActorKit");
    MeshKit_Shutdown();      lap("MeshKit");
    WorldKit_Clear();        lap("WorldKit");

    // Descargar el nivel ANTES que la fisica: Unload() destruye sus cuerpos.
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
    scene.getCamera     = GetCamera;
    return &scene;
}
