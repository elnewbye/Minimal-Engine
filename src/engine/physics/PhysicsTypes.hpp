#pragma once
#include "../core/MathTypes.hpp"
#include <vector>
#include <cstdint>

namespace Engine::Physics {

// Physical surface properties for mass, friction, bounce, and audio/VFX tags.
struct PhysicsMaterial {
    float      density     = 1000.0f; // kg/m^3 (auto-computes mass/inertia if mass <= 0)
    float      friction    = 0.5f;
    float      restitution = 0.3f;
    SurfaceTag surfaceTag  = 0;       // Acoustic/visual ID for AudioEngine and VFX
};

// Broad-phase collision layers for filtering interactions.
enum class CollisionLayer : uint8_t {
    Static  = 0, // Level, terrain, fixed stations
    Dynamic = 1, // Props, ships, vehicles, characters
    Debris  = 2, // Fragments colliding with world but not each other
    Sensor  = 3  // Trigger volumes (atmospheres, acoustic zones, gravity)
};

// Controls how a rigid body moves and responds to forces.
enum class MotionType : uint8_t {
    Static,    // Immovable (infinite mass)
    Kinematic, // Moved by code/rails (pushes dynamics without being pushed)
    Dynamic    // Simulated 100% by Jolt
};

// Available collision geometry types.
enum class ShapeType : uint8_t {
    Sphere,
    Box,
    Capsule,
    Cylinder,
    ConvexHull,
    TriangleMesh, // Static bodies only
    Compound      // Multiple sub-shapes in a single rigid body
};

// Defines a child shape and its local offset inside a compound shape.
struct SubShapeDesc {
    ShapeType type         = ShapeType::Box;
    Vec3      halfExtents  = { 0.5f, 0.5f, 0.5f }; // Box (half), Sphere (x=r), Capsule/Cyl (x=r, y=halfH)
    float     convexRadius = 0.05f;
    Vec3      localPos     = { 0.0f, 0.0f, 0.0f };
    Quat      localRot     = Quat::Identity();
};

// Describes collision geometry parameters, mesh buffers, or sub-shapes.
struct ShapeDesc {
    ShapeType type         = ShapeType::Sphere;
    Vec3      halfExtents  = { 0.5f, 0.5f, 0.5f }; // Box: half-size | Sphere: x=r | Capsule/Cyl: x=r, y=halfH
    float     convexRadius = 0.05f;

    // For ConvexHull or TriangleMesh
    const Vec3*     vertices    = nullptr;
    size_t          vertexCount = 0;
    const uint32_t* indices     = nullptr;
    size_t          indexCount  = 0;

    // For CompoundShape
    std::vector<SubShapeDesc> subShapes;
};

// Full configuration used to spawn a physics body.
struct BodyDesc {
    ShapeDesc      shape;
    Transform      transform;
    MotionType     motionType       = MotionType::Dynamic;
    CollisionLayer layer            = CollisionLayer::Dynamic;
    MaterialID     material         = 0;
    float          mass             = 0.0f;    // <= 0 computes real mass using material density
    float          linearDamping    = 0.0f;
    float          angularDamping   = 0.05f;
    float          maxLinearSpeed   = 5000.0f;
    bool           useCCD           = false;   // Anti-tunneling LinearCast for fast objects
    bool           isSensor         = false;   // Trigger without physical response
    bool           useGlobalGravity = true;
    uint64_t       userData         = 0;       // Game/scene EntityID
};

// Supported joint/constraint types connecting two bodies.
enum class ConstraintType : uint8_t {
    Fixed,    // Rigid weld (breakable on impact)
    Hinge,    // Hinge (doors, wheels, turrets)
    Slider,   // Linear piston (hatches, suspensions)
    Distance  // Rope / spring
};

// Parameters and limits for creating a constraint between two bodies.
struct ConstraintDesc {
    ConstraintType type          = ConstraintType::Fixed;
    BodyHandle     bodyA;
    BodyHandle     bodyB;
    Vec3           anchorA       = { 0, 0, 0 }; // In world space
    Vec3           anchorB       = { 0, 0, 0 };
    Vec3           axis          = { 0, 1, 0 }; // Axis for Hinge / Slider
    float          minLimit      = 0.0f;
    float          maxLimit      = 0.0f;
    float          springFreq    = 0.0f;        // > 0 enables spring behavior
    float          springDamping = 0.0f;
    float          breakForce    = 0.0f;        // > 0 breaks joint if exceeded (Source/RDR2 style)
};

// Configuration for a virtual character controller (FPS / third-person).
struct CharacterDesc {
    Vec3       position         = { 0, 0, 0 };
    Quat       rotation         = Quat::Identity();
    float      radius           = 0.4f;
    float      height           = 1.8f;
    float      mass             = 80.0f;
    float      maxSlopeAngleDeg = 45.0f;
    float      maxStrength      = 150.0f; // Max force when pushing physics props
    float      stepUpHeight     = 0.35f;  // Auto step-up height for stairs/ledges
    Vec3       upVector         = { 0, 1, 0 };
    uint64_t   userData         = 0;
};

// Ground contact state of a virtual character.
enum class GroundState : uint8_t {
    OnGround,       // Firmly supported on walkable ground
    OnSteepGround,  // On a slope too steep (sliding)
    NotSupported,   // Touching something without support underneath
    InAir           // Airborne
};

// Detailed ground query info for a virtual character.
struct CharacterGroundInfo {
    GroundState state        = GroundState::InAir;
    Vec3        groundNormal = { 0, 1, 0 };
    Vec3        groundVel    = { 0, 0, 0 };
    BodyHandle  groundBody;
    SurfaceTag  surface      = 0;
};

// Fluid or atmospheric medium properties for buoyancy and drag.
struct BuoyancyDesc {
    Vec3  surfacePosition = { 0, 0, 0 };
    Vec3  surfaceNormal   = { 0, 1, 0 };
    float buoyancy        = 1.1f;  // > 1.0 floats, < 1.0 sinks, ~0.05 light atmosphere
    float linearDrag      = 0.5f;
    float angularDrag     = 0.5f;
    Vec3  fluidVelocity   = { 0, 0, 0 }; // Water currents or atmospheric wind
};

// Result data returned by a raycast query.
struct RayHit {
    bool       hit      = false;
    BodyHandle body;
    uint64_t   userData = 0;
    Vec3       point    = { 0, 0, 0 };
    Vec3       normal   = { 0, 1, 0 };
    float      distance = 0.0f;
    SurfaceTag surface  = 0;
};

// Lifecycle stage of a collision contact between two bodies.
enum class ContactEventType : uint8_t {
    Enter,   // Initial hit -> triggers impact sound
    Persist, // Continuous sliding -> triggers scraping sound
    Exit
};

// Collision event emitted during a physics step for audio and scripting.
struct ContactEvent {
    ContactEventType type      = ContactEventType::Enter;
    BodyHandle       bodyA;
    BodyHandle       bodyB;
    uint64_t         userDataA = 0;
    uint64_t         userDataB = 0;
    Vec3             point     = { 0, 0, 0 };
    Vec3             normal    = { 0, 1, 0 };
    float            impulse   = 0.0f; // Approach speed / magnitude
    SurfaceTag       surfaceA  = 0;
    SurfaceTag       surfaceB  = 0;
};

// Sensor enter/exit event emitted when a body crosses a trigger volume.
struct TriggerEvent {
    bool       entered         = true; // true = Enter, false = Exit
    BodyHandle sensorBody;
    BodyHandle visitorBody;
    uint64_t   sensorUserData  = 0;
    uint64_t   visitorUserData = 0;
};

// Renderer-agnostic callbacks and toggles for physics debug visualization.
struct DebugDrawCallbacks {
    void (*drawLine)(Vec3 from, Vec3 to, uint32_t rgbaColor, void* userCtx) = nullptr;
    void (*drawTriangle)(Vec3 v0, Vec3 v1, Vec3 v2, uint32_t rgbaColor, void* userCtx) = nullptr;
    void* userContext = nullptr;
    bool  drawShapes      = true;
    bool  drawConstraints = true;
    bool  drawBoundingBox = false;
};

} // namespace Engine::Physics
