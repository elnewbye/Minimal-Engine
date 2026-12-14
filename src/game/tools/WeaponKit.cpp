#include "WeaponKit.h"
#include "ActorKit.h"
#include "Audio.h"
#include "raylib.h"

#include <vector>
#include <unordered_map>
#include <cmath>
#include <algorithm>
#include <cstdlib>

namespace {

struct WeaponDefEntry {
    uint32_t   id = 0;
    WeaponDesc desc;
};

struct EquippedState {
    uint32_t   weaponDefId  = 0;
    int        ammo         = 0;
    float      cdTimer      = 0.0f;
    float      reloadTimer  = 0.0f;
    bool       reloading    = false;
};

struct ActiveProjectile {
    uint32_t   ownerActorId = 0;
    uint32_t   weaponDefId  = 0;
    WeaponVec3 pos          = { 0.0f, 0.0f, 0.0f };
    WeaponVec3 vel          = { 0.0f, 0.0f, 0.0f };
    float      radius       = 0.25f;
    float      damage       = 25.0f;
    float      lifeLeft     = 3.0f;
    uint32_t   color        = 0xFBBF24FF;
};

struct TracerBeam {
    WeaponVec3 start;
    WeaponVec3 end;
    float      lifeLeft = 0.06f;
    uint32_t   color    = 0xFDE047FF;
};

std::vector<WeaponDefEntry>                 g_defs;
std::unordered_map<uint32_t, EquippedState> g_equipped;
std::vector<ActiveProjectile>               g_projectiles;
std::vector<TracerBeam>                     g_tracers;
uint32_t                                    g_nextDefId = 1;

// Unpacks a 32-bit RGBA color into a Raylib Color struct.
Color ToRlColor(uint32_t rgba) {
    return Color{
        static_cast<unsigned char>((rgba >> 24) & 0xFF),
        static_cast<unsigned char>((rgba >> 16) & 0xFF),
        static_cast<unsigned char>((rgba >> 8)  & 0xFF),
        static_cast<unsigned char>(rgba & 0xFF)
    };
}

// Returns a uniform random float in [minVal, maxVal].
float RandUniform(float minVal, float maxVal) {
    float t = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    return minVal + t * (maxVal - minVal);
}

// Normalizes a WeaponVec3 or returns a default forward direction if near zero length.
WeaponVec3 Normalize(WeaponVec3 v) {
    float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len <= 1e-6f) return { 0.0f, 0.0f, -1.0f };
    return { v.x / len, v.y / len, v.z / len };
}

// Perturbs a unit direction vector by random yaw and pitch offsets within spreadRad.
WeaponVec3 ApplySpread(WeaponVec3 dir, float spreadRad) {
    WeaponVec3 base = Normalize(dir);
    if (spreadRad <= 1e-5f) return base;

    // Arbitrary helper vector to build a local orthonormal basis (right, up, forward)
    WeaponVec3 helper = (std::fabs(base.y) < 0.9f)
        ? WeaponVec3{ 0.0f, 1.0f, 0.0f }
        : WeaponVec3{ 1.0f, 0.0f, 0.0f };

    WeaponVec3 right = Normalize({
        base.y * helper.z - base.z * helper.y,
        base.z * helper.x - base.x * helper.z,
        base.x * helper.y - base.y * helper.x
    });

    WeaponVec3 up = {
        right.y * base.z - right.z * base.y,
        right.z * base.x - right.x * base.z,
        right.x * base.y - right.y * base.x
    };

    float yawOff   = RandUniform(-spreadRad, spreadRad);
    float pitchOff = RandUniform(-spreadRad, spreadRad);

    return Normalize({
        base.x + right.x * std::tan(yawOff) + up.x * std::tan(pitchOff),
        base.y + right.y * std::tan(yawOff) + up.y * std::tan(pitchOff),
        base.z + right.z * std::tan(yawOff) + up.z * std::tan(pitchOff)
    });
}

// Simple ray-sphere intersection against alive actors (excluding the shooter)
bool RaycastActors(WeaponVec3 origin, WeaponVec3 dir, float maxDist, uint32_t shooterId,
                   float &outDist, uint32_t &outActorId, WeaponVec3 &outHitPos) {
    outDist    = maxDist;
    outActorId = 0;
    bool hitAny  = false;

    size_t count = ActorKit_Count();
    for (size_t i = 0; i < count; ++i) {
        const ActorState *a = ActorKit_Get(i);
        if (!a || !a->active || !a->alive || a->id == shooterId) continue;

        float radius = std::max(0.35f, std::max(a->desc.drawSize.x, a->desc.drawSize.z) * 0.55f);
        float ox = origin.x - a->pos.x;
        float oy = origin.y - a->pos.y;
        float oz = origin.z - a->pos.z;

        float b = ox * dir.x + oy * dir.y + oz * dir.z;
        float c = (ox * ox + oy * oy + oz * oz) - (radius * radius);
        float disc = b * b - c;
        if (disc < 0.0f) continue;

        float t = -b - std::sqrt(disc);
        if (t < 0.0f) t = -b + std::sqrt(disc);
        if (t >= 0.0f && t < outDist) {
            outDist    = t;
            outActorId = a->id;
            outHitPos  = {
                origin.x + dir.x * t,
                origin.y + dir.y * t,
                origin.z + dir.z * t
            };
            hitAny = true;
        }
    }

    return hitAny;
}

// Checks if an active projectile overlaps any alive actor other than its owner.
bool CheckProjectileHitActor(const ActiveProjectile &p, uint32_t &outActorId) {
    size_t count = ActorKit_Count();
    for (size_t i = 0; i < count; ++i) {
        const ActorState *a = ActorKit_Get(i);
        if (!a || !a->active || !a->alive || a->id == p.ownerActorId) continue;

        float actorR = std::max(0.35f, std::max(a->desc.drawSize.x, a->desc.drawSize.z) * 0.55f);
        float sumR   = p.radius + actorR;
        float dx = a->pos.x - p.pos.x;
        float dy = a->pos.y - p.pos.y;
        float dz = a->pos.z - p.pos.z;

        if ((dx * dx + dy * dy + dz * dz) <= (sumR * sumR)) {
            outActorId = a->id;
            return true;
        }
    }
    return false;
}

// Finds a registered weapon definition entry by ID, or returns nullptr if not found.
const WeaponDefEntry *FindDef(uint32_t weaponDefId) {
    for (const auto &entry : g_defs) {
        if (entry.id == weaponDefId) return &entry;
    }
    return nullptr;
}

} // namespace

// Clears all weapon definitions, equipped states, projectiles, tracers, and resets IDs.
void WeaponKit_Clear() {
    g_defs.clear();
    g_equipped.clear();
    g_projectiles.clear();
    g_tracers.clear();
    g_nextDefId = 1;
}

// Registers a weapon descriptor and returns its new weapon definition ID.
uint32_t WeaponKit_Register(const WeaponDesc &desc) {
    WeaponDefEntry entry;
    entry.id   = g_nextDefId++;
    entry.desc = desc;
    if (entry.desc.pellets < 1) entry.desc.pellets = 1;
    if (entry.desc.ammoPerShot < 1) entry.desc.ammoPerShot = 1;
    g_defs.push_back(entry);
    return entry.id;
}

// Returns a pointer to the registered WeaponDesc for weaponDefId, or nullptr if not found.
const WeaponDesc *WeaponKit_GetDef(uint32_t weaponDefId) {
    const WeaponDefEntry *entry = FindDef(weaponDefId);
    return entry ? &entry->desc : nullptr;
}

// Equips weaponDefId on actorId with full ammo and reset cooldown/reload timers.
bool WeaponKit_Equip(uint32_t actorId, uint32_t weaponDefId) {
    const WeaponDefEntry *def = FindDef(weaponDefId);
    if (!def || actorId == 0) return false;

    EquippedState st;
    st.weaponDefId = weaponDefId;
    st.ammo        = (def->desc.maxAmmo > 0) ? def->desc.maxAmmo : 0;
    st.cdTimer     = 0.0f;
    st.reloadTimer = 0.0f;
    st.reloading   = false;
    g_equipped[actorId] = st;
    return true;
}

// Removes the equipped weapon entry for actorId, returning true if one was equipped.
bool WeaponKit_Unequip(uint32_t actorId) {
    return g_equipped.erase(actorId) > 0;
}

// Returns the equipped weapon definition ID for actorId, or 0 if none is equipped.
uint32_t WeaponKit_GetEquipped(uint32_t actorId) {
    auto it = g_equipped.find(actorId);
    if (it == g_equipped.end()) return 0;
    return it->second.weaponDefId;
}

// Returns the current magazine ammo count for actorId, or 0 if none is equipped.
int WeaponKit_GetAmmo(uint32_t actorId) {
    auto it = g_equipped.find(actorId);
    if (it == g_equipped.end()) return 0;
    return it->second.ammo;
}

// Starts reloading the weapon equipped on actorId if ammo is below max and not already reloading.
bool WeaponKit_StartReload(uint32_t actorId) {
    auto it = g_equipped.find(actorId);
    if (it == g_equipped.end()) return false;

    const WeaponDefEntry *def = FindDef(it->second.weaponDefId);
    if (!def || def->desc.maxAmmo <= 0) return false;
    if (it->second.reloading || it->second.ammo >= def->desc.maxAmmo) return false;

    it->second.reloading   = true;
    it->second.reloadTimer = std::max(0.05f, def->desc.reloadTime);
    return true;
}

// Attempts to fire actorId's equipped weapon from origin along dir, returning fire/hit results.
WeaponFireResult WeaponKit_TryFire(uint32_t actorId, WeaponVec3 origin, WeaponVec3 dir) {
    WeaponFireResult res{};

    const ActorState *actor = ActorKit_FindById(actorId);
    if (!actor || !actor->active || !actor->alive) return res;

    auto eqIt = g_equipped.find(actorId);
    if (eqIt == g_equipped.end()) return res;

    EquippedState &eq = eqIt->second;
    const WeaponDefEntry *defEntry = FindDef(eq.weaponDefId);
    if (!defEntry) return res;

    const WeaponDesc &w = defEntry->desc;

    if (eq.reloading || eq.cdTimer > 0.0f) return res;

    if (w.maxAmmo > 0 && eq.ammo < w.ammoPerShot) {
        if (w.emptySound) {
            Audio_PlayAt3D(w.emptySound, origin.x, origin.y, origin.z, 0.8f, 1.0f);
        }
        return res;
    }

    if (w.maxAmmo > 0) {
        eq.ammo -= w.ammoPerShot;
        if (eq.ammo <= 0) {
            eq.ammo = 0;
            WeaponKit_StartReload(actorId);
        }
    }

    eq.cdTimer = std::max(0.01f, w.cooldown);
    res.fired  = true;
    res.heatAdded = w.heatPerShot;

    if (w.fireSound) {
        Audio_PlayAt3D(w.fireSound, origin.x, origin.y, origin.z, 1.0f, 1.0f);
    }

    int shots = std::max(1, w.pellets);
    for (int s = 0; s < shots; ++s) {
        WeaponVec3 shotDir = ApplySpread(dir, w.spreadRad);

        if (w.fireMode == WeaponFireMode::Hitscan) {
            float hitDist = w.range;
            uint32_t hitId = 0;
            WeaponVec3 endPos = {
                origin.x + shotDir.x * w.range,
                origin.y + shotDir.y * w.range,
                origin.z + shotDir.z * w.range
            };

            if (RaycastActors(origin, shotDir, w.range, actorId, hitDist, hitId, endPos)) {
                ActorKit_Damage(hitId, w.damage);
                res.hitActor   = true;
                res.hitActorId = hitId;
                res.hitPoint   = endPos;
            }

            g_tracers.push_back(TracerBeam{ origin, endPos, 0.05f, w.color });
        } else {
            ActiveProjectile proj;
            proj.ownerActorId = actorId;
            proj.weaponDefId  = eq.weaponDefId;
            proj.pos          = origin;
            proj.vel          = {
                shotDir.x * w.projectileSpeed,
                shotDir.y * w.projectileSpeed,
                shotDir.z * w.projectileSpeed
            };
            proj.radius       = w.projectileRadius;
            proj.damage       = w.damage;
            proj.lifeLeft     = w.projectileLife;
            proj.color        = w.color;
            g_projectiles.push_back(proj);
        }
    }

    return res;
}

// Advances cooldowns, reloads, projectiles, collisions, and tracer lifetimes over dt.
void WeaponKit_Update(float dt) {
    if (dt <= 0.0f) return;

    for (auto &kv : g_equipped) {
        EquippedState &eq = kv.second;
        if (eq.cdTimer > 0.0f) {
            eq.cdTimer = std::max(0.0f, eq.cdTimer - dt);
        }
        if (eq.reloading) {
            eq.reloadTimer -= dt;
            if (eq.reloadTimer <= 0.0f) {
                const WeaponDefEntry *def = FindDef(eq.weaponDefId);
                eq.ammo        = def ? def->desc.maxAmmo : 0;
                eq.reloadTimer = 0.0f;
                eq.reloading   = false;
            }
        }
    }

    for (size_t i = 0; i < g_projectiles.size(); ) {
        ActiveProjectile &p = g_projectiles[i];
        p.lifeLeft -= dt;
        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.pos.z += p.vel.z * dt;

        uint32_t hitActorId = 0;
        bool hit = CheckProjectileHitActor(p, hitActorId);
        if (hit) {
            ActorKit_Damage(hitActorId, p.damage);
        }

        if (hit || p.lifeLeft <= 0.0f) {
            g_projectiles.erase(g_projectiles.begin() + static_cast<long>(i));
        } else {
            ++i;
        }
    }

    for (size_t i = 0; i < g_tracers.size(); ) {
        g_tracers[i].lifeLeft -= dt;
        if (g_tracers[i].lifeLeft <= 0.0f) {
            g_tracers.erase(g_tracers.begin() + static_cast<long>(i));
        } else {
            ++i;
        }
    }
}

// Renders active projectiles as spheres and hitscan tracers as 3D lines.
void WeaponKit_Draw() {
    for (const auto &p : g_projectiles) {
        DrawSphere(Vector3{ p.pos.x, p.pos.y, p.pos.z }, p.radius, ToRlColor(p.color));
    }

    for (const auto &t : g_tracers) {
        DrawLine3D(
            Vector3{ t.start.x, t.start.y, t.start.z },
            Vector3{ t.end.x, t.end.y, t.end.z },
            ToRlColor(t.color)
        );
    }
}

// Returns the number of currently active projectiles.
size_t WeaponKit_ProjectileCount() {
    return g_projectiles.size();
}
