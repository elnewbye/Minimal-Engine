#pragma once
#include "PhysicsTypes.hpp"
#include <memory>
#include <vector>

namespace Engine::Physics {

// Forward declaration for PIMPL pattern so Jolt headers stay hidden in the implementation file[cite: 12].
struct JoltState;

class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();

    // Disable copying to prevent duplicate ownership of the underlying physics simulation[cite: 12].
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Global world configuration[cite: 12]
    void SetGravity(Vec3 gravity);
    Vec3 GetGravity() const;
    // Rebuilds broad-phase structures; call after spawning static world geometry[cite: 12].
    void OptimizeBroadPhase();

    // Physics materials[cite: 12]
    MaterialID             RegisterMaterial(const PhysicsMaterial& mat);
    const PhysicsMaterial& GetMaterial(MaterialID id) const;

    // Body lifecycle management using generational handles[cite: 12]
    BodyHandle CreateBody(const BodyDesc& desc);
    void       DestroyBody(BodyHandle handle);
    void       SetBodyActive(BodyHandle handle, bool active);
    bool       IsBodyActive(BodyHandle handle) const;
    void       ClearAll();
    bool       IsValid(BodyHandle handle) const;

    // Transforms and velocities[cite: 12]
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

    // Forces, impulses, and fluid buoyancy[cite: 12]
    void ApplyForce(BodyHandle handle, Vec3 force);
    void ApplyForceAtPoint(BodyHandle handle, Vec3 force, Vec3 worldPoint);
    void ApplyTorque(BodyHandle handle, Vec3 torque);
    void ApplyImpulse(BodyHandle handle, Vec3 impulse);
    void ApplyImpulseAtPoint(BodyHandle handle, Vec3 impulse, Vec3 worldPoint);
    void ApplyExplosionImpulse(Vec3 center, float radius, float strength);
    bool ApplyBuoyancy(BodyHandle handle, const BuoyancyDesc& fluid, float dt);

    // Point gravitational attractors (orbital gravity / anomalies)[cite: 12]
    void ClearAttractors();
    void AddPointAttractor(Vec3 position, float gm, float softening = 5.0f, BodyHandle ignoreBody = {});

    // Constraints / joints[cite: 12]
    ConstraintHandle CreateConstraint(const ConstraintDesc& desc);
    void             DestroyConstraint(ConstraintHandle handle);
    bool             IsConstraintValid(ConstraintHandle handle) const;

    // Character controller[cite: 12]
    CharacterHandle     CreateCharacter(const CharacterDesc& desc);
    void                DestroyCharacter(CharacterHandle handle);
    bool                IsCharacterValid(CharacterHandle handle) const;
    void                UpdateCharacter(CharacterHandle handle, float dt, Vec3 desiredVelocity, bool jump, float jumpSpeed = 6.0f);
    Transform           GetCharacterTransform(CharacterHandle handle) const;
    void                SetCharacterTransform(CharacterHandle handle, const Transform& tf);
    Vec3                GetCharacterVelocity(CharacterHandle handle) const;
    void                SetCharacterVelocity(CharacterHandle handle, Vec3 vel);
    CharacterGroundInfo GetCharacterGroundInfo(CharacterHandle handle) const;

    // Spatial queries[cite: 12]
    RayHit                  Raycast(Vec3 origin, Vec3 direction, float maxDistance, BodyHandle ignore = {}) const;
    RayHit                  SphereCast(Vec3 origin, float radius, Vec3 direction, float maxDistance, BodyHandle ignore = {}) const;
    std::vector<BodyHandle> OverlapSphere(Vec3 center, float radius) const;

    // Simulation step[cite: 12]
    void Step(float dt, int collisionSubSteps = 2);

    // Events produced during the latest simulation step[cite: 12]
    const std::vector<ContactEvent>&     GetContactEvents() const;
    const std::vector<TriggerEvent>&     GetTriggerEvents() const;
    const std::vector<ConstraintHandle>& GetBrokenConstraints() const;

    // Debug rendering callbacks[cite: 12]
    void DebugDraw(const DebugDrawCallbacks& callbacks) const;

private:
    // Owned physics backend state[cite: 12]
    std::unique_ptr<JoltState> jolt;
};

} // namespace Engine::Physics
