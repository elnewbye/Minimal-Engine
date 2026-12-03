#pragma once
#include "PhysicsTypes.hpp"
#include <memory>
#include <vector>

namespace Engine::Physics {

struct JoltState; // PIMPL: Jolt vive 100% oculto en el .cpp[cite: 7]

class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();

    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Configuración global[cite: 7]
    void SetGravity(Vec3 gravity);
    Vec3 GetGravity() const;
    void OptimizeBroadPhase(); // Llamar tras cargar toda la geometría estática de un nivel[cite: 7]

    // Materiales físicos[cite: 7]
    MaterialID             RegisterMaterial(const PhysicsMaterial& mat);
    const PhysicsMaterial& GetMaterial(MaterialID id) const;

    // Ciclo de vida de cuerpos (con reciclaje generacional de handles)[cite: 7]
    BodyHandle CreateBody(const BodyDesc& desc);
    void       DestroyBody(BodyHandle handle);
    void       SetBodyActive(BodyHandle handle, bool active);
    bool       IsBodyActive(BodyHandle handle) const;
    void       ClearAll();
    bool       IsValid(BodyHandle handle) const;

    // Estado y transformaciones[cite: 7]
    Transform GetTransform(BodyHandle handle) const;
    void      SetTransform(BodyHandle handle, const Transform& tf, bool activate = true);
    void      MoveKinematic(BodyHandle handle, const Transform& targetTf, float dt);

    Vec3      GetLinearVelocity(BodyHandle handle) const;
    void      SetLinearVelocity(BodyHandle handle, Vec3 vel);
    Vec3      GetAngularVelocity(BodyHandle handle) const;
    void      SetAngularVelocity(BodyHandle handle, Vec3 angVel);

    void      SetMaxLinearSpeed(BodyHandle handle, float maxSpeed);
    void      SetLinearDamping(BodyHandle handle, float damping);
    void      SetMotionType(BodyHandle handle, MotionType type);
    uint64_t  GetUserData(BodyHandle handle) const;

    // Fuerzas, impulsos y medios densos[cite: 7]
    void ApplyForce(BodyHandle handle, Vec3 force);
    void ApplyForceAtPoint(BodyHandle handle, Vec3 force, Vec3 worldPoint);
    void ApplyTorque(BodyHandle handle, Vec3 torque);
    void ApplyImpulse(BodyHandle handle, Vec3 impulse);
    void ApplyImpulseAtPoint(BodyHandle handle, Vec3 impulse, Vec3 worldPoint);
    void ApplyExplosionImpulse(Vec3 center, float radius, float strength);
    bool ApplyBuoyancy(BodyHandle handle, const BuoyancyDesc& fluid, float dt);

    // Campos gravitacionales / atractores puntuales genéricos[cite: 7]
    void ClearAttractors();
    void AddPointAttractor(Vec3 position, float gm, float softening = 5.0f, BodyHandle ignoreBody = {});

    // Articulaciones (Constraints rompibles estilo Source / RDR2)[cite: 7]
    ConstraintHandle CreateConstraint(const ConstraintDesc& desc);
    void             DestroyConstraint(ConstraintHandle handle);
    bool             IsConstraintValid(ConstraintHandle handle) const;

    // Controlador de personaje estilo Source (CharacterVirtual)[cite: 7]
    CharacterHandle     CreateCharacter(const CharacterDesc& desc);
    void                DestroyCharacter(CharacterHandle handle);
    bool                IsCharacterValid(CharacterHandle handle) const;
    void                UpdateCharacter(CharacterHandle handle, float dt, Vec3 desiredVelocity, bool jump, float jumpSpeed = 6.0f);
    Transform           GetCharacterTransform(CharacterHandle handle) const;
    void                SetCharacterTransform(CharacterHandle handle, const Transform& tf);
    Vec3                GetCharacterVelocity(CharacterHandle handle) const;
    void                SetCharacterVelocity(CharacterHandle handle, Vec3 vel);
    CharacterGroundInfo GetCharacterGroundInfo(CharacterHandle handle) const;

    // Consultas espaciales (Queries)[cite: 7]
    RayHit                  Raycast(Vec3 origin, Vec3 direction, float maxDistance, BodyHandle ignore = {}) const;
    RayHit                  SphereCast(Vec3 origin, float radius, Vec3 direction, float maxDistance, BodyHandle ignore = {}) const;
    std::vector<BodyHandle> OverlapSphere(Vec3 center, float radius) const;

    // Simulación[cite: 7]
    void Step(float dt, int collisionSubSteps = 2);

    // Eventos del último Step (consumidos por AudioEngine y Scripting/Lua)[cite: 7]
    const std::vector<ContactEvent>&     GetContactEvents() const;
    const std::vector<TriggerEvent>&     GetTriggerEvents() const;
    const std::vector<ConstraintHandle>& GetBrokenConstraints() const;

    // Debug Render agnóstico[cite: 7]
    void DebugDraw(const DebugDrawCallbacks& callbacks) const;

private:
    std::unique_ptr<JoltState> jolt;
};

} // namespace Engine::Physics
