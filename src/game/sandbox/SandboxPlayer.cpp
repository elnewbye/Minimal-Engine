#include "SandboxPlayer.h"
#include "SandboxCommon.h"
#include "Input.h"
#include "../tools/InputKit.h"
#include "../tools/ActorKit.h"
#include <cmath>

static Camera   s_camera;
static float    s_camYaw       = 0.0f;
static float    s_camPitch     = -0.15f;
static uint32_t s_playerId     = 0;
static uint32_t s_playerBodyId = 0;
static bool     s_jumpQueued   = false;

const Camera &SbPlayer_Camera()  { return s_camera; }
uint32_t      SbPlayer_BodyId()  { return s_playerBodyId; }

Vector3 SbPlayer_Forward() {
    Vector3 f = {
        cosf(s_camPitch) * sinf(s_camYaw),
        sinf(s_camPitch),
        -cosf(s_camPitch) * cosf(s_camYaw)
    };
    return Vector3Normalize(f);
}

bool SbPlayer_IsInFrontAndNear(Vector3 p, float maxDist) {
    Vector3 d = Vector3Subtract(p, s_camera.position);
    float distSq = d.x * d.x + d.y * d.y + d.z * d.z;
    if (distSq > maxDist * maxDist) return false;
    return Vector3DotProduct(d, SbPlayer_Forward()) > -2.0f;
}

void SbPlayer_InitCamera() {
    s_camera.position   = { 0.0f, 2.2f, 16.0f };
    s_camera.target     = { 0.0f, 2.2f, 0.0f };
    s_camera.up         = { 0.0f, 1.0f, 0.0f };
    s_camera.fovy       = 70.0f;
    s_camera.projection = CAMERA_PERSPECTIVE;
}

// Cuerpo fisico capsula ("pastilla") para el jugador + registro en ActorKit.
void SbPlayer_Spawn() {
    ActorKit_Clear();
    s_playerId = 0;
    s_playerBodyId = 0;
    s_jumpQueued = false;

    const float radius = 0.45f;
    const float height = 1.80f;
    const Vector3 spawnPos = { 0.0f, 1.5f, 16.0f };

    PhysBodyDesc pBody{};
    pBody.name        = "player_capsule";
    pBody.kind        = PhysBodyKind::Capsule;
    pBody.motion      = PhysMotionType::Dynamic;
    pBody.pos         = SbToPhys(spawnPos);
    pBody.rotDeg      = { 0.0f, 0.0f, 0.0f };
    pBody.radius      = radius;
    pBody.height      = height;
    pBody.mass        = 75.0f;
    pBody.friction    = 0.2f;
    pBody.restitution = 0.0f;

    s_playerBodyId = PhysicsKit_CreateBody(pBody);

    ActorDesc pDesc{};
    pDesc.name       = "player";
    pDesc.kind       = ActorKind::Player;
    pDesc.pos        = { spawnPos.x, spawnPos.y, spawnPos.z };
    pDesc.yaw        = s_camYaw;
    pDesc.pitch      = s_camPitch;
    pDesc.moveSpeed  = 9.0f;
    pDesc.boostMult  = 1.75f;
    pDesc.turnSpeed  = 2.6f;
    pDesc.jumpSpeed  = 7.5f;
    pDesc.drawSize   = { radius * 2.0f, height, radius * 2.0f };
    pDesc.physBodyId = s_playerBodyId;
    pDesc.color      = 0x60A5FAFF;

    s_playerId = ActorKit_Spawn(pDesc);
}

void SbPlayer_Update() {
    if (Input_Pressed(Act::ToggleCursor)) {
        if (IsCursorHidden()) EnableCursor();
        else DisableCursor();
    }

    // Mouse (solo con el cursor capturado) + stick derecho / flechas.
    // look.x: derecha (+) -> gira a la derecha; look.y: abajo (+) -> mira abajo.
    Vector2 look = InputKit_Look(fminf(GetFrameTime(), 0.1f), IsCursorHidden());
    s_camYaw   += look.x;
    s_camPitch -= look.y;
    s_camPitch  = Clamp(s_camPitch, -1.45f, 1.45f);

    if (Input_Pressed(Act::Jump)) {
        s_jumpQueued = true;
    }

    ActorInput actIn{};
    actIn.moveForward = Input_Axis(Act::MoveForward);
    actIn.moveRight   = Input_Axis(Act::MoveRight);
    actIn.boost       = Input_Down(Act::Boost);
    actIn.jump        = s_jumpQueued;

    if (s_playerId != 0) {
        if (auto *mutPlayer = const_cast<ActorState *>(ActorKit_FindById(s_playerId))) {
            mutPlayer->yaw   = s_camYaw;
            mutPlayer->pitch = s_camPitch;
        }
        ActorKit_SetInput(s_playerId, actIn);
    }

    Vector3 eyePos = s_camera.position;
    if (s_playerBodyId != 0) {
        PhysVec3 rawPos{};
        PhysVec3 rawRot{};
        if (PhysicsKit_GetTransform(s_playerBodyId, rawPos, rawRot)) {
            float eyeOffset = (s_playerId != 0 && ActorKit_FindById(s_playerId))
                ? ActorKit_FindById(s_playerId)->desc.drawSize.y * 0.42f
                : 0.75f;
            eyePos = { rawPos.x, rawPos.y + eyeOffset, rawPos.z };
            ActorKit_SetTargetPos({ rawPos.x, rawPos.y, rawPos.z });
        }
    }

    s_camera.position = eyePos;
    s_camera.target   = Vector3Add(s_camera.position, SbPlayer_Forward());
}

void SbPlayer_ClearJump() { s_jumpQueued = false; }

void SbPlayer_Reset() {
    s_playerId     = 0;
    s_playerBodyId = 0;
    s_jumpQueued   = false;
}
