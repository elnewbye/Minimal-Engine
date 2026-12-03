#include <cmath>
#include <cstdio>
#include <vector>

#include "Game.h"
#include "LoadSettings.h"
#include "Input.h"
#include "Scripting.h"
#include "Display.h"
#include "tools/WorldKit.h"
#include "tools/PhysicsKit.h"
#include "tools/DrawKit.h"
#include "tools/MeshKit.h"
#include "Profiler.h"
#include "Audio.h"
#include "hud.h"
#include "LevelLoader.h"
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

FC_ALIGNED static uint8_t s_PersistentMem[16 * 1024 * 1024];
FC_ALIGNED static uint8_t s_FrameMem[2 * 1024 * 1024];

fc::MemoryArena g_PersistentArena;
fc::MemoryArena g_FrameArena;

float delayTime;

static Camera camera;
static float  accumulator = 0.0f;
static const float TICK = 1.0f / 100.0f;

static int  s_winWidth   = 1920;
static int  s_winHeight  = 980;
static int  s_maxFps     = 144;
static bool s_fullscreen = true;
static bool s_showGrid   = true;

static LevelLoader s_sandboxLevel;
static float       s_camYaw       = 0.0f;
static float       s_camPitch     = -0.25f;

// 0: SingleBox, 1: Stepped2, 2: Architectural4, 3: SubMeshes, 4: VertexGrid, 5: MeshExact
static bool     s_toggleObj     = false;
static int      s_presetIndex   = 5;
static uint32_t s_activeMeshKit = 0;

struct PhysPropRender {
    uint32_t     bodyId;
    PhysBodyKind shapeKind;
    Vector3      halfExtents;
    Color        color;
    const char*  materialName;
    const char*  textureFile;

    PhysPropRender(
        uint32_t id,
        PhysBodyKind sk,
        Vector3 he,
        Color col,
        const char* matName = nullptr,
        const char* texFile = nullptr
    )
        : bodyId(id), shapeKind(sk), halfExtents(he), color(col), materialName(matName), textureFile(texFile) {}
};

static std::vector<PhysPropRender> s_physProps;
static uint32_t                    s_heldBodyId         = 0;
static float                       s_holdDist           = 4.0f;
static int                         s_spawnShapeMode     = 0;
static bool                        s_drawCollisionDebug = true;

// Debug visual de fuerza / impulso aplicado
static bool    s_hasForceDebug   = false;
static float   s_forceDebugTimer = 0.0f;
static Vector3 s_forceOrigin     = { 0.0f, 0.0f, 0.0f };
static Vector3 s_forceTarget     = { 0.0f, 0.0f, 0.0f };

static PhysVec3 ToPhysVec(Vector3 v) {
    return { v.x, v.y, v.z };
}

static Vector3 ToRayVec(PhysVec3 v) {
    return { v.x, v.y, v.z };
}

static Quaternion EulerDegToRayQuat(PhysVec3 deg) {
    return QuaternionFromEuler(
        deg.x * DEG2RAD,
        deg.y * DEG2RAD,
        deg.z * DEG2RAD
    );
}

static Vector3 GetCameraForward() {
    Vector3 f = {
        cosf(s_camPitch) * sinf(s_camYaw),
        sinf(s_camPitch),
        cosf(s_camPitch) * cosf(s_camYaw)
    };
    return Vector3Normalize(f);
}

static const char* GetShapeModeName(int mode) {
    switch (mode) {
        case 0:  return "CAJA";
        case 1:  return "CILINDRO";
        case 2:  return "ESFERA";
        case 3:  return "CAPSULA";
        default: return "CAJA";
    }
}

static MeshCollisionPreset GetCurrentPreset() {
    switch (s_presetIndex) {
        case 0:  return MeshCollisionPreset::SingleBox;
        case 1:  return MeshCollisionPreset::Stepped2;
        case 2:  return MeshCollisionPreset::Architectural4;
        case 3:  return MeshCollisionPreset::SubMeshes;
        case 4:  return MeshCollisionPreset::VertexGrid;
        case 5:
        default: return MeshCollisionPreset::MeshExact;
    }
}

static const char* GetPresetName(MeshCollisionPreset preset) {
    switch (preset) {
        case MeshCollisionPreset::SingleBox:        return "SingleBox";
        case MeshCollisionPreset::Stepped2:         return "Stepped2";
        case MeshCollisionPreset::Architectural4: return "Architectural4";
        case MeshCollisionPreset::SubMeshes:      return "SubMeshes";
        case MeshCollisionPreset::VertexGrid:     return "VertexGrid";
        case MeshCollisionPreset::MeshExact:
        default:                                    return "MeshExact";
    }
}

static DrawDebugShapeKind ToDebugShapeKind(PhysBodyKind kind) {
    switch (kind) {
        case PhysBodyKind::Sphere:   return DrawDebugShapeKind::Sphere;
        case PhysBodyKind::Cylinder: return DrawDebugShapeKind::Cylinder;
        case PhysBodyKind::Capsule:  return DrawDebugShapeKind::Capsule;
        case PhysBodyKind::Box:
        case PhysBodyKind::Mesh:
        default:                     return DrawDebugShapeKind::Box;
    }
}

static void DrawBodyCenterOfMassAndAxes(uint32_t bodyId, bool isHeld) {
    PhysVec3 rawPos{};
    PhysVec3 rawRot{};
    if (!PhysicsKit_GetTransform(bodyId, rawPos, rawRot)) return;

    Vector3 center = ToRayVec(rawPos);
    Quaternion rot = EulerDegToRayQuat(rawRot);

    Color comColor = isHeld ? YELLOW : RED;
    DrawSphereWires(center, 0.12f, 8, 8, comColor);

    float axisLen = 0.45f;
    Vector3 xAxis = Vector3Add(center, Vector3Scale(Vector3RotateByQuaternion({ 1.0f, 0.0f, 0.0f }, rot), axisLen));
    Vector3 yAxis = Vector3Add(center, Vector3Scale(Vector3RotateByQuaternion({ 0.0f, 1.0f, 0.0f }, rot), axisLen));
    Vector3 zAxis = Vector3Add(center, Vector3Scale(Vector3RotateByQuaternion({ 0.0f, 0.0f, 1.0f }, rot), axisLen));

    DrawLine3D(center, xAxis, RED);
    DrawLine3D(center, yAxis, GREEN);
    DrawLine3D(center, zAxis, BLUE);
}

static void DrawForceDebugIndicator() {
    if (!s_drawCollisionDebug) return;

    if (s_heldBodyId != 0) {
        PhysVec3 rawPos{};
        PhysVec3 rawRot{};
        if (PhysicsKit_GetTransform(s_heldBodyId, rawPos, rawRot)) {
            Vector3 bodyPos = ToRayVec(rawPos);
            Vector3 fwd = GetCameraForward();
            Vector3 targetPos = Vector3Add(camera.position, Vector3Scale(fwd, s_holdDist));

            DrawLine3D(bodyPos, targetPos, SKYBLUE);
            DrawSphereWires(targetPos, 0.14f, 8, 8, SKYBLUE);
        }
    }

    if (s_hasForceDebug && s_forceDebugTimer > 0.0f) {
        DrawLine3D(s_forceOrigin, s_forceTarget, MAGENTA);
        DrawSphereWires(s_forceOrigin, 0.15f, 8, 8, MAGENTA);
        DrawSphereWires(s_forceTarget, 0.10f, 8, 8, PINK);
    }
}

static void DrawBodyDebugShape(uint32_t bodyId, Color color, bool isHeld) {
    if (bodyId == 0) return;

    PhysVec3 rawPos{};
    PhysVec3 rawRot{};
    PhysBodyDesc desc{};
    if (!PhysicsKit_GetTransform(bodyId, rawPos, rawRot)) return;
    if (!PhysicsKit_GetBodyDesc(bodyId, desc)) return;

    DrawKit_DrawDebugShape(
        ToDebugShapeKind(desc.kind),
        ToRayVec(rawPos),
        EulerDegToRayQuat(rawRot),
        { desc.size.x, desc.size.y, desc.size.z },
        desc.radius,
        desc.height,
        color
    );

    DrawBodyCenterOfMassAndAxes(bodyId, isHeld);
}

static void DrawCollisionDebugHitboxes() {
    if (!s_drawCollisionDebug) return;

    MeshKit_DrawDebug();

    for (const auto& prop : s_physProps) {
        bool isHeld = (prop.bodyId == s_heldBodyId);
        DrawBodyDebugShape(prop.bodyId, isHeld ? YELLOW : ORANGE, isHeld);
    }

    DrawForceDebugIndicator();
}

static void SpawnDemoMeshAssembly(bool useAltModel) {
    MeshKit_Clear();
    s_activeMeshKit = 0;

    MeshCollisionPreset preset = GetCurrentPreset();
    MeshKitDesc desc{};
    desc.name         = useAltModel ? "kit_mesh_aaa"    : "kit_mesh_church";
    desc.modelPath    = useAltModel ? "bldings/aaa.obj" : "bldings/church.obj";
    desc.material     = "perro";
    desc.pos          = { 0.0f, 0.0f, -8.0f };
    desc.rotDeg       = { 0.0f, 0.0f, 0.0f };
    desc.scale        = { 1.0f, 1.0f, 1.0f };
    desc.staticBody   = true;
    desc.gridCellsX   = 6;
    desc.gridCellsZ   = 6;
    desc.preset       = preset;
    desc.primaryColor = useAltModel ? YELLOW  : LIME;
    desc.accentColor  = useAltModel ? SKYBLUE : GOLD;

    s_activeMeshKit = MeshKit_Spawn(desc);
    TraceLog(LOG_INFO, "[MeshKit] Modelo: %s | Preset: %s", desc.modelPath, GetPresetName(preset));
}

static bool IsKnownPropBody(uint32_t bodyId) {
    if (bodyId == 0) return false;
    for (const auto& prop : s_physProps) {
        if (prop.bodyId == bodyId) return true;
    }
    return false;
}

static uint32_t SpawnDynamicProp(
    PhysBodyKind shapeKind,
    Vector3 pos,
    Vector3 halfExtents,
    float mass,
    Color color,
    const char* materialName = nullptr,
    const char* textureFile = nullptr
) {
    PhysBodyDesc desc{};
    desc.name        = "dynamic_prop";
    desc.kind        = shapeKind;
    desc.motion      = PhysMotionType::Dynamic;
    desc.pos         = ToPhysVec(pos);
    desc.rotDeg      = { 15.0f, 25.0f, 10.0f };
    desc.vel         = { 0.0f, 0.0f, 0.0f };
    desc.mass        = mass;
    desc.friction    = 0.6f;
    desc.restitution = 0.15f;

    switch (shapeKind) {
        case PhysBodyKind::Box:
            desc.size = { halfExtents.x * 2.0f, halfExtents.y * 2.0f, halfExtents.z * 2.0f };
            break;
        case PhysBodyKind::Sphere:
            desc.radius = halfExtents.x;
            break;
        case PhysBodyKind::Cylinder:
        case PhysBodyKind::Capsule:
        default:
            desc.radius = halfExtents.x;
            desc.height = halfExtents.y * 2.0f;
            break;
    }

    uint32_t bodyId = PhysicsKit_CreateBody(desc);
    if (bodyId != 0) {
        s_physProps.emplace_back(bodyId, shapeKind, halfExtents, color, materialName, textureFile);
    }
    return bodyId;
}

static void SpawnSelectedShapeAt(Vector3 pos) {
    switch (s_spawnShapeMode) {
        case 0:
            SpawnDynamicProp(PhysBodyKind::Box,      pos, { 0.75f, 0.75f, 0.75f }, 3.0f, WHITE, "perro", nullptr);
            break;
        case 1:
            SpawnDynamicProp(PhysBodyKind::Cylinder, pos, { 0.60f, 0.90f, 0.0f  }, 3.5f, WHITE, "perro", nullptr);
            break;
        case 2:
            SpawnDynamicProp(PhysBodyKind::Sphere,   pos, { 0.75f, 0.0f,  0.0f  }, 2.5f, WHITE, "perro", nullptr);
            break;
        case 3:
            SpawnDynamicProp(PhysBodyKind::Capsule,  pos, { 0.50f, 0.75f, 0.0f  }, 3.0f, WHITE, nullptr, "Textures/a.png");
            break;
        default:
            SpawnDynamicProp(PhysBodyKind::Box,      pos, { 0.75f, 0.75f, 0.75f }, 3.0f, WHITE, "perro", nullptr);
            break;
    }
}

static void SetupDefaultMaterials() {
    DrawKit_SetMaterial("perro",     "Textures/a.png", WHITE, 1.0f);
    DrawKit_SetMaterial("gato_boom", "Textures/a.png", WHITE, 1.0f);
}

static void SetupTestPhysicsScene() {
    s_heldBodyId = 0;
    s_hasForceDebug = false;
    s_forceDebugTimer = 0.0f;
    s_physProps.clear();
    MeshKit_Clear();
    PhysicsKit_Clear();
    PhysicsKit_Init(-9.81f);

    WorldKit_AddFloor("kit_ground", 0.0f, 0.0f, 0.0f, 120.0f, 120.0f, 1.0f, 0x4A5568FF);

    for (int i = 0; i < 3; ++i) {
        SpawnDynamicProp(
            PhysBodyKind::Box,
            { -4.0f + i * 2.2f, 1.2f, 7.0f },
            { 0.75f, 0.75f, 0.75f },
            3.0f,
            WHITE,
            "perro",
            nullptr
        );
    }

    for (int i = 0; i < 3; ++i) {
        SpawnDynamicProp(
            PhysBodyKind::Cylinder,
            { -4.0f + i * 2.2f, 2.2f + i * 0.6f, 4.5f },
            { 0.60f, 0.90f, 0.0f },
            3.5f,
            WHITE,
            "perro",
            nullptr
        );
    }

    for (int i = 0; i < 3; ++i) {
        SpawnDynamicProp(
            PhysBodyKind::Sphere,
            { 2.5f + i * 2.2f, 1.5f + i * 0.5f, 7.0f },
            { 0.75f, 0.0f, 0.0f },
            2.5f,
            WHITE,
            "perro",
            nullptr
        );
    }

    for (int i = 0; i < 3; ++i) {
        SpawnDynamicProp(
            PhysBodyKind::Capsule,
            { 2.5f + i * 2.2f, 2.0f + i * 0.5f, 4.5f },
            { 0.50f, 0.75f, 0.0f },
            3.0f,
            WHITE,
            nullptr,
            "Textures/a.png"
        );
    }
}

static void UpdateGravityGunInput(Vector3 camPos, Vector3 forward) {
    if (IsKeyPressed(KEY_R)) {
        s_spawnShapeMode = (s_spawnShapeMode + 1) % 4;
        TraceLog(LOG_INFO, "[PhysicsTest] Forma de spawn: %s", GetShapeModeName(s_spawnShapeMode));
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        s_heldBodyId = 0;
    }

    if (IsKeyPressed(KEY_F)) {
        Vector3 spawnPos = Vector3Add(camPos, Vector3Scale(forward, 4.0f));
        SpawnSelectedShapeAt(spawnPos);
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (s_heldBodyId != 0 && IsKnownPropBody(s_heldBodyId)) {
            uint32_t toLaunch = s_heldBodyId;
            s_heldBodyId = 0;

            PhysVec3 rawPos{};
            PhysVec3 rawRot{};
            Vector3 origin = Vector3Add(camPos, Vector3Scale(forward, s_holdDist));
            if (PhysicsKit_GetTransform(toLaunch, rawPos, rawRot)) {
                origin = ToRayVec(rawPos);
            }

            const float launchImpulse = 48.0f;
            Vector3 impulseVec = Vector3Scale(forward, launchImpulse);
            PhysicsKit_ApplyImpulse(toLaunch, ToPhysVec(impulseVec));

            s_hasForceDebug = true;
            s_forceDebugTimer = 1.2f;
            s_forceOrigin = origin;
            s_forceTarget = Vector3Add(origin, Vector3Scale(forward, 3.0f));
        } else {
            s_heldBodyId = 0;
            PhysRaycastHit hit = PhysicsKit_Raycast(
                ToPhysVec(camPos),
                ToPhysVec(forward),
                16.0f
            );
            if (hit.hit && IsKnownPropBody(hit.bodyId)) {
                s_heldBodyId = hit.bodyId;
                s_holdDist = Clamp(hit.distance, 2.2f, 8.0f);

                s_hasForceDebug = true;
                s_forceDebugTimer = 0.8f;
                s_forceOrigin = camPos;
                s_forceTarget = ToRayVec(hit.point);
            }
        }
    }
}

static void StepHeldBodyPhysics(Vector3 camPos, Vector3 forward) {
    if (s_heldBodyId == 0 || !IsKnownPropBody(s_heldBodyId)) {
        s_heldBodyId = 0;
        return;
    }

    PhysVec3 rawPos{};
    PhysVec3 rawRot{};
    if (!PhysicsKit_GetTransform(s_heldBodyId, rawPos, rawRot)) {
        s_heldBodyId = 0;
        return;
    }

    Vector3 curPos = ToRayVec(rawPos);
    Vector3 targetPos = Vector3Add(camPos, Vector3Scale(forward, s_holdDist));

    const float stiffness = 12.0f;
    Vector3 desiredVel = Vector3Scale(Vector3Subtract(targetPos, curPos), stiffness);
    PhysicsKit_SetLinearVelocity(s_heldBodyId, ToPhysVec(desiredVel));
}

static void DrawSinglePropOriented(const PhysPropRender& prop, Vector3 pos, Quaternion rot, bool isHeld) {
    Vector3 he = prop.halfExtents;

    if (prop.materialName && prop.materialName[0] != '\0') {
        switch (prop.shapeKind) {
            case PhysBodyKind::Box:
                DrawKit_DrawBoxMat(pos, rot, he, prop.materialName, isHeld);
                return;
            case PhysBodyKind::Cylinder:
                DrawKit_DrawCylinderMat(pos, rot, he.x, he.y, prop.materialName, isHeld);
                return;
            case PhysBodyKind::Sphere:
                DrawKit_DrawSphereMat(pos, rot, he.x, prop.materialName, isHeld);
                return;
            case PhysBodyKind::Capsule:
                DrawKit_DrawCapsuleMat(pos, rot, he.x, he.y, prop.materialName, isHeld);
                return;
            default:
                DrawKit_DrawBoxMat(pos, rot, { 0.5f, 0.5f, 0.5f }, prop.materialName, isHeld);
                return;
        }
    }

    if (prop.textureFile && prop.textureFile[0] != '\0') {
        switch (prop.shapeKind) {
            case PhysBodyKind::Box:
                DrawKit_DrawBoxFile(pos, rot, he, prop.textureFile, prop.color, isHeld);
                return;
            case PhysBodyKind::Cylinder:
                DrawKit_DrawCylinderFile(pos, rot, he.x, he.y, prop.textureFile, prop.color, isHeld);
                return;
            case PhysBodyKind::Sphere:
                DrawKit_DrawSphereFile(pos, rot, he.x, prop.textureFile, prop.color, isHeld);
                return;
            case PhysBodyKind::Capsule:
                DrawKit_DrawCapsuleFile(pos, rot, he.x, he.y, prop.textureFile, prop.color, isHeld);
                return;
            default:
                DrawKit_DrawBoxFile(pos, rot, { 0.5f, 0.5f, 0.5f }, prop.textureFile, prop.color, isHeld);
                return;
        }
    }

    switch (prop.shapeKind) {
        case PhysBodyKind::Box:
            DrawKit_DrawBox(pos, rot, he, prop.color, isHeld);
            break;
        case PhysBodyKind::Cylinder:
            DrawKit_DrawCylinder(pos, rot, he.x, he.y, prop.color, isHeld);
            break;
        case PhysBodyKind::Sphere:
            DrawKit_DrawSphere(pos, rot, he.x, prop.color, isHeld);
            break;
        case PhysBodyKind::Capsule:
            DrawKit_DrawCapsule(pos, rot, he.x, he.y, prop.color, isHeld);
            break;
        default:
            DrawKit_DrawBox(pos, rot, { 0.5f, 0.5f, 0.5f }, prop.color, isHeld);
            break;
    }
}

static void DrawPhysicsProps() {
    for (const auto& prop : s_physProps) {
        if (prop.bodyId == 0) continue;
        PhysVec3 rawPos{};
        PhysVec3 rawRot{};
        if (!PhysicsKit_GetTransform(prop.bodyId, rawPos, rawRot)) continue;

        Vector3 pos = ToRayVec(rawPos);
        Quaternion rot = EulerDegToRayQuat(rawRot);
        bool isHeld = (prop.bodyId == s_heldBodyId);
        DrawSinglePropOriented(prop, pos, rot, isHeld);
    }
}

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

static void SandboxCamera_Init(Camera *cam) {
    cam->position   = { 0.0f, 6.0f, 18.0f };
    cam->target     = { 0.0f, 2.0f, 0.0f };
    cam->up         = { 0.0f, 1.0f, 0.0f };
    cam->fovy       = 70.0f;
    cam->projection = CAMERA_PERSPECTIVE;
}

static void SandboxCamera_Update(Camera *cam, float dt) {
    if (IsKeyPressed(KEY_TAB)) {
        if (IsCursorHidden()) EnableCursor();
        else DisableCursor();
    }

    if (IsCursorHidden()) {
        Vector2 md = GetMouseDelta();
        s_camYaw   -= md.x * 0.0022f;
        s_camPitch -= md.y * 0.0022f;
        s_camPitch  = Clamp(s_camPitch, -1.50f, 1.50f);
    }

    Vector3 forward = {
        cosf(s_camPitch) * sinf(s_camYaw),
        sinf(s_camPitch),
        cosf(s_camPitch) * cosf(s_camYaw)
    };
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, { 0.0f, 1.0f, 0.0f }));

    float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 35.0f : 12.0f;
    if (IsKeyDown(KEY_W)) cam->position = Vector3Add(cam->position, Vector3Scale(forward,  speed * dt));
    if (IsKeyDown(KEY_S)) cam->position = Vector3Add(cam->position, Vector3Scale(forward, -speed * dt));
    if (IsKeyDown(KEY_D)) cam->position = Vector3Add(cam->position, Vector3Scale(right,    speed * dt));
    if (IsKeyDown(KEY_A)) cam->position = Vector3Add(cam->position, Vector3Scale(right,   -speed * dt));
    if (IsKeyDown(KEY_E)) cam->position.y += speed * dt;
    if (IsKeyDown(KEY_Q)) cam->position.y -= speed * dt;

    cam->target = Vector3Add(cam->position, forward);
}

static void TestAudioHotkeys(Vector3 pos) {
    if (IsKeyPressed(KEY_ONE)) {
        Audio_PlayAt3D("src/resources/Sounds/laserSmall_000.ogg", pos.x, pos.y, pos.z, 1.0f, 1.0f);
    }
    if (IsKeyPressed(KEY_TWO)) {
        Audio_PlayAt3D("src/resources/Sounds/explosionCrunch_000.ogg", pos.x, pos.y, pos.z, 1.0f, 1.0f);
    }
    if (IsKeyPressed(KEY_THREE)) {
        Audio_PlayAt3D("src/resources/Sounds/thrusterFire_004.ogg", pos.x, pos.y, pos.z, 1.0f, 1.0f);
    }
}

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
    const char *sbxScript   = Settings_GetString(engineCfg, "sandbox_script", "scripts/testbed.lua");
    const char *lvlPath     = Settings_GetString(engineCfg, "sandbox_level",  "Levels/testbed.lvl");

    unsigned int flags = 0;
    if (msaa4x)       flags |= FLAG_MSAA_4X_HINT;
    if (s_fullscreen) flags |= FLAG_FULLSCREEN_MODE;
    if (flags != 0)   SetConfigFlags(flags);

    int initW = (s_winWidth  > 0) ? s_winWidth  : 1920;
    int initH = (s_winHeight > 0) ? s_winHeight : 1080;
    InitWindow(initW, initH, winTitle);

    if (s_fullscreen && (s_winWidth <= 0 || s_winHeight <= 0)) {
        int mon = GetCurrentMonitor();
        SetWindowSize(GetMonitorWidth(mon), GetMonitorHeight(mon));
    }

    SetTargetFPS(s_maxFps);

    Audio_Init(audioCfg);
    Display_Init(dispCfg);
    DrawKit_Init(Display_LightingShader());
    SetupDefaultMaterials();
    PhysicsKit_Init(-9.81f);
    MeshKit_Init();
    Hud_Init(hudCfg);

    s_sandboxLevel.Load(lvlPath);

    Script_Init(sbxScript);

    if (!s_sandboxLevel.worldSettings.generatorScript.empty()) {
        // TODO: ejecutar generatorScript y reconstruir chunks GPU:
        // Script_RunFile(s_sandboxLevel.worldSettings.generatorScript.c_str());
        // Script_CallGenerate(s_sandboxLevel.worldSettings.seed);
        // s_sandboxLevel.BuildBatchedChunks();
    }

    WorldKit_Clear();
    SetupTestPhysicsScene();
    SpawnDemoMeshAssembly(s_toggleObj);

    Display_SetRender3DCallback([](const Camera &) {
        DrawKit_BeginFrame(Display_LightingShader());
        if (s_showGrid) {
            DrawKit_DrawGrid(20, 1.0f);
        }
        WorldKit_Draw();
        s_sandboxLevel.Draw(Display_LightingShader());
        DrawPhysicsProps();
        DrawCollisionDebugHitboxes();
        DrawKit_EndFrame();
    });

    SandboxCamera_Init(&camera);
    DisableCursor();
    return true;
}

void Game_Shutdown() {
    s_heldBodyId = 0;
    s_physProps.clear();
    MeshKit_Shutdown();

    WorldKit_Clear();
    PhysicsKit_Shutdown();

    s_sandboxLevel.Unload();
    Script_Shutdown();
    Hud_Shutdown();
    DrawKit_Shutdown();
    Display_Shutdown();
    Audio_Shutdown();
    CloseWindow();
}

static void HandleHotkeys(float delta) {
    if (IsKeyPressed(KEY_F3))  Profiler_Toggle();
    if (IsKeyPressed(KEY_F11)) ApplyFullscreenState(!IsWindowFullscreen());
    Script_Poll(delta, IsKeyPressed(KEY_F9));

    if (IsKeyPressed(KEY_F5)) {
        SettingsTable engineCfg = Settings_Load("Configs/engine.cfg");
        const char *lvlPath = Settings_GetString(engineCfg, "sandbox_level", "Levels/testbed.lvl");
        s_sandboxLevel.Unload();
        s_sandboxLevel.Load(lvlPath);
        SetupDefaultMaterials();
        WorldKit_Clear();
        SetupTestPhysicsScene();
        SpawnDemoMeshAssembly(s_toggleObj);
    }

 if (IsKeyPressed(KEY_M)) {
        s_toggleObj = !s_toggleObj;
        if (s_toggleObj && s_presetIndex == 5) {
            s_presetIndex = 4; // Evita MeshExact en aaa.obj si revienta raylib
        }
        SpawnDemoMeshAssembly(s_toggleObj);
    }

    if (IsKeyPressed(KEY_C)) {
        s_presetIndex = (s_presetIndex + 1) % 6;
        SpawnDemoMeshAssembly(s_toggleObj);
    }

    if (IsKeyPressed(KEY_V)) {
        s_drawCollisionDebug = !s_drawCollisionDebug;
    }

    if (IsKeyPressed(KEY_G)) Display_ToggleLight(2);
    if (IsKeyPressed(KEY_B)) Display_ToggleLight(3);

    if (IsKeyPressed(KEY_Z)) {
        DrawKit_SetDebugWireframes(!DrawKit_GetDebugWireframes());
    }

    if (IsKeyPressed(KEY_X)) {
        s_showGrid = !s_showGrid;
    }
}

void Game_Frame() {
    g_FrameArena.Reset();

    delayTime = (float)GetTime();
    float delta = fminf(GetFrameTime(), 0.25f);
    accumulator += delta;

    if (s_hasForceDebug) {
        s_forceDebugTimer -= delta;
        if (s_forceDebugTimer <= 0.0f) {
            s_hasForceDebug = false;
            s_forceDebugTimer = 0.0f;
        }
    }

    Audio_Update();
    HandleHotkeys(delta);
    Input_Update();

    SandboxCamera_Update(&camera, delta);
    TestAudioHotkeys(camera.position);

    Vector3 camForward = GetCameraForward();
    UpdateGravityGunInput(camera.position, camForward);

    Profiler_Begin(PROF_SCRIPT);
    Script_OnUpdate(delta);
    Profiler_End(PROF_SCRIPT);

    Profiler_Begin(PROF_PHYSICS);
    int steps = 0;
    while (accumulator >= TICK && steps < 2) {
        StepHeldBodyPhysics(camera.position, camForward);
        PhysicsKit_Step(TICK);
        WorldKit_Update(TICK);
        MeshKit_Update(TICK);
        accumulator -= TICK;
        steps++;
    }
    if (accumulator > TICK) accumulator = 0.0f;
    Profiler_End(PROF_PHYSICS);

    Display_Frame(camera, s_maxFps);
}
