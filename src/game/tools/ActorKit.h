#ifndef ACTOR_KIT_H
#define ACTOR_KIT_H

#include <cstddef>
#include <cstdint>

enum class ActorKind {
    Player = 0,
    Vehicle,
    Turret,
    Prop
};

struct ActorVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct ActorInput {
    float moveForward = 0.0f; // -1 a 1
    float moveRight   = 0.0f; // -1 a 1
    float moveUp      = 0.0f; // -1 a 1 (útil en vehículos)
    float turnYaw     = 0.0f;
    float turnPitch   = 0.0f;
    bool  jump        = false;
    bool  boost       = false;
    bool  action      = false; // disparo / interacción
};

struct ActorDesc {
    const char *name        = "actor";
    ActorKind   kind        = ActorKind::Player;

    ActorVec3   pos         = { 0.0f, 1.0f, 0.0f };
    float       yaw         = 0.0f;   // radianes
    float       pitch       = 0.0f;   // radianes

    // Parámetros generales
    float       moveSpeed   = 8.0f;
    float       boostMult   = 1.75f;
    float       turnSpeed   = 2.6f;
    float       jumpSpeed   = 8.5f;
    float       hp          = 100.0f;
    float       maxHp       = 100.0f;

    // Vehículos / IA / combate
    bool        autoPilot   = false;  // true = se orienta/avanza hacia targetPos si no hay input manual
    float       detectRange = 25.0f;
    float       attackRange = 12.0f;
    float       cooldown    = 0.5f;
    float       hoverHeight = 3.0f;

    // Visual y enlaces opcionales
    ActorVec3   drawSize    = { 1.0f, 1.8f, 1.0f };
    uint32_t    color       = 0x60A5FAFF;
    uint32_t    worldPieceId= 0;
    uint32_t    physBodyId  = 0;
    const char *moveSound   = nullptr;
    const char *actionSound = nullptr;
};

struct ActorState {
    uint32_t    id          = 0;
    ActorDesc   desc;
    ActorVec3   pos         = { 0.0f, 1.0f, 0.0f };
    ActorVec3   vel         = { 0.0f, 0.0f, 0.0f };
    float       yaw         = 0.0f;
    float       pitch       = 0.0f;
    float       hp          = 100.0f;
    float       cdTimer     = 0.0f;
    bool        grounded    = false;
    bool        alive       = true;
    bool        active      = true;
    ActorInput  input;
};

void ActorKit_Clear();
uint32_t ActorKit_Spawn(const ActorDesc &desc);
bool ActorKit_Destroy(uint32_t actorId);

bool ActorKit_SetInput(uint32_t actorId, const ActorInput &input);
bool ActorKit_SetTargetPos(ActorVec3 targetPos); // Referencia compartida para Vehicle / Turret
bool ActorKit_Damage(uint32_t actorId, float amount);
bool ActorKit_Heal(uint32_t actorId, float amount);

void ActorKit_UpdateAll(float dt);
void ActorKit_DrawAll();

size_t            ActorKit_Count();
const ActorState *ActorKit_Get(size_t index);
const ActorState *ActorKit_FindById(uint32_t actorId);

#endif
