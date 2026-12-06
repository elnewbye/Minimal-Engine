#include "SandboxGravityGun.h"
#include "SandboxCommon.h"
#include "SandboxProps.h"
#include "SandboxPlayer.h"
#include "Input.h"
#include "../tools/InputKit.h"
#include "../tools/PhysicsKit.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

struct OrbProjectile {
    uint32_t id         = 0;
    int      bounces    = 0;
    bool     wasFalling = false;
};

static uint32_t s_heldBodyId = 0;
static float    s_holdDist   = 4.0f;

// Proyectiles pequeños lanzados con mucha fuerza (tecla temporal Q)
static std::vector<OrbProjectile> s_orbBodies;

// Indicador visual de fuerzas / impulsos aplicados
static bool    s_hasForceDebug   = false;
static float   s_forceDebugTimer = 0.0f;
static Vector3 s_forceOrigin     = { 0.0f, 0.0f, 0.0f };
static Vector3 s_forceTarget     = { 0.0f, 0.0f, 0.0f };

static void ClearOrbs() {
    for (const OrbProjectile &orb : s_orbBodies) {
        if (orb.id != 0) {
            PhysicsKit_DestroyBody(orb.id);
        }
    }
    s_orbBodies.clear();
}

static void UpdateOrbs() {
    for (size_t i = 0; i < s_orbBodies.size(); ) {
        OrbProjectile &orb = s_orbBodies[i];
        if (orb.id == 0) {
            s_orbBodies.erase(s_orbBodies.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }

        PhysVec3 pos{}, rot{}, vel{};
        if (!PhysicsKit_GetTransform(orb.id, pos, rot)) {
            s_orbBodies.erase(s_orbBodies.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        PhysicsKit_GetLinearVelocity(orb.id, vel);

        float r = 0.18f;
        PhysBodyDesc bDesc{};
        if (PhysicsKit_GetBodyDesc(orb.id, bDesc)) {
            r = bDesc.radius;
        }

        if (vel.y < -1.5f) {
            orb.wasFalling = true;
        } else if (orb.wasFalling && vel.y > 1.0f && pos.y <= r + 0.35f) {
            orb.bounces++;
            orb.wasFalling = false;
        }

        if (orb.bounces >= 2 || pos.y < -20.0f) {
            PhysicsKit_DestroyBody(orb.id);
            s_orbBodies.erase(s_orbBodies.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }

        ++i;
    }
}

static void FireHighPowerOrb(Vector3 camPos, Vector3 forward) {
    Vector3 dir = Vector3Normalize(forward);
    Vector3 spawnPos = Vector3Add(camPos, Vector3Scale(dir, 1.15f));

    const float orbRadius = 0.18f;
    const float orbMass   = 2.0f;
    const float impulse   = 150.0f;

    PhysBodyDesc desc{};
    desc.name        = "launcher_orb";
    desc.kind        = PhysBodyKind::Sphere;
    desc.motion      = PhysMotionType::Dynamic;
    desc.pos         = SbToPhys(spawnPos);
    desc.radius      = orbRadius;
    desc.mass        = orbMass;
    desc.friction    = 0.25f;
    desc.restitution = 0.65f;

    uint32_t bodyId = PhysicsKit_CreateBody(desc);
    if (bodyId != 0) {
        PhysicsKit_ApplyImpulse(bodyId, SbToPhys(Vector3Scale(dir, impulse)));
        s_orbBodies.push_back({ bodyId, 0, false });

        if (s_orbBodies.size() > 64) {
            OrbProjectile oldest = s_orbBodies.front();
            s_orbBodies.erase(s_orbBodies.begin());
            if (oldest.id != 0) {
                PhysicsKit_DestroyBody(oldest.id);
            }
        }

        s_hasForceDebug   = true;
        s_forceDebugTimer = 0.8f;
        s_forceOrigin     = spawnPos;
        s_forceTarget     = Vector3Add(spawnPos, Vector3Scale(dir, 3.0f));
    }
}

uint32_t SbGun_Held() { return s_heldBodyId; }

void SbGun_Reset() {
    s_heldBodyId      = 0;
    s_hasForceDebug   = false;
    s_forceDebugTimer = 0.0f;
    ClearOrbs();
}

void SbGun_Tick(float dt) {
    UpdateOrbs();

    if (s_hasForceDebug) {
        s_forceDebugTimer -= dt;
        if (s_forceDebugTimer <= 0.0f) {
            s_hasForceDebug = false;
            s_forceDebugTimer = 0.0f;
        }
    }
}

void SbGun_Update(Vector3 camPos, Vector3 forward) {
    uint32_t ridingId = SbPlayer_RidingBodyId();
    if (s_heldBodyId != 0 && s_heldBodyId == ridingId) {
        s_heldBodyId = 0;
    }

    if (IsKeyPressed(KEY_Q)) {
        FireHighPowerOrb(camPos, forward);
    }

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
            if (hit.hit && SbProps_IsKnown(hit.bodyId) && hit.bodyId != SbPlayer_RidingBodyId()) {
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
    if (s_heldBodyId == 0 || !SbProps_IsKnown(s_heldBodyId) || s_heldBodyId == SbPlayer_RidingBodyId()) {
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
    for (const OrbProjectile &orb : s_orbBodies) {
        PhysVec3 pos{}, rot{};
        if (PhysicsKit_GetTransform(orb.id, pos, rot)) {
            PhysBodyDesc bDesc{};
            float r = 0.18f;
            if (PhysicsKit_GetBodyDesc(orb.id, bDesc)) {
                r = bDesc.radius;
            }
            DrawSphere(SbToRay(pos), r, YELLOW);
        }
    }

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
