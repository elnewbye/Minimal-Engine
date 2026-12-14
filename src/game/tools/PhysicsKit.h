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

    // Dimensions:
    // - Box:                size = width (X), height (Y), depth (Z)
    // - Sphere:             radius
    // - Capsule / Cylinder: radius and height
    PhysVec3       size           = { 2.0f, 2.0f, 2.0f };
    float          radius         = 1.0f;
    float          height         = 2.0f;

    float          mass           = 10.0f;
    float          friction       = 0.6f;
    float          restitution    = 0.15f;
    float          gravityScale   = 1.0f;
    float          maxLinearSpeed = 100000000.0f; // High cap for high-speed / space scale
    bool           isSensor       = false;          // true = trigger with no solid collision
    uint32_t       ownerId        = 0;              // Optional external link without coupling types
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

// Generic physics world lifecycle
// Initializes PhysicsKit and configures vertical gravity.
void PhysicsKit_Init(float gravityY = -18.0f);
// Destroys all tracked physics bodies and resets body IDs.
void PhysicsKit_Clear();
// Shuts down PhysicsKit and releases owned physics world resources.
void PhysicsKit_Shutdown();

// Create / destroy bodies
// Creates a primitive physics body from desc and returns its ID, or 0 on failure.
uint32_t PhysicsKit_CreateBody(const PhysBodyDesc &desc);
// Creates a static triangle mesh physics body from vertex and index buffers.
uint32_t PhysicsKit_CreateMeshBody(
    const PhysBodyDesc &desc,
    const float *vertices,
    size_t vertexCount,
    const uint32_t *indices,
    size_t indexCount,
    bool allowBoxFallback = true   // false: returns 0 if the mesh cannot be created
);
// Destroys the physics body matching bodyId, returning true if found.
bool     PhysicsKit_DestroyBody(uint32_t bodyId);
// Enables or disables a physics body by ID.
bool     PhysicsKit_SetActive(uint32_t bodyId, bool active);

// Transform and motion
// Sets world position and Euler rotation (in degrees) for a physics body.
bool     PhysicsKit_SetTransform(uint32_t bodyId, PhysVec3 pos, PhysVec3 rotDeg);
// Gets world position and Euler rotation (in degrees) for a physics body.
bool     PhysicsKit_GetTransform(uint32_t bodyId, PhysVec3 &outPos, PhysVec3 &outRotDeg);
// Copies the body descriptor for bodyId into outDesc.
bool     PhysicsKit_GetBodyDesc(uint32_t bodyId, PhysBodyDesc &outDesc);
// Sets linear velocity for a non-static physics body.
bool     PhysicsKit_SetLinearVelocity(uint32_t bodyId, PhysVec3 vel);
// Gets linear velocity for a physics body.
bool     PhysicsKit_GetLinearVelocity(uint32_t bodyId, PhysVec3 &outVel);

// Forces and impulses (for dynamic bodies)
// Applies an instantaneous linear impulse to a dynamic body.
bool     PhysicsKit_ApplyImpulse(uint32_t bodyId, PhysVec3 impulse);
// Applies a continuous force to a dynamic body.
bool     PhysicsKit_ApplyForce(uint32_t bodyId, PhysVec3 force);

// Spatial queries
// Casts a ray from origin along dir up to maxDist and returns hit details.
PhysRaycastHit PhysicsKit_Raycast(PhysVec3 origin, PhysVec3 dir, float maxDist);
// Checks if a 3D point lies inside an active sensor volume and outputs its ownerId.
bool           PhysicsKit_PointInSensor(PhysVec3 point, uint32_t &outOwnerId);

// Simulation stepping
// Advances the physics simulation by dt and syncs dynamic body states.
void PhysicsKit_Step(float dt);

// Optimizes the broad-phase structure; call after creating lots of static geometry (levels, meshes).
void PhysicsKit_OptimizeBroadPhase();

// Returns the number of tracked physics bodies.
size_t               PhysicsKit_Count();
// Returns a pointer to the state at index, or nullptr if out of bounds.
const PhysBodyState *PhysicsKit_Get(size_t index);

#endif
