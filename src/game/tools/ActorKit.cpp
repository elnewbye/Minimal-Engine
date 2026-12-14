#include "ActorKit.h"
#include "PhysicsKit.h"
#include "WorldKit.h"
#include "Audio.h"
#include "raylib.h"
#include "rlgl.h"

#include <vector>
#include <cmath>
#include <algorithm>
#include <cstring>

namespace {

constexpr float RAD_TO_DEG = 57.2957795130823208768f;

std::vector<ActorState> g_actors;
uint32_t                g_nextId       = 1;
ActorVec3               g_sharedTarget = { 0.0f, 1.0f, 0.0f };

// Finds a mutable actor state by ID, or returns nullptr if not found.
ActorState *FindMutable(uint32_t id) {
    for (auto &a : g_actors) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

// Unpacks a 32-bit RGBA integer into a Raylib Color.
Color ToRlColor(uint32_t rgba) {
    return Color{
        static_cast<unsigned char>((rgba >> 24) & 0xFF),
        static_cast<unsigned char>((rgba >> 16) & 0xFF),
        static_cast<unsigned char>((rgba >> 8)  & 0xFF),
        static_cast<unsigned char>(rgba & 0xFF)
    };
}

// Reads position and linear velocity from a linked physics body into the actor state.
void SyncFromPhysics(ActorState &a) {
    if (a.desc.physBodyId == 0) return;
    PhysVec3 p{};
    PhysVec3 r{};
    if (PhysicsKit_GetTransform(a.desc.physBodyId, p, r)) {
        a.pos = { p.x, p.y, p.z };
    }
    PhysVec3 v{};
    if (PhysicsKit_GetLinearVelocity(a.desc.physBodyId, v)) {
        a.vel = { v.x, v.y, v.z };
    }
}

// Pushes actor transform and velocity back to its linked physics body and world piece.
void SyncToWorldAndPhysics(ActorState &a) {
    if (a.desc.physBodyId != 0) {
        if (a.desc.kind == ActorKind::Player) {
            PhysicsKit_SetTransform(
                a.desc.physBodyId,
                { a.pos.x, a.pos.y, a.pos.z },
                { 0.0f, 0.0f, 0.0f }
            );
        } else {
            PhysicsKit_SetTransform(
                a.desc.physBodyId,
                { a.pos.x, a.pos.y, a.pos.z },
                { a.pitch * RAD_TO_DEG, a.yaw * RAD_TO_DEG, 0.0f }
            );
        }
        PhysicsKit_SetLinearVelocity(a.desc.physBodyId, { a.vel.x, a.vel.y, a.vel.z });
    }
    if (a.desc.worldPieceId != 0) {
        WorldKit_SetPos(a.desc.worldPieceId, a.pos.x, a.pos.y, a.pos.z);
        WorldKit_SetRot(a.desc.worldPieceId, a.pitch * RAD_TO_DEG, a.yaw * RAD_TO_DEG, 0.0f);
    }
}

// Updates player orientation, ground check, movement acceleration, friction, and jumping.
void UpdatePlayer(ActorState &a, float dt) {
    a.yaw   += a.input.turnYaw * a.desc.turnSpeed * dt;
    a.pitch  = std::clamp(a.pitch + a.input.turnPitch * a.desc.turnSpeed * dt, -1.4f, 1.4f);

    float f = dt * 144.0f;

    float fx = std::sin(a.yaw);
    float fz = -std::cos(a.yaw);
    float rx = std::cos(a.yaw);
    float rz = std::sin(a.yaw);

    float wishX = fx * a.input.moveForward + rx * a.input.moveRight;
    float wishZ = fz * a.input.moveForward + rz * a.input.moveRight;
    float wishLen = std::sqrt(wishX * wishX + wishZ * wishZ);
    if (wishLen > 1.0f) {
        wishX /= wishLen;
        wishZ /= wishLen;
    }

    if (a.desc.physBodyId != 0) {
        float probeDist = a.desc.drawSize.y * 0.5f + 0.50f;
        PhysRaycastHit hit = PhysicsKit_Raycast(
            { a.pos.x, a.pos.y, a.pos.z },
            { 0.0f, -1.0f, 0.0f },
            probeDist
        );
        bool rayGrounded = hit.hit && (hit.bodyId != a.desc.physBodyId);
        bool velGrounded = std::fabs(a.vel.y) <= 0.35f;
        a.grounded = rayGrounded || velGrounded;
    }

    float baseFriction = a.grounded ? 0.86f : 0.992f;
    float friction = std::pow(baseFriction, f);
    a.vel.x *= friction;
    a.vel.z *= friction;

    float maxSpeed = a.desc.moveSpeed * (a.input.boost ? a.desc.boostMult : 1.0f);
    float maxAccel = a.grounded ? 95.0f : 18.0f;

    float currentProjSpeed = a.vel.x * wishX + a.vel.z * wishZ;
    float addSpeed = std::clamp(maxSpeed - currentProjSpeed, 0.0f, maxAccel * dt);
    a.vel.x += wishX * addSpeed;
    a.vel.z += wishZ * addSpeed;

    if (a.desc.physBodyId == 0) {
        if (!a.grounded) {
            float grav = (a.vel.y < 0.0f) ? 34.0f : 22.0f;
            a.vel.y -= grav * dt;
        }
        if (a.input.jump && a.grounded) {
            a.vel.y = a.desc.jumpSpeed;
            a.grounded = false;
        }
        a.pos.x += a.vel.x * dt;
        a.pos.y += a.vel.y * dt;
        a.pos.z += a.vel.z * dt;

        float halfH = a.desc.drawSize.y * 0.5f;
        if (a.pos.y <= halfH) {
            a.pos.y = halfH;
            a.vel.y = 0.0f;
            a.grounded = true;
        }
    } else {
        if (a.input.jump && a.grounded && a.vel.y <= 2.5f) {
            a.vel.y = a.desc.jumpSpeed;
            a.grounded = false;
        } else if (!a.grounded && a.vel.y < 0.0f) {
            a.vel.y += -14.0f * dt;
        }
    }
}

// Updates vehicle flight or hover movement using manual input or autopilot toward g_sharedTarget.
void UpdateVehicle(ActorState &a, float dt) {
    float forward   = a.input.moveForward;
    float right     = a.input.moveRight;
    float up        = a.input.moveUp;
    float turnYaw   = a.input.turnYaw;
    float turnPitch = a.input.turnPitch;

    bool hasManualInput =
        (std::fabs(forward)   > 0.001f) ||
        (std::fabs(right)     > 0.001f) ||
        (std::fabs(up)        > 0.001f) ||
        (std::fabs(turnYaw)   > 0.001f) ||
        (std::fabs(turnPitch) > 0.001f);

    if (a.desc.autoPilot && !hasManualInput) {
        float dx = g_sharedTarget.x - a.pos.x;
        float dz = g_sharedTarget.z - a.pos.z;
        float distHoriz = std::sqrt(dx * dx + dz * dz);

        if (distHoriz > 0.001f) {
            a.yaw = std::atan2(dx, -dz);
        }

        float desiredY = g_sharedTarget.y + a.desc.hoverHeight;
        float dy = desiredY - a.pos.y;

        if (distHoriz <= a.desc.detectRange && distHoriz > 2.0f) {
            forward = 1.0f;
        }
        up = std::clamp(dy * 0.5f, -1.0f, 1.0f);

        if (distHoriz <= a.desc.attackRange && a.cdTimer <= 0.0f) {
            a.cdTimer = a.desc.cooldown;
            if (a.desc.actionSound) {
                Audio_PlayAt3D(a.desc.actionSound, a.pos.x, a.pos.y, a.pos.z, 0.8f, 1.0f);
            }
        }
    } else {
        a.yaw   += turnYaw * a.desc.turnSpeed * dt;
        a.pitch  = std::clamp(a.pitch + turnPitch * a.desc.turnSpeed * dt, -1.2f, 1.2f);
    }

    float cp = std::cos(a.pitch);
    float fx = std::sin(a.yaw) * cp;
    float fy = std::sin(a.pitch);
    float fz = -std::cos(a.yaw) * cp;

    float rx = std::cos(a.yaw);
    float rz = std::sin(a.yaw);

    float thrust = a.desc.moveSpeed * (a.input.boost ? a.desc.boostMult : 1.0f);
    float targetVx = (fx * forward + rx * right) * thrust;
    float targetVy = (fy * forward + up) * thrust;
    float targetVz = (fz * forward + rz * right) * thrust;

    float damping = std::clamp(1.0f - 4.0f * dt, 0.0f, 1.0f);
    a.vel.x = a.vel.x * damping + targetVx * (1.0f - damping);
    a.vel.y = a.vel.y * damping + targetVy * (1.0f - damping);
    a.vel.z = a.vel.z * damping + targetVz * (1.0f - damping);

    if (a.desc.physBodyId == 0) {
        a.pos.x += a.vel.x * dt;
        a.pos.y += a.vel.y * dt;
        a.pos.z += a.vel.z * dt;
    }
}

// Aims a turret toward g_sharedTarget within detection range and fires when in attack range.
void UpdateTurret(ActorState &a, float dt) {
    (void)dt;
    float dx = g_sharedTarget.x - a.pos.x;
    float dy = g_sharedTarget.y - a.pos.y;
    float dz = g_sharedTarget.z - a.pos.z;
    float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (dist <= a.desc.detectRange && dist > 0.001f) {
        float horiz = std::max(0.001f, std::sqrt(dx * dx + dz * dz));
        a.yaw   = std::atan2(dx, -dz);
        a.pitch = std::clamp(std::atan2(dy, horiz), -1.0f, 1.0f);

        if (dist <= a.desc.attackRange && a.cdTimer <= 0.0f) {
            a.cdTimer = a.desc.cooldown;
            if (a.desc.actionSound) {
                Audio_PlayAt3D(a.desc.actionSound, a.pos.x, a.pos.y, a.pos.z, 0.9f, 1.0f);
            }
        }
    }
}

// Draws fallback 3D primitives for an active, alive actor that has no world piece.
void DrawSingleActor(const ActorState &a) {
    if (!a.active || !a.alive) return;
    if (a.desc.worldPieceId != 0) return;

    Color col = ToRlColor(a.desc.color);
    rlPushMatrix();
    rlTranslatef(a.pos.x, a.pos.y, a.pos.z);
    rlRotatef(-a.yaw * RAD_TO_DEG, 0.0f, 1.0f, 0.0f);
    rlRotatef(a.pitch * RAD_TO_DEG, 1.0f, 0.0f, 0.0f);

    switch (a.desc.kind) {
        case ActorKind::Vehicle:
            DrawCube(Vector3{ 0.0f, 0.0f, 0.0f }, a.desc.drawSize.x, a.desc.drawSize.y * 0.5f, a.desc.drawSize.z, col);
            DrawCylinder(Vector3{ 0.0f, 0.0f, -a.desc.drawSize.z * 0.55f }, 0.05f, a.desc.drawSize.x * 0.45f, a.desc.drawSize.z * 0.4f, 12, col);
            break;
        case ActorKind::Turret:
            DrawCylinder(Vector3{ 0.0f, -a.desc.drawSize.y * 0.25f, 0.0f }, a.desc.drawSize.x * 0.6f, a.desc.drawSize.x * 0.7f, a.desc.drawSize.y * 0.5f, 16, col);
            DrawCube(Vector3{ 0.0f, a.desc.drawSize.y * 0.2f, -a.desc.drawSize.z * 0.3f }, a.desc.drawSize.x * 0.35f, a.desc.drawSize.y * 0.25f, a.desc.drawSize.z * 0.9f, col);
            break;
        case ActorKind::Player:
        case ActorKind::Prop:
        default:
            DrawCube(Vector3{ 0.0f, 0.0f, 0.0f }, a.desc.drawSize.x, a.desc.drawSize.y, a.desc.drawSize.z, col);
            break;
    }

    rlPopMatrix();
}

} // namespace

// Stops movement loops, destroys all spawned actors, and resets the ID counter.
void ActorKit_Clear() {
    for (const auto &a : g_actors) {
        if (a.desc.moveSound) {
            Audio_StopLoop(a.desc.moveSound);
        }
    }
    g_actors.clear();
    g_nextId = 1;
}

// Spawns a new actor from a descriptor and returns its assigned ID.
uint32_t ActorKit_Spawn(const ActorDesc &desc) {
    ActorState st;
    st.id     = g_nextId++;
    st.desc   = desc;
    st.pos    = desc.pos;
    st.yaw    = desc.yaw;
    st.pitch  = desc.pitch;
    st.hp     = (desc.hp > 0.0f) ? desc.hp : desc.maxHp;
    st.alive  = true;
    st.active = true;

    g_actors.push_back(st);
    return st.id;
}

// Removes an actor by ID, stopping any looping movement sound first.
bool ActorKit_Destroy(uint32_t actorId) {
    for (size_t i = 0; i < g_actors.size(); ++i) {
        if (g_actors[i].id == actorId) {
            if (g_actors[i].desc.moveSound) {
                Audio_StopLoop(g_actors[i].desc.moveSound);
            }
            g_actors.erase(g_actors.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

// Sets the control input state for the specified actor.
bool ActorKit_SetInput(uint32_t actorId, const ActorInput &input) {
    ActorState *a = FindMutable(actorId);
    if (!a) return false;
    a->input = input;
    return true;
}

// Sets the shared target position used by AI turrets and autopilot vehicles.
bool ActorKit_SetTargetPos(ActorVec3 targetPos) {
    g_sharedTarget = targetPos;
    return true;
}

// Applies damage to an alive actor and marks it dead when HP reaches zero.
bool ActorKit_Damage(uint32_t actorId, float amount) {
    ActorState *a = FindMutable(actorId);
    if (!a || !a->alive || amount <= 0.0f) return false;
    a->hp -= amount;
    if (a->hp <= 0.0f) {
        a->hp = 0.0f;
        a->alive = false;
        if (a->desc.moveSound) {
            Audio_StopLoop(a->desc.moveSound);
        }
    }
    return true;
}

// Restores HP on an alive actor up to its maximum health cap.
bool ActorKit_Heal(uint32_t actorId, float amount) {
    ActorState *a = FindMutable(actorId);
    if (!a || !a->alive || amount <= 0.0f) return false;
    float cap = (a->desc.maxHp > 0.0f) ? a->desc.maxHp : 100.0f;
    a->hp = std::min(cap, a->hp + amount);
    return true;
}

// Updates all active, alive actors, handling cooldowns, physics sync, actions, and movement audio.
void ActorKit_UpdateAll(float dt) {
    if (dt <= 0.0f) return;

    for (auto &a : g_actors) {
        if (!a.active || !a.alive) continue;

        if (a.cdTimer > 0.0f) {
            a.cdTimer = std::max(0.0f, a.cdTimer - dt);
        }

        SyncFromPhysics(a);

        switch (a.desc.kind) {
            case ActorKind::Player:  UpdatePlayer(a, dt);  break;
            case ActorKind::Vehicle: UpdateVehicle(a, dt); break;
            case ActorKind::Turret:  UpdateTurret(a, dt);  break;
            case ActorKind::Prop:
            default: break;
        }

        if (a.input.action && a.cdTimer <= 0.0f) {
            a.cdTimer = a.desc.cooldown;
            if (a.desc.actionSound) {
                Audio_PlayAt3D(a.desc.actionSound, a.pos.x, a.pos.y, a.pos.z, 1.0f, 1.0f);
            }
        }

        if (a.desc.moveSound) {
            float spd = std::sqrt(a.vel.x * a.vel.x + a.vel.y * a.vel.y + a.vel.z * a.vel.z);
            if (spd > 0.25f) {
                Audio_SetLoop(a.desc.moveSound, 0.6f, 0.85f + std::min(0.5f, spd * 0.03f), true, a.pos.x, a.pos.y, a.pos.z);
            } else {
                Audio_StopLoop(a.desc.moveSound);
            }
        }

        SyncToWorldAndPhysics(a);
    }
}

// Renders all actors using their fallback primitive geometry.
void ActorKit_DrawAll() {
    for (const auto &a : g_actors) {
        DrawSingleActor(a);
    }
}

// Returns the number of currently registered actors.
size_t ActorKit_Count() {
    return g_actors.size();
}

// Returns a read-only pointer to the actor at the given index, or nullptr if out of bounds.
const ActorState *ActorKit_Get(size_t index) {
    if (index >= g_actors.size()) return nullptr;
    return &g_actors[index];
}

// Finds a read-only actor state by ID, or returns nullptr if not found.
const ActorState *ActorKit_FindById(uint32_t actorId) {
    return FindMutable(actorId);
}
