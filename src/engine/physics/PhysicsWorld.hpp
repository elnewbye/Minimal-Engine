#pragma once
#include "PhysicsTypes.hpp"
#include <memory>
#include <vector>

namespace Engine::Physics {

// Forward declaration for PIMPL pattern so Jolt headers stay hidden in the implementation file.
struct JoltState;

class PhysicsWorld {
public:
    // Initializes the physics world and underlying Jolt backend.
    PhysicsWorld();
    // Cleans up all physics objects and shuts down the backend.
    ~PhysicsWorld();

    // Disable copying to prevent duplicate ownership of the underlying physics simulation.
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Sets the global gravity vector for the physics world.
    void SetGravity(Vec3 gravity);
    // Returns the current global gravity vector.
    Vec3 GetGravity() const;
    // Rebuilds broad-phase structures; call after spawning static world geometry.
    void OptimizeBroadPhase();

    // Registers a physics material and returns its assigned ID.
    MaterialID             RegisterMaterial(const PhysicsMaterial& mat);
    // Returns the material for the given ID or the default material if invalid.
    const PhysicsMaterial& GetMaterial(MaterialID id) const;

    // Creates a rigid body from a description and returns a generational handle.
    BodyHandle CreateBody(const BodyDesc& desc);
    // Removes and destroys a rigid body by handle.
    void       DestroyBody(BodyHandle handle);
    // Adds or removes a body in the simulation, or activates an active body.
    void       SetBodyActive(BodyHandle handle, bool active);
    // Returns whether a body is currently active in the simulation.
    bool       IsBodyActive(BodyHandle handle) const;
    // Destroys all bodies, constraints, characters, attractors, and pending events.
    void       ClearAll();
    // Checks whether a body handle is still valid and alive.
    bool       IsValid(BodyHandle handle) const;

    // Returns the current world transform of a body.
    Transform GetTransform(BodyHandle handle) const;
    // Sets a body's position and rotation, optionally activating it.
    void      SetTransform(BodyHandle handle, const Transform& tf, bool activate = true);
    // Moves a kinematic body toward a target transform over timestep dt.
    void      MoveKinematic(BodyHandle handle, const Transform& targetTf, float dt);

    // Returns the linear velocity of a body.
    Vec3      GetLinearVelocity(BodyHandle handle) const;
    // Sets the linear velocity of a body.
    void      SetLinearVelocity(BodyHandle handle, Vec3 vel);
    // Returns the angular velocity of a body.
    Vec3      GetAngularVelocity(BodyHandle handle) const;
    // Sets the angular velocity of a body.
    void      SetAngularVelocity(BodyHandle handle, Vec3 angVel);

    // Sets the maximum allowed linear speed for a body.
    void      SetMaxLinearSpeed(BodyHandle handle, float maxSpeed);
    // Sets the linear damping factor for a body.
    void      SetLinearDamping(BodyHandle handle, float damping);
    // Changes a body's motion type between static, kinematic, and dynamic.
    void      SetMotionType(BodyHandle handle, MotionType type);
    // Returns the custom user data associated with a body.
    uint64_t  GetUserData(BodyHandle handle) const;

    // Applies a continuous force at a body's center of mass.
    void ApplyForce(BodyHandle handle, Vec3 force);
    // Applies a continuous force to a body at a specific world point.
    void ApplyForceAtPoint(BodyHandle handle, Vec3 force, Vec3 worldPoint);
    // Applies a continuous torque to a body.
    void ApplyTorque(BodyHandle handle, Vec3 torque);
    // Applies an instantaneous linear impulse at a body's center of mass.
    void ApplyImpulse(BodyHandle handle, Vec3 impulse);
    // Applies an instantaneous linear impulse to a body at a specific world point.
    void ApplyImpulseAtPoint(BodyHandle handle, Vec3 impulse, Vec3 worldPoint);
    // Applies radial falloff impulses to dynamic bodies within an explosion radius.
    void ApplyExplosionImpulse(Vec3 center, float radius, float strength);
    // Applies fluid buoyancy and drag impulses to a body over timestep dt.
    bool ApplyBuoyancy(BodyHandle handle, const BuoyancyDesc& fluid, float dt);

    // Removes all point gravity attractors from the world.
    void ClearAttractors();
    // Adds a point gravitational attractor with optional softening and ignored body.
    void AddPointAttractor(Vec3 position, float gm, float softening = 5.0f, BodyHandle ignoreBody = {});

    // Creates a joint constraint between two bodies and returns a handle.
    ConstraintHandle CreateConstraint(const ConstraintDesc& desc);
    // Removes and destroys a constraint by handle.
    void             DestroyConstraint(ConstraintHandle handle);
    // Checks whether a constraint handle is still valid.
    bool             IsConstraintValid(ConstraintHandle handle) const;

    // Creates a virtual character controller and returns a handle.
    CharacterHandle     CreateCharacter(const CharacterDesc& desc);
    // Destroys a virtual character controller by handle.
    void                DestroyCharacter(CharacterHandle handle);
    // Checks whether a character handle is still valid.
    bool                IsCharacterValid(CharacterHandle handle) const;
    // Updates character movement, collisions, and jumping over timestep dt.
    void                UpdateCharacter(CharacterHandle handle, float dt, Vec3 desiredVelocity, bool jump, float jumpSpeed = 6.0f);
    // Returns the current transform of a virtual character.
    Transform           GetCharacterTransform(CharacterHandle handle) const;
    // Sets the position and rotation of a virtual character.
    void                SetCharacterTransform(CharacterHandle handle, const Transform& tf);
    // Returns the current velocity of a virtual character.
    Vec3                GetCharacterVelocity(CharacterHandle handle) const;
    // Sets the velocity of a virtual character.
    void                SetCharacterVelocity(CharacterHandle handle, Vec3 vel);
    // Returns ground contact state and surface info for a virtual character.
    CharacterGroundInfo GetCharacterGroundInfo(CharacterHandle handle) const;

    // Casts a ray through the world and returns the closest hit.
    RayHit                  Raycast(Vec3 origin, Vec3 direction, float maxDistance, BodyHandle ignore = {}) const;
    // Sweeps a sphere along a ray and returns the closest hit.
    RayHit                  SphereCast(Vec3 origin, float radius, Vec3 direction, float maxDistance, BodyHandle ignore = {}) const;
    // Returns handles of bodies overlapping a sphere at center with given radius.
    std::vector<BodyHandle> OverlapSphere(Vec3 center, float radius) const;

    // Advances the physics simulation by dt with the given collision sub-steps.
    void Step(float dt, int collisionSubSteps = 2);

    // Returns contact events generated during the latest simulation step.
    const std::vector<ContactEvent>&     GetContactEvents() const;
    // Returns sensor trigger events generated during the latest simulation step.
    const std::vector<TriggerEvent>&     GetTriggerEvents() const;
    // Returns handles of constraints that broke during the latest simulation step.
    const std::vector<ConstraintHandle>& GetBrokenConstraints() const;

    // Emits debug geometry through the provided rendering callbacks.
    void DebugDraw(const DebugDrawCallbacks& callbacks) const;

private:
    // Owned physics backend state.
    std::unique_ptr<JoltState> jolt;
};

} // namespace Engine::Physics
