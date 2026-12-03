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
    float          spreadRad       = 0.0f;     // Dispersión angular en radianes
    int            pellets         = 1;        // > 1 para ráfaga tipo escopeta

    // Munición y recarga (si maxAmmo <= 0, munición infinita)
    int            maxAmmo         = 0;
    int            ammoPerShot     = 1;
    float          reloadTime      = 1.2f;

    // Calor opcional (devuelto en WeaponFireResult para conectar con HUD/Audio en Lua/C++)
    float          heatPerShot     = 0.0f;

    // Parámetros para WeaponFireMode::Projectile
    float          projectileSpeed = 65.0f;
    float          projectileRadius= 0.25f;
    float          projectileLife  = 3.0f;

    // Visual y audio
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

void           WeaponKit_Clear();
uint32_t       WeaponKit_Register(const WeaponDesc &desc);
const WeaponDesc *WeaponKit_GetDef(uint32_t weaponDefId);

bool           WeaponKit_Equip(uint32_t actorId, uint32_t weaponDefId);
bool           WeaponKit_Unequip(uint32_t actorId);
uint32_t       WeaponKit_GetEquipped(uint32_t actorId);
int            WeaponKit_GetAmmo(uint32_t actorId);
bool           WeaponKit_StartReload(uint32_t actorId);

WeaponFireResult WeaponKit_TryFire(uint32_t actorId, WeaponVec3 origin, WeaponVec3 dir);

void           WeaponKit_Update(float dt);
void           WeaponKit_Draw();

size_t         WeaponKit_ProjectileCount();

#endif

