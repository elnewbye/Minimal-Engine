#ifndef PHYSICS_KIT_H
#define PHYSICS_KIT_H

#include <cstddef>
#include <cstdint>

enum class PhysBodyKind {
    Box = 0,
    Sphere,
    Capsule,
    Cylinder,
    Mesh
};

enum class PhysMotionType {
    Static = 0,
    Dynamic,
    Kinematic
};

struct PhysVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct PhysBodyDesc {
    const char    *name           = "body";
    PhysBodyKind   kind           = PhysBodyKind::Box;
    PhysMotionType motion         = PhysMotionType::Static;

    PhysVec3       pos            = { 0.0f, 0.0f, 0.0f };
    PhysVec3       rotDeg         = { 0.0f, 0.0f, 0.0f };
    PhysVec3       vel            = { 0.0f, 0.0f, 0.0f };

    // Dimensiones:
    // - Box:                size = ancho (X), alto (Y), profundo (Z)
    // - Sphere:             radius
    // - Capsule / Cylinder: radius y height
    PhysVec3       size           = { 2.0f, 2.0f, 2.0f };
    float          radius         = 1.0f;
    float          height         = 2.0f;

    float          mass           = 10.0f;
    float          friction       = 0.6f;
    float          restitution    = 0.15f;
    float          gravityScale   = 1.0f;
    float          maxLinearSpeed = 100000000.0f; // límite alto para alta velocidad / escala espacial
    bool           isSensor       = false;          // true = trigger sin colisión sólida
    uint32_t       ownerId        = 0;              // Enlace externo opcional sin acoplar tipos
};

struct PhysBodyState {
    uint32_t       id          = 0;
    PhysBodyDesc   desc;
    PhysVec3       pos         = { 0.0f, 0.0f, 0.0f };
    PhysVec3       rotDeg      = { 0.0f, 0.0f, 0.0f };
    PhysVec3       linVel      = { 0.0f, 0.0f, 0.0f };
    bool           active      = true;
};

struct PhysRaycastHit {
    bool           hit         = false;
    uint32_t       bodyId      = 0;
    uint32_t       ownerId     = 0;
    float          distance    = 0.0f;
    PhysVec3       point       = { 0.0f, 0.0f, 0.0f };
    PhysVec3       normal      = { 0.0f, 1.0f, 0.0f };
};

// Ciclo de vida del mundo físico genérico
void PhysicsKit_Init(float gravityY = -18.0f);
void PhysicsKit_Clear();
void PhysicsKit_Shutdown();

// Crear / destruir cuerpos
uint32_t PhysicsKit_CreateBody(const PhysBodyDesc &desc);
uint32_t PhysicsKit_CreateMeshBody(
    const PhysBodyDesc &desc,
    const float *vertices,
    size_t vertexCount,
    const uint32_t *indices,
    size_t indexCount,
    bool allowBoxFallback = true   // false: devuelve 0 si la malla no se puede crear
);
bool     PhysicsKit_DestroyBody(uint32_t bodyId);
bool     PhysicsKit_SetActive(uint32_t bodyId, bool active);

// Transformación y movimiento
bool     PhysicsKit_SetTransform(uint32_t bodyId, PhysVec3 pos, PhysVec3 rotDeg);
bool     PhysicsKit_GetTransform(uint32_t bodyId, PhysVec3 &outPos, PhysVec3 &outRotDeg);
bool     PhysicsKit_GetBodyDesc(uint32_t bodyId, PhysBodyDesc &outDesc);
bool     PhysicsKit_SetLinearVelocity(uint32_t bodyId, PhysVec3 vel);
bool     PhysicsKit_GetLinearVelocity(uint32_t bodyId, PhysVec3 &outVel);

// Fuerzas e impulsos (para cuerpos dinámicos)
bool     PhysicsKit_ApplyImpulse(uint32_t bodyId, PhysVec3 impulse);
bool     PhysicsKit_ApplyForce(uint32_t bodyId, PhysVec3 force);

// Consultas espaciales
PhysRaycastHit PhysicsKit_Raycast(PhysVec3 origin, PhysVec3 dir, float maxDist);
bool           PhysicsKit_PointInSensor(PhysVec3 point, uint32_t &outOwnerId);

// Avance de simulación
void PhysicsKit_Step(float dt);

// Reorganiza el broadphase. Llamar tras crear mucha geometría estática (nivel, meshes).
void PhysicsKit_OptimizeBroadPhase();

size_t               PhysicsKit_Count();
const PhysBodyState *PhysicsKit_Get(size_t index);

#endif
