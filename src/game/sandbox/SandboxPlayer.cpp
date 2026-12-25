#include "SandboxPlayer.h"
#include "SandboxCommon.h"
#include "Input.h"
#include "../tools/InputKit.h"
#include "../tools/ActorKit.h"
#include "../tools/PhysicsKit.h"
#include <cmath>

static Camera   s_camera;
static float    s_camYaw       = 0.0f;
static float    s_camPitch     = -0.15f;
static uint32_t s_playerId     = 0;
static uint32_t s_playerBodyId = 0;
static bool     s_jumpQueued   = false;
static bool     s_canJump      = false; // Inicia desactivado; se activa con F3 en SandboxScene

// Estado de transporte encima de un cilindro acostado
static uint32_t s_rideCylBodyId    = 0;
static Vector3  s_rideBaseOffset   = { 0.0f, 0.0f, 0.0f };
static float    s_rideJumpOffsetY  = 0.0f;
static float    s_rideJumpVelY     = 0.0f;
static float    s_rideAccel        = 0.0f;

void SbPlayer_SetCanJump(bool canJump) {
    s_canJump = canJump;
    if (!s_canJump) {
        s_jumpQueued = false;
    }
}

bool SbPlayer_CanJump() { return s_canJump; }

const Camera &SbPlayer_Camera()         { return s_camera; }
uint32_t      SbPlayer_BodyId()         { return s_playerBodyId; }
bool          SbPlayer_IsRidingCylinder() { return s_rideCylBodyId != 0; }
uint32_t      SbPlayer_RidingBodyId()   { return s_rideCylBodyId; }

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

static void EvalCylinderAxisY(PhysVec3 rotDeg, float &outAxisX_Y, float &outAxisY_Y, float &outAxisZ_Y) {
    constexpr float kDegToRad = 0.01745329251994329577f;
    float rx = rotDeg.x * kDegToRad * 0.5f;
    float ry = rotDeg.y * kDegToRad * 0.5f;
    float rz = rotDeg.z * kDegToRad * 0.5f;

    float cx = cosf(rx), sx = sinf(rx);
    float cy = cosf(ry), sy = sinf(ry);
    float cz = cosf(rz), sz = sinf(rz);

    float qx_x = sx, qx_y = 0.0f, qx_z = 0.0f, qx_w = cx;
    float qy_x = 0.0f, qy_y = sy, qy_z = 0.0f, qy_w = cy;
    float qz_x = 0.0f, qz_y = 0.0f, qz_z = sz, qz_w = cz;

    auto qMul = [](float ax, float ay, float az, float aw,
                   float bx, float by, float bz, float bw,
                   float &ox, float &oy, float &oz, float &ow) {
        ox = aw * bx + ax * bw + ay * bz - az * by;
        oy = aw * by - ax * bz + ay * bw + az * bx;
        oz = aw * bz + ax * by - ay * bx + az * bw;
        ow = aw * bw - ax * bx - ay * by - az * bz;
    };

    float t1x, t1y, t1z, t1w, qx, qy, qz, qw;
    qMul(qz_x, qz_y, qz_z, qz_w, qy_x, qy_y, qy_z, qy_w, t1x, t1y, t1z, t1w);
    qMul(t1x, t1y, t1z, t1w, qx_x, qx_y, qx_z, qx_w, qx, qy, qz, qw);

    auto rotYComponent = [&](float vx, float vy, float vz) -> float {
        float c1x = qy * vz - qz * vy;
        float c1y = qz * vx - qx * vz;
        float c1z = qx * vy - qy * vx;
        float c2y = qz * c1x - qx * c1z;
        return vy + 2.0f * qw * c1y + 2.0f * c2y;
    };

    outAxisX_Y = rotYComponent(1.0f, 0.0f, 0.0f);
    outAxisY_Y = rotYComponent(0.0f, 1.0f, 0.0f);
    outAxisZ_Y = rotYComponent(0.0f, 0.0f, 1.0f);
}

static bool IsCylinderLyingDown(PhysVec3 rotDeg) {
    float axX_Y = 0.0f, axY_Y = 1.0f, axZ_Y = 0.0f;
    EvalCylinderAxisY(rotDeg, axX_Y, axY_Y, axZ_Y);
    return fabsf(axY_Y) <= 0.75f;
}

static float ComputeCylinderTopHalfY(float radius, float height, PhysVec3 rotDeg) {
    float axX_Y = 0.0f, axY_Y = 1.0f, axZ_Y = 0.0f;
    EvalCylinderAxisY(rotDeg, axX_Y, axY_Y, axZ_Y);

    float r = std::max(0.05f, radius);
    float halfH = std::max(0.05f, height * 0.5f);

    return fabsf(axX_Y) * r + fabsf(axY_Y) * halfH + fabsf(axZ_Y) * r;
}

static void DetachFromCylinder(bool stepForwardOnExit) {
    if (s_rideCylBodyId == 0) return;

    if (stepForwardOnExit && s_playerBodyId != 0) {
        PhysVec3 pPos{}, pRot{};
        if (PhysicsKit_GetTransform(s_playerBodyId, pPos, pRot)) {
            Vector3 fwd = SbPlayer_Forward();
            PhysVec3 exitPos{
                pPos.x + fwd.x * 0.75f,
                pPos.y + 0.30f,
                pPos.z + fwd.z * 0.75f
            };
            PhysicsKit_SetTransform(s_playerBodyId, exitPos, pRot);
            PhysicsKit_SetLinearVelocity(s_playerBodyId, { 0.0f, 0.0f, 0.0f });
        }
    }

    s_rideCylBodyId   = 0;
    s_rideBaseOffset  = { 0.0f, 0.0f, 0.0f };
    s_rideJumpOffsetY = 0.0f;
    s_rideJumpVelY    = 0.0f;
    s_rideAccel       = 0.0f;
}

static void ToggleRideCylinder(float maxInteractDist = 4.0f) {
    if (s_rideCylBodyId != 0) {
        DetachFromCylinder(true);
        return;
    }

    size_t count = PhysicsKit_Count();
    uint32_t bestCylId = 0;
    float bestDistSq = maxInteractDist * maxInteractDist;
    PhysVec3 bestCylPos{};
    PhysVec3 bestCylRot{};
    float bestCylRadius = 1.0f;
    float bestCylHeight = 2.0f;

    for (size_t i = 0; i < count; ++i) {
        const PhysBodyState *st = PhysicsKit_Get(i);
        if (!st || !st->active) continue;
        if (st->id == s_playerBodyId) continue;
        if (st->desc.kind != PhysBodyKind::Cylinder) continue;

        PhysVec3 cPos{}, cRot{};
        if (!PhysicsKit_GetTransform(st->id, cPos, cRot)) continue;
        if (!IsCylinderLyingDown(cRot)) continue;

        Vector3 cylPos = { cPos.x, cPos.y, cPos.z };
        Vector3 diff   = Vector3Subtract(cylPos, s_camera.position);
        float dSq      = diff.x * diff.x + diff.y * diff.y + diff.z * diff.z;

        if (dSq <= bestDistSq) {
            bestDistSq    = dSq;
            bestCylId     = st->id;
            bestCylPos    = cPos;
            bestCylRot    = cRot;
            bestCylRadius = st->desc.radius;
            bestCylHeight = st->desc.height;
        }
    }

    if (bestCylId == 0) return;

    float playerHalfH = 0.90f;
    if (s_playerBodyId != 0) {
        PhysBodyDesc pDesc{};
        if (PhysicsKit_GetBodyDesc(s_playerBodyId, pDesc)) {
            playerHalfH = std::max(0.05f, pDesc.height * 0.5f);
        }
    }

    float topHalfY = ComputeCylinderTopHalfY(bestCylRadius, bestCylHeight, bestCylRot);
    float topOffsetY = topHalfY + playerHalfH + 0.05f;

    s_rideCylBodyId   = bestCylId;
    s_rideBaseOffset  = { 0.0f, topOffsetY, 0.0f };
    s_rideJumpOffsetY = 0.0f;
    s_rideJumpVelY    = 0.0f;
    s_rideAccel       = 0.0f;

    if (s_playerBodyId != 0) {
        PhysVec3 pPos{}, pRot{};
        PhysicsKit_GetTransform(s_playerBodyId, pPos, pRot);
        PhysVec3 snapPos{ bestCylPos.x, bestCylPos.y + topOffsetY, bestCylPos.z };
        PhysicsKit_SetTransform(s_playerBodyId, snapPos, pRot);
        PhysicsKit_SetLinearVelocity(s_playerBodyId, { 0.0f, 0.0f, 0.0f });
    }
}

void SbPlayer_InitCamera() {
    s_camera.position   = { 0.0f, 2.2f, 16.0f };
    s_camera.target     = { 0.0f, 2.2f, 0.0f };
    s_camera.up         = { 0.0f, 1.0f, 0.0f };
    s_camera.fovy       = 90.0f;
    s_camera.projection = CAMERA_PERSPECTIVE;
}

// Cuerpo fisico capsula ("pastilla") para el jugador + registro en ActorKit.
void SbPlayer_Spawn() {
    DetachFromCylinder(false);
    ActorKit_Clear();
    s_playerId = 0;
    s_playerBodyId = 0;
    s_jumpQueued = false;

    const float radius = 0.35f;
    const float height = 2.0f;
    const Vector3 spawnPos = { 0.0f, 1.5f, 16.0f };

    PhysBodyDesc pBody{};
    pBody.name        = "player_capsule";
    pBody.kind        = PhysBodyKind::Capsule;
    pBody.motion      = PhysMotionType::Dynamic;
    pBody.pos         = SbToPhys(spawnPos);
    pBody.rotDeg      = { 0.0f, 0.0f, 0.0f };
    pBody.radius      = radius;
    pBody.height      = height;
    pBody.mass        = 90.0f;
    pBody.friction    = 0.2f;
    pBody.restitution = 0.0f;

    s_playerBodyId = PhysicsKit_CreateBody(pBody);

    ActorDesc pDesc{};
    pDesc.name       = "player";
    pDesc.kind       = ActorKind::Player;
    pDesc.pos        = { spawnPos.x, spawnPos.y, spawnPos.z };
    pDesc.yaw        = s_camYaw;
    pDesc.pitch      = s_camPitch;
    pDesc.moveSpeed  = 4.2f;
    pDesc.boostMult  = 1.25f;
    pDesc.turnSpeed  = 2.6f;
    pDesc.jumpSpeed  = 7.5f;
    pDesc.drawSize   = { radius * 2.0f, height, radius * 2.0f };
    pDesc.physBodyId = s_playerBodyId;
    pDesc.color      = 0x60A5FAFF;

    s_playerId = ActorKit_Spawn(pDesc);
}

void SbPlayer_SetPosition(Vector3 pos) {
    DetachFromCylinder(false);
    s_jumpQueued = false;

    if (s_playerBodyId != 0) {
        PhysVec3 curPos{}, curRot{};
        PhysicsKit_GetTransform(s_playerBodyId, curPos, curRot);
        PhysicsKit_SetTransform(s_playerBodyId, { pos.x, pos.y, pos.z }, curRot);
        PhysicsKit_SetLinearVelocity(s_playerBodyId, { 0.0f, 0.0f, 0.0f });
    }

    if (s_playerId != 0) {
        if (auto *mutPlayer = const_cast<ActorState *>(ActorKit_FindById(s_playerId))) {
            mutPlayer->pos = { pos.x, pos.y, pos.z };
        }
        ActorKit_SetTargetPos({ pos.x, pos.y, pos.z });
    }

    float eyeOffset = (s_playerId != 0 && ActorKit_FindById(s_playerId))
        ? ActorKit_FindById(s_playerId)->desc.drawSize.y * 0.42f
        : 0.75f;

    s_camera.position = { pos.x, pos.y + eyeOffset, pos.z };
    s_camera.target   = Vector3Add(s_camera.position, SbPlayer_Forward());
}

void SbPlayer_Update() {
    if (Input_Pressed(Act::ToggleCursor)) {
        if (IsCursorHidden()) EnableCursor();
        else DisableCursor();
    }

    float dt = fminf(GetFrameTime(), 0.1f);

    Vector2 look = InputKit_Look(dt, IsCursorHidden());
    s_camYaw   += look.x;
    s_camPitch -= look.y;
    s_camPitch  = Clamp(s_camPitch, -1.45f, 1.45f);

    if (IsKeyPressed(KEY_E)) {
        ToggleRideCylinder(4.0f);
    }

    if (s_playerId != 0) {
        if (auto *mutPlayer = const_cast<ActorState *>(ActorKit_FindById(s_playerId))) {
            mutPlayer->yaw   = s_camYaw;
            mutPlayer->pitch = s_camPitch;
        }
    }

    if (s_rideCylBodyId != 0) {
        float baseJumpSpeed = 7.5f;
        if (const ActorState *st = ActorKit_FindById(s_playerId)) {
            baseJumpSpeed = st->desc.jumpSpeed;
        }

        const float rideJumpBoostMult = 1.55f;
        float rideJumpVel = baseJumpSpeed * rideJumpBoostMult;

        if (s_canJump && Input_Pressed(Act::Jump) && s_rideJumpOffsetY <= 0.001f && s_rideJumpVelY <= 0.001f) {
            s_rideJumpVelY = rideJumpVel;

            PhysicsKit_SetActive(s_rideCylBodyId, true);

            PhysBodyDesc cylDesc{};
            float cylMass = 180.0f;
            if (PhysicsKit_GetBodyDesc(s_rideCylBodyId, cylDesc)) {
                cylMass = std::max(0.1f, cylDesc.mass);
            }
            float liftImpulseY = cylMass * (rideJumpVel * 1.35f);
            PhysicsKit_ApplyImpulse(s_rideCylBodyId, { 0.0f, liftImpulseY, 0.0f });
        }

        if (s_rideJumpVelY != 0.0f || s_rideJumpOffsetY > 0.0f) {
            const float rideJumpGravity = -11.0f;
            s_rideJumpVelY += rideJumpGravity * dt;
            s_rideJumpOffsetY += s_rideJumpVelY * dt;
            if (s_rideJumpOffsetY <= 0.0f) {
                s_rideJumpOffsetY = 0.0f;
                s_rideJumpVelY = 0.0f;
            }
        }

        float moveForward = Input_Axis(Act::MoveForward);
        float moveRight   = Input_Axis(Act::MoveRight);
        bool  boost       = Input_Down(Act::Boost);

        Vector3 flatFwd = { sinf(s_camYaw), 0.0f, -cosf(s_camYaw) };
        float fwdLen = sqrtf(flatFwd.x * flatFwd.x + flatFwd.z * flatFwd.z);
        if (fwdLen > 1e-5f) {
            flatFwd.x /= fwdLen;
            flatFwd.z /= fwdLen;
        }
        Vector3 flatRight = { -flatFwd.z, 0.0f, flatFwd.x };

        Vector3 wishDir = {
            flatFwd.x * moveForward + flatRight.x * moveRight,
            0.0f,
            flatFwd.z * moveForward + flatRight.z * moveRight
        };
        float wishLen = sqrtf(wishDir.x * wishDir.x + wishDir.z * wishDir.z);
        if (wishLen > 1e-4f) {
            wishDir.x /= wishLen;
            wishDir.z /= wishLen;

            const float accelRate = 0.55f;
            const float maxAccel  = boost ? 1.35f : 1.0f;
            s_rideAccel = std::min(maxAccel, s_rideAccel + accelRate * dt);

            const float baseForceMag = 155.0f;
            float forceMag = baseForceMag * (0.05f + 0.75f * s_rideAccel);

            PhysicsKit_ApplyForce(s_rideCylBodyId, {
                wishDir.x * forceMag,
                0.0f,
                wishDir.z * forceMag
            });
        } else {
            const float decelRate = 1.4f;
            s_rideAccel = std::max(0.0f, s_rideAccel - decelRate * dt);
        }

        PhysVec3 cPos{}, cRot{};
        if (PhysicsKit_GetTransform(s_rideCylBodyId, cPos, cRot)) {
            float topHalfY = 1.0f;
            float playerHalfH = 0.90f;
            if (s_playerBodyId != 0) {
                PhysBodyDesc pDesc{};
                if (PhysicsKit_GetBodyDesc(s_playerBodyId, pDesc)) {
                    playerHalfH = std::max(0.05f, pDesc.height * 0.5f);
                }
            }

            size_t count = PhysicsKit_Count();
            for (size_t i = 0; i < count; ++i) {
                const PhysBodyState *st = PhysicsKit_Get(i);
                if (st && st->id == s_rideCylBodyId) {
                    topHalfY = ComputeCylinderTopHalfY(st->desc.radius, st->desc.height, cRot);
                    break;
                }
            }

            Vector3 targetPos = {
                cPos.x + s_rideBaseOffset.x,
                cPos.y + topHalfY + playerHalfH + 0.05f + s_rideJumpOffsetY,
                cPos.z + s_rideBaseOffset.z
            };

            if (s_playerBodyId != 0) {
                PhysVec3 pPos{}, pRot{};
                PhysicsKit_GetTransform(s_playerBodyId, pPos, pRot);
                PhysicsKit_SetTransform(s_playerBodyId, { targetPos.x, targetPos.y, targetPos.z }, pRot);
                PhysicsKit_SetLinearVelocity(s_playerBodyId, { 0.0f, s_rideJumpVelY, 0.0f });
            }

            if (s_playerId != 0) {
                ActorInput idleInput{};
                ActorKit_SetInput(s_playerId, idleInput);
                ActorKit_SetTargetPos({ targetPos.x, targetPos.y, targetPos.z });
            }

            float eyeOffset = (s_playerId != 0 && ActorKit_FindById(s_playerId))
                ? ActorKit_FindById(s_playerId)->desc.drawSize.y * 0.42f
                : 0.75f;

            s_camera.position = { targetPos.x, targetPos.y + eyeOffset, targetPos.z };
            s_camera.target   = Vector3Add(s_camera.position, SbPlayer_Forward());
            return;
        } else {
            s_rideCylBodyId   = 0;
            s_rideBaseOffset  = { 0.0f, 0.0f, 0.0f };
            s_rideJumpOffsetY = 0.0f;
            s_rideJumpVelY    = 0.0f;
            s_rideAccel       = 0.0f;
        }
    }

    if (s_canJump && Input_Pressed(Act::Jump)) {
        s_jumpQueued = true;
    }

    ActorInput actIn{};
    actIn.moveForward = Input_Axis(Act::MoveForward);
    actIn.moveRight   = Input_Axis(Act::MoveRight);
    actIn.boost       = Input_Down(Act::Boost);
    actIn.jump        = s_jumpQueued;

    if (s_playerId != 0) {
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
    DetachFromCylinder(false);
    s_playerId     = 0;
    s_playerBodyId = 0;
    s_jumpQueued   = false;
    s_canJump      = false;
}