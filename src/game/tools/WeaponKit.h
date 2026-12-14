#ifndef WEAPON_KIT_H
#define WEAPON_KIT_H

#include <cstddef>
#include <cstdint>

enum class WeaponFireMode {
    Hitscan = 0,
    Projectile
};

struct WeaponVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct WeaponDesc {
    const char    *name            = "blaster";
    WeaponFireMode fireMode        = WeaponFireMode::Hitscan;

    float          damage          = 25.0f;
    float          cooldown        = 0.25f;
    float          range           = 120.0f;
    float          spreadRad       = 0.0f;     // Angular spread in radians
    int            pellets         = 1;        // > 1 for shotgun-style burst

    // Ammo and reload (if maxAmmo <= 0, ammo is infinite)
    int            maxAmmo         = 0;
    int            ammoPerShot     = 1;
    float          reloadTime      = 1.2f;

    // Optional heat (returned in WeaponFireResult to hook into HUD/Audio in Lua/C++)
    float          heatPerShot     = 0.0f;

    // Parameters for WeaponFireMode::Projectile
    float          projectileSpeed = 65.0f;
    float          projectileRadius= 0.25f;
    float          projectileLife  = 3.0f;

    // Visual and audio
    uint32_t       color           = 0xFBBF24FF;
    const char    *fireSound       = nullptr;
    const char    *emptySound      = nullptr;
};

struct WeaponFireResult {
    bool           fired           = false;
    bool           hitActor        = false;
    uint32_t       hitActorId      = 0;
    WeaponVec3     hitPoint        = { 0.0f, 0.0f, 0.0f };
    float          heatAdded       = 0.0f;
};

// Clears all weapon definitions, equipped states, projectiles, tracers, and resets IDs.
void           WeaponKit_Clear();
// Registers a weapon descriptor and returns its new weapon definition ID.
uint32_t       WeaponKit_Register(const WeaponDesc &desc);
// Returns a pointer to the WeaponDesc for weaponDefId, or nullptr if not found.
const WeaponDesc *WeaponKit_GetDef(uint32_t weaponDefId);

// Equips weaponDefId on actorId with full ammo and reset timers.
bool           WeaponKit_Equip(uint32_t actorId, uint32_t weaponDefId);
// Unequips the weapon from actorId, returning true if one was equipped.
bool           WeaponKit_Unequip(uint32_t actorId);
// Returns the equipped weapon definition ID for actorId, or 0 if none is equipped.
uint32_t       WeaponKit_GetEquipped(uint32_t actorId);
// Returns the current ammo count for actorId's equipped weapon.
int            WeaponKit_GetAmmo(uint32_t actorId);
// Starts reloading actorId's equipped weapon if possible.
bool           WeaponKit_StartReload(uint32_t actorId);

// Attempts to fire actorId's equipped weapon from origin along dir and returns the result.
WeaponFireResult WeaponKit_TryFire(uint32_t actorId, WeaponVec3 origin, WeaponVec3 dir);

// Updates cooldowns, reloads, projectiles, and tracer beams over dt.
void           WeaponKit_Update(float dt);
// Renders active projectiles and hitscan tracer lines.
void           WeaponKit_Draw();

// Returns the number of currently active projectiles.
size_t         WeaponKit_ProjectileCount();

#endif
