#include "SandboxCommon.h"
#include "SandboxPlayer.h"
#include "../tools/PhysicsKit.h"
#include "../tools/ActorKit.h"
#include "Audio.h"
#include <algorithm>
#include <cmath>
#include <vector>

struct MiniBot {
    uint32_t actorId      = 0;
    uint32_t bodyId       = 0;
    float    sizeX        = 1.25f;
    float    sizeY        = 2.20f;
    float    sizeZ        = 1.25f;
    float    moveSpeed    = 7.5f;
    float    pushForce    = 180.0f;
    float    detectRange  = 60.0f;
    float    attackRange  = 2.4f;
    float    attackCd     = 1.1f;
    float    cdTimer      = 0.0f;
    bool     alive        = true;
};

static std::vector<MiniBot> s_bots;

static float ClampVal(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

void SbBots_Clear() {
    for (const auto &b : s_bots) {
        if (b.actorId != 0) ActorKit_Destroy(b.actorId);
        if (b.bodyId != 0)  PhysicsKit_DestroyBody(b.bodyId);
    }
    s_bots.clear();
}

void SbBots_SpawnWave(int count = 5) {
    SbBots_Clear();

    for (int i = 0; i < count; ++i) {
        float angle = (static_cast<float>(i) / static_cast<float>(count)) * 6.2831853f;
        float dist  = 9.0f + static_cast<float>(i % 3) * 3.5f;

        MiniBot bot{};
        bot.sizeX = 1.25f;
        bot.sizeY = 2.20f;
        bot.sizeZ = 1.25f;

        Vector3 pos = {
            std::cos(angle) * dist,
            bot.sizeY * 0.5f + 0.5f,
            4.0f + std::sin(angle) * dist
        };

        PhysBodyDesc pDesc{};
        pDesc.name        = "minibot_box";
        pDesc.kind        = PhysBodyKind::Box;
        pDesc.motion      = PhysMotionType::Dynamic;
        pDesc.pos         = SbToPhys(pos);
        pDesc.size        = { bot.sizeX, bot.sizeY, bot.sizeZ };
        pDesc.mass        = 20.0f;
        pDesc.friction    = 0.25f;
        pDesc.restitution = 0.20f;

        bot.bodyId = PhysicsKit_CreateBody(pDesc);

        ActorDesc aDesc{};
        aDesc.name       = "minibot";
        aDesc.kind       = ActorKind::Prop;
        aDesc.pos        = { pos.x, pos.y, pos.z };
        aDesc.drawSize   = { bot.sizeX, bot.sizeY, bot.sizeZ };
        aDesc.physBodyId = 0; // Evita que ActorKit sobrescriba la física del bot
        aDesc.color      = 0xEF4444FF;

        bot.actorId = ActorKit_Spawn(aDesc);
        s_bots.push_back(bot);
    }
}

void SbBots_FixedStep(float dt, Vector3 playerPos) {
    for (auto &b : s_bots) {
        if (!b.alive || b.bodyId == 0) continue;

        if (b.cdTimer > 0.0f) {
            b.cdTimer = std::max(0.0f, b.cdTimer - dt);
        }

        PhysVec3 pos{}, rot{}, vel{};
        if (!PhysicsKit_GetTransform(b.bodyId, pos, rot)) continue;
        PhysicsKit_GetLinearVelocity(b.bodyId, vel);

        float dx = playerPos.x - pos.x;
        float dz = playerPos.z - pos.z;
        float distHoriz = std::sqrt(dx * dx + dz * dz);

        // Empuje físico cuando el jugador se acerca a chocarlo
        float touchDist = std::max(b.sizeX, b.sizeZ) * 0.5f + 0.75f;
        if (distHoriz < touchDist && distHoriz > 0.001f) {
            float pushX = -dx / distHoriz;
            float pushZ = -dz / distHoriz;
            PhysicsKit_ApplyImpulse(b.bodyId, { pushX * 45.0f, 10.0f, pushZ * 45.0f });
        }

        // Persecución activa hacia el jugador
        if (distHoriz <= b.detectRange && distHoriz > 0.05f) {
            float dirX = dx / distHoriz;
            float dirZ = dz / distHoriz;

            float speedDiffX = dirX * b.moveSpeed - vel.x;
            float speedDiffZ = dirZ * b.moveSpeed - vel.z;
            float fx = ClampVal(speedDiffX * 45.0f, -b.pushForce, b.pushForce);
            float fz = ClampVal(speedDiffZ * 45.0f, -b.pushForce, b.pushForce);

            PhysicsKit_ApplyForce(b.bodyId, { fx, 0.0f, fz });

            // Ataque / embestida al entrar en rango
            if (distHoriz <= b.attackRange && b.cdTimer <= 0.0f) {
                b.cdTimer = b.attackCd;
                PhysicsKit_ApplyImpulse(b.bodyId, { dirX * 140.0f, 50.0f, dirZ * 140.0f });
                Audio_PlayAt3D("src/resources/Sounds/laserSmall_000.ogg", pos.x, pos.y, pos.z, 0.7f, 1.3f);
            }
        }
    }
}

void SbBots_Draw() {
    for (const auto &b : s_bots) {
        if (!b.alive || b.bodyId == 0) continue;
        PhysVec3 pos{}, rot{};
        if (!PhysicsKit_GetTransform(b.bodyId, pos, rot)) continue;

        Vector3 center = SbToRay(pos);
        DrawCube(center, b.sizeX, b.sizeY, b.sizeZ, RED);
        DrawCubeWires(center, b.sizeX, b.sizeY, b.sizeZ, MAROON);
    }
}
