#include "SandboxGravityGun.h"
#include "SandboxCommon.h"
#include "SandboxProps.h"
#include "Input.h"
#include "../tools/InputKit.h"
#include "../tools/PhysicsKit.h"

static uint32_t s_heldBodyId = 0;
static float    s_holdDist   = 4.0f;

// Indicador visual de fuerzas / impulsos aplicados
static bool    s_hasForceDebug   = false;
static float   s_forceDebugTimer = 0.0f;
static Vector3 s_forceOrigin     = { 0.0f, 0.0f, 0.0f };
static Vector3 s_forceTarget     = { 0.0f, 0.0f, 0.0f };

uint32_t SbGun_Held() { return s_heldBodyId; }

void SbGun_Reset() {
    s_heldBodyId      = 0;
    s_hasForceDebug   = false;
    s_forceDebugTimer = 0.0f;
}

void SbGun_Tick(float dt) {
    if (s_hasForceDebug) {
        s_forceDebugTimer -= dt;
        if (s_forceDebugTimer <= 0.0f) {
            s_hasForceDebug = false;
            s_forceDebugTimer = 0.0f;
        }
    }
}

void SbGun_Update(Vector3 camPos, Vector3 forward) {
    if (Input_Pressed(Act::CycleShape)) {
        SbProps_CycleSpawnShape();
    }

    if (Input_Pressed(Act::Drop)) {
        s_heldBodyId = 0;
    }

    if (Input_Pressed(Act::SpawnProp)) {
        Vector3 spawnPos = Vector3Add(camPos, Vector3Scale(forward, 4.0f));
        SbProps_SpawnSelectedAt(spawnPos);
    }

    if (Input_Pressed(Act::Fire)) {
        if (s_heldBodyId != 0 && SbProps_IsKnown(s_heldBodyId)) {
            uint32_t toLaunch = s_heldBodyId;
            s_heldBodyId = 0;

            PhysVec3 rawPos{};
            PhysVec3 rawRot{};
            Vector3 origin = Vector3Add(camPos, Vector3Scale(forward, s_holdDist));
            if (PhysicsKit_GetTransform(toLaunch, rawPos, rawRot)) {
                origin = SbToRay(rawPos);
            }

            const float launchImpulse = 48.0f;
            Vector3 impulseVec = Vector3Scale(forward, launchImpulse);
            PhysicsKit_ApplyImpulse(toLaunch, SbToPhys(impulseVec));

            s_hasForceDebug = true;
            s_forceDebugTimer = 1.2f;
            s_forceOrigin = origin;
            s_forceTarget = Vector3Add(origin, Vector3Scale(forward, 3.0f));
        } else {
            s_heldBodyId = 0;
            Vector3 rayStart = Vector3Add(camPos, Vector3Scale(forward, 0.85f));
            PhysRaycastHit hit = PhysicsKit_Raycast(SbToPhys(rayStart), SbToPhys(forward), 16.0f);
            if (hit.hit && SbProps_IsKnown(hit.bodyId)) {
                s_heldBodyId = hit.bodyId;
                s_holdDist = Clamp(hit.distance + 0.85f, 2.2f, 8.0f);

                s_hasForceDebug = true;
                s_forceDebugTimer = 0.8f;
                s_forceOrigin = rayStart;
                s_forceTarget = SbToRay(hit.point);
            }
        }
    }
}

void SbGun_FixedStep(Vector3 camPos, Vector3 forward) {
    if (s_heldBodyId == 0 || !SbProps_IsKnown(s_heldBodyId)) {
        s_heldBodyId = 0;
        return;
    }

    PhysVec3 rawPos{};
    PhysVec3 rawRot{};
    if (!PhysicsKit_GetTransform(s_heldBodyId, rawPos, rawRot)) {
        s_heldBodyId = 0;
        return;
    }

    Vector3 curPos = SbToRay(rawPos);
    Vector3 targetPos = Vector3Add(camPos, Vector3Scale(forward, s_holdDist));

    const float stiffness = 12.0f;
    Vector3 desiredVel = Vector3Scale(Vector3Subtract(targetPos, curPos), stiffness);
    PhysicsKit_SetLinearVelocity(s_heldBodyId, SbToPhys(desiredVel));
}

void SbGun_DrawDebug(Vector3 camPos, Vector3 forward) {
    if (s_heldBodyId != 0) {
        PhysVec3 rawPos{};
        PhysVec3 rawRot{};
        if (PhysicsKit_GetTransform(s_heldBodyId, rawPos, rawRot)) {
            Vector3 bodyPos = SbToRay(rawPos);
            Vector3 targetPos = Vector3Add(camPos, Vector3Scale(forward, s_holdDist));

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
