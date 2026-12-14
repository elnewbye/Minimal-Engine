#include "PhysicsWorld.hpp"
#include <cmath>
#include <algorithm>
#include <thread>
#include <mutex>
#include <unordered_map>

// ---- Headers de Jolt Physics ----
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#if defined(JPH_DEBUG_RENDERER)
#include <Jolt/Renderer/DebugRendererSimple.h>
#endif

using namespace JPH;

namespace Engine::Physics {

static constexpr uint kMaxJoltBodies = 32768;

// ---- Helpers de conversión Engine <-> Jolt ----
// Converts an engine Vec3 to a Jolt Vec3.
static inline JPH::Vec3 toJPH(const Vec3& v)  { return JPH::Vec3(v.x, v.y, v.z); }
// Converts an engine Vec3 to a Jolt RVec3 world position.
static inline JPH::RVec3 toJPHR(const Vec3& v) { return JPH::RVec3(v.x, v.y, v.z); }
// Converts an engine quaternion to a Jolt Quat.
static inline JPH::Quat toJPH(const Quat& q)  { return JPH::Quat(q.x, q.y, q.z, q.w); }
// Converts a Jolt Vec3Arg to an engine Vec3.
static inline Vec3 toEng(JPH::Vec3Arg v) { return { v.GetX(), v.GetY(), v.GetZ() }; }
#ifdef JPH_DOUBLE_PRECISION
// Converts a Jolt RVec3Arg to a single-precision engine Vec3.
static inline Vec3 toEng(JPH::RVec3Arg v) { return { (float)v.GetX(), (float)v.GetY(), (float)v.GetZ() }; }
#endif
// Converts a Jolt QuatArg to an engine Quat.
static inline Quat toEng(JPH::QuatArg q) { return { q.GetX(), q.GetY(), q.GetZ(), q.GetW() }; }

// ---- Capas de colisión ----
namespace Layers {
    static constexpr ObjectLayer STATIC  = 0;
    static constexpr ObjectLayer DYNAMIC = 1;
    static constexpr ObjectLayer DEBRIS  = 2;
    static constexpr ObjectLayer SENSOR  = 3;
    static constexpr ObjectLayer NUM_LAYERS = 4;
}

namespace BroadPhaseLayers {
    static constexpr BroadPhaseLayer NON_MOVING(0);
    static constexpr BroadPhaseLayer MOVING(1);
    static constexpr uint NUM_LAYERS = 2;
}

class BPLayerInterfaceImpl final : public BroadPhaseLayerInterface {
public:
    // Initializes the mapping from object layers to broad-phase layers.
    BPLayerInterfaceImpl() {
        mMap[Layers::STATIC]  = BroadPhaseLayers::NON_MOVING;
        mMap[Layers::DYNAMIC] = BroadPhaseLayers::MOVING;
        mMap[Layers::DEBRIS]  = BroadPhaseLayers::MOVING;
        mMap[Layers::SENSOR]  = BroadPhaseLayers::MOVING;
    }
    // Returns the total number of broad-phase layers.
    uint GetNumBroadPhaseLayers() const override { return BroadPhaseLayers::NUM_LAYERS; }
    // Maps an object layer index to its corresponding broad-phase layer.
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer inLayer) const override { return mMap[inLayer]; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    // Returns the debug name of a broad-phase layer.
    const char* GetBroadPhaseLayerName(BroadPhaseLayer inLayer) const override {
        return inLayer == BroadPhaseLayers::NON_MOVING ? "NON_MOVING" : "MOVING";
    }
#endif
private:
    BroadPhaseLayer mMap[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl : public ObjectVsBroadPhaseLayerFilter {
public:
    // Checks whether an object layer should test collisions against a broad-phase layer.
    bool ShouldCollide(ObjectLayer inLayer1, BroadPhaseLayer inLayer2) const override {
        if (inLayer1 == Layers::STATIC) return inLayer2 == BroadPhaseLayers::MOVING;
        return true;
    }
};

class ObjectLayerPairFilterImpl : public ObjectLayerPairFilter {
public:
    // Determines whether two object layers are allowed to collide.
    bool ShouldCollide(ObjectLayer inObject1, ObjectLayer inObject2) const override {
        switch (inObject1) {
            case Layers::STATIC:  return inObject2 == Layers::DYNAMIC || inObject2 == Layers::DEBRIS;
            case Layers::DYNAMIC: return true;
            case Layers::DEBRIS:  return inObject2 == Layers::STATIC || inObject2 == Layers::DYNAMIC;
            case Layers::SENSOR:  return inObject2 == Layers::DYNAMIC;
            default:              return false;
        }
    }
};

// ---- Estructuras internas de slots generacionales ----
struct BodySlot {
    uint32_t   generation       = 1;
    bool       alive            = false;
    BodyID     joltId;
    MaterialID material         = 0;
    uint64_t   userData         = 0;
    bool       useGlobalGravity = true;
};

struct ConstraintSlot {
    uint32_t             generation = 1;
    bool                 alive      = false;
    Ref<Constraint>      constraint;
    float                breakForce = 0.0f;
};

struct CharacterSlot {
    uint32_t              generation = 1;
    bool                  alive      = false;
    Ref<CharacterVirtual> character;
    uint64_t              userData   = 0;
    Vec3                  upVector   = { 0, 1, 0 };
};

struct PointAttractor {
    Vec3       position;
    float      gm;
    float      softeningSq;
    BodyHandle ignore;
};

// ---- ContactListener multihilo con cola segura ----
class EngineContactListener final : public ContactListener {
public:
    std::mutex                eventMutex;
    std::vector<ContactEvent> pendingContacts;
    std::vector<TriggerEvent> pendingTriggers;

    const std::vector<BodySlot>*         bodySlots = nullptr;
    const std::vector<uint32_t>*         joltIdxToSlot = nullptr;
    const std::vector<PhysicsMaterial>*  materials = nullptr;

    // Resolves a Jolt BodyID to an engine BodyHandle, userData, and surface tag.
    BodyHandle LookupHandle(BodyID id, uint64_t& outUserData, SurfaceTag& outSurface) const {
        outUserData = 0;
        outSurface  = 0;
        uint32_t jIdx = id.GetIndex();
        if (!joltIdxToSlot || jIdx >= joltIdxToSlot->size()) return {};
        uint32_t slotIdx = (*joltIdxToSlot)[jIdx];
        if (!bodySlots || slotIdx >= bodySlots->size()) return {};
        const BodySlot& slot = (*bodySlots)[slotIdx];
        if (!slot.alive || slot.joltId != id) return {};
        outUserData = slot.userData;
        if (materials && slot.material < materials->size()) {
            outSurface = (*materials)[slot.material].surfaceTag;
        }
        return { slotIdx, slot.generation };
    }

    // Accepts all contacts between a colliding pair of bodies.
    ValidateResult OnContactValidate(const JPH::Body&, const JPH::Body&, RVec3Arg, const CollideShapeResult&) override {
        return ValidateResult::AcceptAllContactsForThisBodyPair;
    }

    // Queues a trigger event or initial contact event when two bodies first touch.
    void OnContactAdded(const JPH::Body& inBody1, const JPH::Body& inBody2,
                        const ContactManifold& inManifold, ContactSettings&) override {
        uint64_t udA = 0, udB = 0;
        SurfaceTag surfA = 0, surfB = 0;
        BodyHandle hA = LookupHandle(inBody1.GetID(), udA, surfA);
        BodyHandle hB = LookupHandle(inBody2.GetID(), udB, surfB);

        if (inBody1.IsSensor() || inBody2.IsSensor()) {
            TriggerEvent te;
            te.entered         = true;
            te.sensorBody      = inBody1.IsSensor() ? hA : hB;
            te.visitorBody     = inBody1.IsSensor() ? hB : hA;
            te.sensorUserData  = inBody1.IsSensor() ? udA : udB;
            te.visitorUserData = inBody1.IsSensor() ? udB : udA;
            std::lock_guard<std::mutex> lock(eventMutex);
            pendingTriggers.push_back(te);
            return;
        }

        JPH::Vec3 relVel = inBody1.GetLinearVelocity() - inBody2.GetLinearVelocity();
        float approach = std::abs(relVel.Dot(inManifold.mWorldSpaceNormal));

        ContactEvent ce;
        ce.type      = ContactEventType::Enter;
        ce.bodyA     = hA;
        ce.bodyB     = hB;
        ce.userDataA = udA;
        ce.userDataB = udB;
        ce.point     = toEng(inManifold.GetWorldSpaceContactPointOn1(0));
        ce.normal    = toEng(inManifold.mWorldSpaceNormal);
        ce.impulse   = approach;
        ce.surfaceA  = surfA;
        ce.surfaceB  = surfB;

        std::lock_guard<std::mutex> lock(eventMutex);
        pendingContacts.push_back(ce);
    }

    // Queues a persistent sliding contact event when tangential speed exceeds threshold.
    void OnContactPersisted(const JPH::Body& inBody1, const JPH::Body& inBody2,
                            const ContactManifold& inManifold, ContactSettings&) override {
        if (inBody1.IsSensor() || inBody2.IsSensor()) return;

        JPH::Vec3 relVel = inBody1.GetLinearVelocity() - inBody2.GetLinearVelocity();
        JPH::Vec3 tangentVel = relVel - inManifold.mWorldSpaceNormal * relVel.Dot(inManifold.mWorldSpaceNormal);
        float slideSpeed = tangentVel.Length();
        if (slideSpeed < 0.25f) return;

        uint64_t udA = 0, udB = 0;
        SurfaceTag surfA = 0, surfB = 0;
        BodyHandle hA = LookupHandle(inBody1.GetID(), udA, surfA);
        BodyHandle hB = LookupHandle(inBody2.GetID(), udB, surfB);

        ContactEvent ce;
        ce.type      = ContactEventType::Persist;
        ce.bodyA     = hA;
        ce.bodyB     = hB;
        ce.userDataA = udA;
        ce.userDataB = udB;
        ce.point     = toEng(inManifold.GetWorldSpaceContactPointOn1(0));
        ce.normal    = toEng(inManifold.mWorldSpaceNormal);
        ce.impulse   = slideSpeed;
        ce.surfaceA  = surfA;
        ce.surfaceB  = surfB;

        std::lock_guard<std::mutex> lock(eventMutex);
        pendingContacts.push_back(ce);
    }

    // Queues an exit contact event when two bodies separate.
    void OnContactRemoved(const SubShapeIDPair& inSubShapePair) override {
        uint64_t udA = 0, udB = 0;
        SurfaceTag surfA = 0, surfB = 0;
        BodyHandle hA = LookupHandle(inSubShapePair.GetBody1ID(), udA, surfA);
        BodyHandle hB = LookupHandle(inSubShapePair.GetBody2ID(), udB, surfB);

        ContactEvent ce;
        ce.type      = ContactEventType::Exit;
        ce.bodyA     = hA;
        ce.bodyB     = hB;
        ce.userDataA = udA;
        ce.userDataB = udB;
        ce.surfaceA  = surfA;
        ce.surfaceB  = surfB;

        std::lock_guard<std::mutex> lock(eventMutex);
        pendingContacts.push_back(ce);
    }
};

// ---- Filtro para ignorar un cuerpo específico en Raycast / SphereCast ----
class IgnoreSingleBodyFilter final : public BodyFilter {
public:
    BodyID ignored;
    // Stores the body ID to exclude from collision queries.
    explicit IgnoreSingleBodyFilter(BodyID id) : ignored(id) {}
    // Returns true for all bodies except the ignored one.
    bool ShouldCollide(const BodyID& inBodyID) const override {
        return inBodyID != ignored;
    }
};

// ---- Estado PIMPL completo ----
struct JoltState {
    static inline std::atomic<int> sInstanceCount{ 0 };

    std::unique_ptr<TempAllocatorImpl>   tempAllocator;
    std::unique_ptr<JobSystemThreadPool> jobSystem;
    BPLayerInterfaceImpl                 bpLayerInterface;
    ObjectVsBroadPhaseLayerFilterImpl    objVsBpFilter;
    ObjectLayerPairFilterImpl            objPairFilter;
    EngineContactListener                contactListener;
    PhysicsSystem                        system;

    Vec3 globalGravity = { 0.0f, -9.81f, 0.0f };

    std::vector<PhysicsMaterial> materials;

    std::vector<BodySlot>        bodySlots;
    std::vector<uint32_t>        freeBodySlots;
    std::vector<uint32_t>        joltIdxToSlot;

    std::vector<ConstraintSlot>  constraintSlots;
    std::vector<uint32_t>        freeConstraintSlots;

    std::vector<CharacterSlot>   characterSlots;
    std::vector<uint32_t>        freeCharacterSlots;

    std::vector<PointAttractor>  attractors;

    std::vector<ContactEvent>     frameContactEvents;
    std::vector<TriggerEvent>     frameTriggerEvents;
    std::vector<ConstraintHandle> frameBrokenConstraints;
};

// ---- Construcción de formas de Jolt desde ShapeDesc ----
// Builds a non-compound Jolt collision shape from geometry parameters.
static ShapeRefC BuildSingleShape(ShapeType type, Vec3 halfExtents, float convexRadius,
                                  const Vec3* vertices, size_t vertexCount,
                                  const uint32_t* indices, size_t indexCount) {
    switch (type) {
        case ShapeType::Sphere: {
            float r = std::max(0.001f, halfExtents.x);
            return new SphereShape(r);
        }
        case ShapeType::Box: {
            JPH::Vec3 he(std::max(0.001f, halfExtents.x),
                         std::max(0.001f, halfExtents.y),
                         std::max(0.001f, halfExtents.z));
            float cr = std::min({ convexRadius, he.GetX() * 0.5f, he.GetY() * 0.5f, he.GetZ() * 0.5f });
            return new BoxShape(he, std::max(0.0f, cr));
        }
        case ShapeType::Capsule: {
            float r  = std::max(0.001f, halfExtents.x);
            float hh = std::max(0.001f, halfExtents.y);
            return new CapsuleShape(hh, r);
        }
        case ShapeType::Cylinder: {
            float r  = std::max(0.001f, halfExtents.x);
            float hh = std::max(0.001f, halfExtents.y);
            float cr = std::min({ convexRadius, r * 0.5f, hh * 0.5f });
            return new CylinderShape(hh, r, std::max(0.0f, cr));
        }
        case ShapeType::ConvexHull: {
            if (!vertices || vertexCount < 4) return nullptr;
            Array<JPH::Vec3> pts;
            pts.reserve(vertexCount);
            for (size_t i = 0; i < vertexCount; ++i) pts.push_back(toJPH(vertices[i]));
            ConvexHullShapeSettings settings(pts, convexRadius);
            ShapeSettings::ShapeResult res = settings.Create();
            return res.IsValid() ? res.Get() : nullptr;
        }
        case ShapeType::TriangleMesh: {
            if (!vertices || vertexCount < 3 || !indices || indexCount < 3) return nullptr;
            VertexList vList;
            vList.reserve(vertexCount);
            for (size_t i = 0; i < vertexCount; ++i) {
                vList.push_back(Float3(vertices[i].x, vertices[i].y, vertices[i].z));
            }
            IndexedTriangleList tList;
            tList.reserve(indexCount / 3);
            for (size_t i = 0; i + 2 < indexCount; i += 3) {
                tList.push_back(IndexedTriangle(indices[i], indices[i + 1], indices[i + 2]));
            }
            MeshShapeSettings settings(vList, tList);
            ShapeSettings::ShapeResult res = settings.Create();
            return res.IsValid() ? res.Get() : nullptr;
        }
        default:
            return nullptr;
    }
}

// Builds a Jolt shape from a ShapeDesc, including compound sub-shapes.
static ShapeRefC BuildShape(const ShapeDesc& desc) {
    if (desc.type == ShapeType::Compound) {
        if (desc.subShapes.empty()) return nullptr;
        StaticCompoundShapeSettings compSettings;
        for (const auto& sub : desc.subShapes) {
            ShapeRefC subShape = BuildSingleShape(sub.type, sub.halfExtents, sub.convexRadius, nullptr, 0, nullptr, 0);
            if (subShape) {
                compSettings.AddShape(toJPH(sub.localPos), toJPH(sub.localRot), subShape);
            }
        }
        ShapeSettings::ShapeResult res = compSettings.Create();
        return res.IsValid() ? res.Get() : nullptr;
    }
    return BuildSingleShape(desc.type, desc.halfExtents, desc.convexRadius,
                            desc.vertices, desc.vertexCount, desc.indices, desc.indexCount);
}

// ---------------------------------------------------------------
// Ciclo de vida de PhysicsWorld
// ---------------------------------------------------------------

// Initializes Jolt globals (on first instance), allocator, job system, physics world, and default material.
PhysicsWorld::PhysicsWorld() : jolt(std::make_unique<JoltState>()) {
    if (JoltState::sInstanceCount.fetch_add(1) == 0) {
        RegisterDefaultAllocator();
        Factory::sInstance = new Factory();
        RegisterTypes();
    }

    jolt->tempAllocator = std::make_unique<TempAllocatorImpl>(32 * 1024 * 1024);
    int threads = std::max(1, (int)std::thread::hardware_concurrency() - 1);
    jolt->jobSystem = std::make_unique<JobSystemThreadPool>(cMaxPhysicsJobs, cMaxPhysicsBarriers, threads);

    const uint cNumBodyMutexes = 0;
    const uint cMaxBodyPairs = 65536;
    const uint cMaxContactConstraints = 20480;

    jolt->system.Init(kMaxJoltBodies, cNumBodyMutexes, cMaxBodyPairs, cMaxContactConstraints,
                      jolt->bpLayerInterface, jolt->objVsBpFilter, jolt->objPairFilter);
    jolt->system.SetGravity(toJPH(jolt->globalGravity));

    jolt->joltIdxToSlot.resize(kMaxJoltBodies, UINT32_MAX);
    jolt->contactListener.bodySlots     = &jolt->bodySlots;
    jolt->contactListener.joltIdxToSlot = &jolt->joltIdxToSlot;
    jolt->contactListener.materials     = &jolt->materials;
    jolt->system.SetContactListener(&jolt->contactListener);

    RegisterMaterial(PhysicsMaterial{});
}

// Clears all physics objects and tears down Jolt when the last world instance is destroyed.
PhysicsWorld::~PhysicsWorld() {
    ClearAll();
    jolt.reset();

    if (JoltState::sInstanceCount.fetch_sub(1) == 1) {
        UnregisterTypes();
        delete Factory::sInstance;
        Factory::sInstance = nullptr;
    }
}

// Sets the world's global gravity vector.
void PhysicsWorld::SetGravity(Vec3 gravity) {
    jolt->globalGravity = gravity;
    jolt->system.SetGravity(toJPH(gravity));
}

// Returns the world's current global gravity vector.
Vec3 PhysicsWorld::GetGravity() const {
    return jolt->globalGravity;
}

// Optimizes the Jolt broad-phase acceleration structure.
void PhysicsWorld::OptimizeBroadPhase() {
    jolt->system.OptimizeBroadPhase();
}

// ---------------------------------------------------------------
// Materiales
// ---------------------------------------------------------------

// Registers a physics material and returns its assigned MaterialID.
MaterialID PhysicsWorld::RegisterMaterial(const PhysicsMaterial& mat) {
    MaterialID id = (MaterialID)jolt->materials.size();
    jolt->materials.push_back(mat);
    return id;
}

// Returns the material for the given ID or the default material if out of range.
const PhysicsMaterial& PhysicsWorld::GetMaterial(MaterialID id) const {
    if (id < jolt->materials.size()) return jolt->materials[id];
    return jolt->materials[0];
}

// ---------------------------------------------------------------
// Cuerpos Rígidos
// ---------------------------------------------------------------

// Creates and adds a rigid body to Jolt and returns a generational BodyHandle.
BodyHandle PhysicsWorld::CreateBody(const BodyDesc& desc) {
    ShapeRefC shape = BuildShape(desc.shape);
    if (!shape) return {};

    EMotionType jMotion = EMotionType::Dynamic;
    if (desc.motionType == MotionType::Static)    jMotion = EMotionType::Static;
    if (desc.motionType == MotionType::Kinematic) jMotion = EMotionType::Kinematic;

    ObjectLayer jLayer = Layers::DYNAMIC;
    if (desc.isSensor)                               jLayer = Layers::SENSOR;
    else if (desc.layer == CollisionLayer::Static)   jLayer = Layers::STATIC;
    else if (desc.layer == CollisionLayer::Debris)   jLayer = Layers::DEBRIS;

    const PhysicsMaterial& mat = GetMaterial(desc.material);

    BodyCreationSettings settings(shape, toJPHR(desc.transform.position), toJPH(desc.transform.rotation), jMotion, jLayer);
    settings.mFriction          = mat.friction;
    settings.mRestitution       = mat.restitution;
    settings.mLinearDamping     = desc.linearDamping;
    settings.mAngularDamping    = desc.angularDamping;
    settings.mMaxLinearVelocity = desc.maxLinearSpeed;
    settings.mIsSensor          = desc.isSensor;
    settings.mGravityFactor     = desc.useGlobalGravity ? 1.0f : 0.0f;
    settings.mMotionQuality     = (desc.useCCD && jMotion == EMotionType::Dynamic)
                                  ? EMotionQuality::LinearCast : EMotionQuality::Discrete;
    settings.mEnhancedInternalEdgeRemoval = true;

    if (jMotion == EMotionType::Dynamic) {
        if (desc.mass > 0.0f) {
            settings.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = desc.mass;
        } else {
            MassProperties mp = shape->GetMassProperties();
            float autoMass = std::max(0.01f, mp.mMass * mat.density);
            settings.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = autoMass;
        }
    }

    auto& bi = jolt->system.GetBodyInterface();
    EActivation act = (jMotion == EMotionType::Static) ? EActivation::DontActivate : EActivation::Activate;
    BodyID jid = bi.CreateAndAddBody(settings, act);
    if (jid.IsInvalid()) return {};

    uint32_t slotIdx;
    if (!jolt->freeBodySlots.empty()) {
        slotIdx = jolt->freeBodySlots.back();
        jolt->freeBodySlots.pop_back();
    } else {
        slotIdx = (uint32_t)jolt->bodySlots.size();
        jolt->bodySlots.emplace_back();
    }

    BodySlot& slot        = jolt->bodySlots[slotIdx];
    slot.alive            = true;
    slot.joltId           = jid;
    slot.material         = desc.material;
    slot.userData         = desc.userData;
    slot.useGlobalGravity = desc.useGlobalGravity;

    if (jid.GetIndex() < jolt->joltIdxToSlot.size()) {
        jolt->joltIdxToSlot[jid.GetIndex()] = slotIdx;
    }

    return { slotIdx, slot.generation };
}

// Removes, destroys, and recycles a body handle if it is valid.
void PhysicsWorld::DestroyBody(BodyHandle handle) {
    if (!IsValid(handle)) return;
    BodySlot& slot = jolt->bodySlots[handle.index];
    BodyID jid = slot.joltId;

    if (jid.GetIndex() < jolt->joltIdxToSlot.size()) {
        jolt->joltIdxToSlot[jid.GetIndex()] = UINT32_MAX;
    }

    auto& bi = jolt->system.GetBodyInterface();
    if (bi.IsAdded(jid)) bi.RemoveBody(jid);
    bi.DestroyBody(jid);

    slot.alive = false;
    slot.joltId = BodyID();
    slot.generation++;
    jolt->freeBodySlots.push_back(handle.index);
}

// Adds or removes a body in the simulation, or activates/deactivates it.
void PhysicsWorld::SetBodyActive(BodyHandle handle, bool active) {
    if (!IsValid(handle)) return;
    const BodySlot& slot = jolt->bodySlots[handle.index];
    auto& bi = jolt->system.GetBodyInterface();

    if (active) {
        if (!bi.IsAdded(slot.joltId)) {
            EActivation act = (bi.GetMotionType(slot.joltId) == EMotionType::Static)
                                ? EActivation::DontActivate
                                : EActivation::Activate;
            bi.AddBody(slot.joltId, act);
        } else if (bi.GetMotionType(slot.joltId) != EMotionType::Static) {
            bi.ActivateBody(slot.joltId);
        }
    } else {
        if (bi.IsAdded(slot.joltId)) {
            bi.RemoveBody(slot.joltId);
        }
    }
}

// Returns whether a valid body is currently added to the physics world.
bool PhysicsWorld::IsBodyActive(BodyHandle handle) const {
    if (!IsValid(handle)) return false;
    const BodySlot& slot = jolt->bodySlots[handle.index];
    return jolt->system.GetBodyInterface().IsAdded(slot.joltId);
}

// Removes all constraints, characters, bodies, attractors, and queued frame events.
void PhysicsWorld::ClearAll() {
    if (!jolt) return;

    for (auto& cs : jolt->constraintSlots) {
        if (cs.alive && cs.constraint) {
            jolt->system.RemoveConstraint(cs.constraint);
            cs.constraint = nullptr;
            cs.alive = false;
            cs.generation++;
        }
    }
    jolt->freeConstraintSlots.clear();

    for (auto& ch : jolt->characterSlots) {
        if (ch.alive) {
            ch.character = nullptr;
            ch.alive = false;
            ch.generation++;
        }
    }
    jolt->freeCharacterSlots.clear();

    // Borrado por lotes: mucho mas rapido que RemoveBody/DestroyBody uno a uno.
    auto& bi = jolt->system.GetBodyInterface();
    std::vector<BodyID> toRemove;
    std::vector<BodyID> toDestroy;
    toRemove.reserve(jolt->bodySlots.size());
    toDestroy.reserve(jolt->bodySlots.size());
    for (uint32_t i = 0; i < (uint32_t)jolt->bodySlots.size(); ++i) {
        BodySlot& slot = jolt->bodySlots[i];
        if (slot.alive && !slot.joltId.IsInvalid()) {
            if (bi.IsAdded(slot.joltId)) toRemove.push_back(slot.joltId);
            toDestroy.push_back(slot.joltId);
            slot.alive = false;
            slot.joltId = BodyID();
            slot.generation++;
        }
    }
    if (!toRemove.empty())  bi.RemoveBodies(toRemove.data(),  (int)toRemove.size());
    if (!toDestroy.empty()) bi.DestroyBodies(toDestroy.data(), (int)toDestroy.size());
    std::fill(jolt->joltIdxToSlot.begin(), jolt->joltIdxToSlot.end(), UINT32_MAX);
    jolt->freeBodySlots.clear();
    for (uint32_t i = 0; i < (uint32_t)jolt->bodySlots.size(); ++i) {
        jolt->freeBodySlots.push_back(i);
    }

    jolt->attractors.clear();
    jolt->frameContactEvents.clear();
    jolt->frameTriggerEvents.clear();
    jolt->frameBrokenConstraints.clear();
}

// Checks whether a BodyHandle refers to a live slot with matching generation.
bool PhysicsWorld::IsValid(BodyHandle handle) const {
    if (!handle.IsValid() || handle.index >= jolt->bodySlots.size()) return false;
    const BodySlot& slot = jolt->bodySlots[handle.index];
    return slot.alive && slot.generation == handle.generation && !slot.joltId.IsInvalid();
}

// ---------------------------------------------------------------
// Transformaciones y Velocidades
// ---------------------------------------------------------------

// Returns the current position and rotation transform of a body.
Transform PhysicsWorld::GetTransform(BodyHandle handle) const {
    if (!IsValid(handle)) return {};
    auto& bi = jolt->system.GetBodyInterface();
    RVec3 pos;
    JPH::Quat rot;
    bi.GetPositionAndRotation(jolt->bodySlots[handle.index].joltId, pos, rot);
    return { toEng(pos), toEng(rot) };
}

// Sets a body's position and rotation, optionally activating it.
void PhysicsWorld::SetTransform(BodyHandle handle, const Transform& tf, bool activate) {
    if (!IsValid(handle)) return;
    auto& bi = jolt->system.GetBodyInterface();
    bi.SetPositionAndRotation(jolt->bodySlots[handle.index].joltId,
                              toJPHR(tf.position), toJPH(tf.rotation),
                              activate ? EActivation::Activate : EActivation::DontActivate);
}

// Smoothly moves a kinematic body toward a target transform over timestep dt.
void PhysicsWorld::MoveKinematic(BodyHandle handle, const Transform& targetTf, float dt) {
    if (!IsValid(handle) || dt <= 0.0f) return;
    auto& bi = jolt->system.GetBodyInterface();
    bi.MoveKinematic(jolt->bodySlots[handle.index].joltId, toJPHR(targetTf.position), toJPH(targetTf.rotation), dt);
}

// Returns the linear velocity of a body.
Vec3 PhysicsWorld::GetLinearVelocity(BodyHandle handle) const {
    if (!IsValid(handle)) return {};
    return toEng(jolt->system.GetBodyInterface().GetLinearVelocity(jolt->bodySlots[handle.index].joltId));
}

// Sets the linear velocity of a body.
void PhysicsWorld::SetLinearVelocity(BodyHandle handle, Vec3 vel) {
    if (!IsValid(handle)) return;
    jolt->system.GetBodyInterface().SetLinearVelocity(jolt->bodySlots[handle.index].joltId, toJPH(vel));
}

// Returns the angular velocity of a body.
Vec3 PhysicsWorld::GetAngularVelocity(BodyHandle handle) const {
    if (!IsValid(handle)) return {};
    return toEng(jolt->system.GetBodyInterface().GetAngularVelocity(jolt->bodySlots[handle.index].joltId));
}

// Sets the angular velocity of a body.
void PhysicsWorld::SetAngularVelocity(BodyHandle handle, Vec3 angVel) {
    if (!IsValid(handle)) return;
    jolt->system.GetBodyInterface().SetAngularVelocity(jolt->bodySlots[handle.index].joltId, toJPH(angVel));
}

// Sets the maximum allowed linear speed for a body.
void PhysicsWorld::SetMaxLinearSpeed(BodyHandle handle, float maxSpeed) {
    if (!IsValid(handle)) return;
    jolt->system.GetBodyInterface().SetMaxLinearVelocity(jolt->bodySlots[handle.index].joltId, maxSpeed);
}

// Sets the linear damping factor on a body's motion properties.
void PhysicsWorld::SetLinearDamping(BodyHandle handle, float damping) {
    if (!IsValid(handle)) return;
    BodyLockWrite lock(jolt->system.GetBodyLockInterface(), jolt->bodySlots[handle.index].joltId);
    if (lock.Succeeded() && lock.GetBody().GetMotionProperties()) {
        lock.GetBody().GetMotionProperties()->SetLinearDamping(damping);
    }
}

// Changes a body's motion type and activates it.
void PhysicsWorld::SetMotionType(BodyHandle handle, MotionType type) {
    if (!IsValid(handle)) return;
    EMotionType jm = EMotionType::Dynamic;
    if (type == MotionType::Static)    jm = EMotionType::Static;
    if (type == MotionType::Kinematic) jm = EMotionType::Kinematic;
    jolt->system.GetBodyInterface().SetMotionType(jolt->bodySlots[handle.index].joltId, jm, EActivation::Activate);
}

// Returns the custom userData associated with a body.
uint64_t PhysicsWorld::GetUserData(BodyHandle handle) const {
    if (!IsValid(handle)) return 0;
    return jolt->bodySlots[handle.index].userData;
}

// ---------------------------------------------------------------
// Fuerzas, Impulsos y Flotabilidad
// ---------------------------------------------------------------

// Applies a continuous force at the center of mass of a body.
void PhysicsWorld::ApplyForce(BodyHandle handle, Vec3 force) {
    if (!IsValid(handle) || force.LengthSq() <= 1e-8f) return;
    jolt->system.GetBodyInterface().AddForce(jolt->bodySlots[handle.index].joltId, toJPH(force));
}

// Applies a continuous force to a body at a world-space point.
void PhysicsWorld::ApplyForceAtPoint(BodyHandle handle, Vec3 force, Vec3 worldPoint) {
    if (!IsValid(handle) || force.LengthSq() <= 1e-8f) return;
    jolt->system.GetBodyInterface().AddForce(jolt->bodySlots[handle.index].joltId, toJPH(force), toJPHR(worldPoint));
}

// Applies a continuous torque to a body.
void PhysicsWorld::ApplyTorque(BodyHandle handle, Vec3 torque) {
    if (!IsValid(handle) || torque.LengthSq() <= 1e-8f) return;
    jolt->system.GetBodyInterface().AddTorque(jolt->bodySlots[handle.index].joltId, toJPH(torque));
}

// Applies an instantaneous linear impulse at the center of mass of a body.
void PhysicsWorld::ApplyImpulse(BodyHandle handle, Vec3 impulse) {
    if (!IsValid(handle) || impulse.LengthSq() <= 1e-8f) return;
    jolt->system.GetBodyInterface().AddImpulse(jolt->bodySlots[handle.index].joltId, toJPH(impulse));
}

// Applies an instantaneous linear impulse to a body at a world-space point.
void PhysicsWorld::ApplyImpulseAtPoint(BodyHandle handle, Vec3 impulse, Vec3 worldPoint) {
    if (!IsValid(handle) || impulse.LengthSq() <= 1e-8f) return;
    jolt->system.GetBodyInterface().AddImpulse(jolt->bodySlots[handle.index].joltId, toJPH(impulse), toJPHR(worldPoint));
}

// Applies radial falloff impulses to dynamic bodies within an explosion radius.
void PhysicsWorld::ApplyExplosionImpulse(Vec3 center, float radius, float strength) {
    if (radius <= 0.001f || strength == 0.0f) return;
    std::vector<BodyHandle> targets = OverlapSphere(center, radius);
    auto& bi = jolt->system.GetBodyInterface();

    for (BodyHandle h : targets) {
        BodyID jid = jolt->bodySlots[h.index].joltId;
        if (bi.GetMotionType(jid) != EMotionType::Dynamic) continue;
        Vec3 pos = toEng(bi.GetCenterOfMassPosition(jid));
        Vec3 diff = pos - center;
        float dist = diff.Length();
        if (dist >= radius) continue;

        Vec3 dir = (dist > 1e-4f) ? (diff / dist) : Vec3{ 0, 1, 0 };
        float falloff = 1.0f - (dist / radius);
        bi.AddImpulse(jid, toJPH(dir * (strength * falloff)));
    }
}

// Applies fluid buoyancy and drag impulses to a dynamic body over timestep dt.
bool PhysicsWorld::ApplyBuoyancy(BodyHandle handle, const BuoyancyDesc& fluid, float dt) {
    if (!IsValid(handle) || dt <= 0.0f) return false;
    BodyLockWrite lock(jolt->system.GetBodyLockInterface(), jolt->bodySlots[handle.index].joltId);
    if (!lock.Succeeded()) return false;
    JPH::Body& body = lock.GetBody();
    if (!body.IsDynamic()) return false;

    return body.ApplyBuoyancyImpulse(
        toJPHR(fluid.surfacePosition),
        toJPH(fluid.surfaceNormal.Normalized()),
        fluid.buoyancy,
        fluid.linearDrag,
        fluid.angularDrag,
        toJPH(fluid.fluidVelocity),
        toJPH(jolt->globalGravity),
        dt
    );
}

// ---------------------------------------------------------------
// Atractores Puntuales (Gravedad Orbital / Anomalías)
// ---------------------------------------------------------------

// Removes all point gravity attractors from the world.
void PhysicsWorld::ClearAttractors() {
    jolt->attractors.clear();
}

// Adds a point attractor with gravitational parameter gm, softening radius, and optional ignored body.
void PhysicsWorld::AddPointAttractor(Vec3 position, float gm, float softening, BodyHandle ignoreBody) {
    jolt->attractors.push_back({ position, gm, softening * softening, ignoreBody });
}

// ---------------------------------------------------------------
// Articulaciones (Constraints)
// ---------------------------------------------------------------

// Creates a physics constraint between two valid bodies (partial snippet ends inside HingeConstraint).
ConstraintHandle PhysicsWorld::CreateConstraint(const ConstraintDesc& desc) {
    if (!IsValid(desc.bodyA) || !IsValid(desc.bodyB)) return {};

    BodyLockWrite lockA(jolt->system.GetBodyLockInterface(), jolt->bodySlots[desc.bodyA.index].joltId);
    BodyLockWrite lockB(jolt->system.GetBodyLockInterface(), jolt->bodySlots[desc.bodyB.index].joltId);
    if (!lockA.Succeeded() || !lockB.Succeeded()) return {};

    JPH::Body& bA = lockA.GetBody();
    JPH::Body& bB = lockB.GetBody();
    Ref<Constraint> created;

    switch (desc.type) {
        case ConstraintType::Fixed: {
            FixedConstraintSettings s;
            s.mSpace = EConstraintSpace::WorldSpace;
            s.mPoint1 = toJPHR(desc.anchorA);
            s.mPoint2 = toJPHR(desc.anchorB);
            created = s.Create(bA, bB);
            break;
        }
        case ConstraintType::Hinge: {
                    HingeConstraintSettings s;
                    s.mSpace = EConstraintSpace::WorldSpace;
                    s.mPoint1 = toJPHR(desc.anchorA);
                    s.mPoint2 = toJPHR(desc.anchorB);
                    s.mHingeAxis1 = s.mHingeAxis2 = toJPH(desc.axis.Normalized());
                    if (desc.maxLimit > desc.minLimit) {
                        s.mLimitsMin = desc.minLimit;
                        s.mLimitsMax = desc.maxLimit;
                    }
                    created = s.Create(bA, bB);
                    break;
                }
                case ConstraintType::Slider: {
                    SliderConstraintSettings s;
                    s.mSpace = EConstraintSpace::WorldSpace;
                    s.mPoint1 = toJPHR(desc.anchorA);
                    s.mPoint2 = toJPHR(desc.anchorB);
                    s.mSliderAxis1 = s.mSliderAxis2 = toJPH(desc.axis.Normalized());
                    if (desc.maxLimit > desc.minLimit) {
                        s.mLimitsMin = desc.minLimit;
                        s.mLimitsMax = desc.maxLimit;
                    }
                    created = s.Create(bA, bB);
                    break;
                }
                case ConstraintType::Distance: {
                    DistanceConstraintSettings s;
                    s.mSpace = EConstraintSpace::WorldSpace;
                    s.mPoint1 = toJPHR(desc.anchorA);
                    s.mPoint2 = toJPHR(desc.anchorB);
                    if (desc.minLimit > 0.0f) s.mMinDistance = desc.minLimit;
                    if (desc.maxLimit > 0.0f) s.mMaxDistance = desc.maxLimit;
                    if (desc.springFreq > 0.0f) {
                        s.mLimitsSpringSettings.mFrequency = desc.springFreq;
                        s.mLimitsSpringSettings.mDamping   = desc.springDamping;
                    }
                    created = s.Create(bA, bB);
                    break;
                }
            }

            if (!created) return {};
            jolt->system.AddConstraint(created);

            uint32_t slotIdx;
            if (!jolt->freeConstraintSlots.empty()) {
                slotIdx = jolt->freeConstraintSlots.back();
                jolt->freeConstraintSlots.pop_back();
            } else {
                slotIdx = (uint32_t)jolt->constraintSlots.size();
                jolt->constraintSlots.emplace_back();
            }

            ConstraintSlot& cs = jolt->constraintSlots[slotIdx];
            cs.alive      = true;
            cs.constraint = created;
            cs.breakForce = desc.breakForce;

            return { slotIdx, cs.generation };
        }

        // Removes and destroys a constraint slot if its handle is valid.
        void PhysicsWorld::DestroyConstraint(ConstraintHandle handle) {
            if (!IsConstraintValid(handle)) return;
            ConstraintSlot& cs = jolt->constraintSlots[handle.index];
            jolt->system.RemoveConstraint(cs.constraint);
            cs.constraint = nullptr;
            cs.alive      = false;
            cs.generation++;
            jolt->freeConstraintSlots.push_back(handle.index);
        }

        // Returns whether a ConstraintHandle points to an active constraint slot.
        bool PhysicsWorld::IsConstraintValid(ConstraintHandle handle) const {
            if (!handle.IsValid() || handle.index >= jolt->constraintSlots.size()) return false;
            const ConstraintSlot& cs = jolt->constraintSlots[handle.index];
            return cs.alive && cs.generation == handle.generation && cs.constraint != nullptr;
        }

        // ---------------------------------------------------------------
        // CharacterVirtual (Jugador estilo Source)
        // ---------------------------------------------------------------

        // Creates a virtual capsule character controller and returns a generational handle.
        CharacterHandle PhysicsWorld::CreateCharacter(const CharacterDesc& desc) {
            Ref<CharacterVirtualSettings> settings = new CharacterVirtualSettings();
            settings->mMaxSlopeAngle = desc.maxSlopeAngleDeg * (3.14159265f / 180.0f);
            settings->mMaxStrength   = desc.maxStrength;
            settings->mUp            = toJPH(desc.upVector.Normalized());

            float halfCylinder = std::max(0.05f, (desc.height * 0.5f) - desc.radius);
            settings->mShape = new CapsuleShape(halfCylinder, desc.radius);

            Ref<CharacterVirtual> ch = new CharacterVirtual(
                settings, toJPHR(desc.position), toJPH(desc.rotation), 0, &jolt->system
            );
            ch->SetMass(desc.mass);

            uint32_t slotIdx;
            if (!jolt->freeCharacterSlots.empty()) {
                slotIdx = jolt->freeCharacterSlots.back();
                jolt->freeCharacterSlots.pop_back();
            } else {
                slotIdx = (uint32_t)jolt->characterSlots.size();
                jolt->characterSlots.emplace_back();
            }

            CharacterSlot& slot = jolt->characterSlots[slotIdx];
            slot.alive     = true;
            slot.character = ch;
            slot.userData  = desc.userData;
            slot.upVector  = desc.upVector.Normalized();

            return { slotIdx, slot.generation };
        }

        // Releases and recycles a virtual character slot if its handle is valid.
        void PhysicsWorld::DestroyCharacter(CharacterHandle handle) {
            if (!IsCharacterValid(handle)) return;
            CharacterSlot& slot = jolt->characterSlots[handle.index];
            slot.character = nullptr;
            slot.alive     = false;
            slot.generation++;
            jolt->freeCharacterSlots.push_back(handle.index);
        }

        // Returns whether a CharacterHandle points to an active character slot.
        bool PhysicsWorld::IsCharacterValid(CharacterHandle handle) const {
            if (!handle.IsValid() || handle.index >= jolt->characterSlots.size()) return false;
            const CharacterSlot& slot = jolt->characterSlots[handle.index];
            return slot.alive && slot.generation == handle.generation && slot.character != nullptr;
        }

        // Moves and collides a virtual character over dt using desired velocity, gravity, and jump state.
        void PhysicsWorld::UpdateCharacter(CharacterHandle handle, float dt, Vec3 desiredVelocity, bool jump, float jumpSpeed) {
            if (!IsCharacterValid(handle) || dt <= 0.0f) return;
            CharacterSlot& slot = jolt->characterSlots[handle.index];
            CharacterVirtual* ch = slot.character;

            JPH::Vec3 up = toJPH(slot.upVector);
            ch->UpdateGroundVelocity();

            JPH::Vec3 currentVel = ch->GetLinearVelocity();
            float verticalSpeed = currentVel.Dot(up);

            JPH::Vec3 newVel;
            if (ch->GetGroundState() == CharacterVirtual::EGroundState::OnGround) {
                newVel = toJPH(desiredVelocity) + ch->GetGroundVelocity();
                if (jump) {
                    newVel += up * jumpSpeed;
                }
            } else {
                JPH::Vec3 horiz = toJPH(desiredVelocity);
                horiz -= up * horiz.Dot(up);
                newVel = horiz + up * verticalSpeed + toJPH(jolt->globalGravity) * dt;
            }

            ch->SetLinearVelocity(newVel);

            CharacterVirtual::ExtendedUpdateSettings extSettings;
            extSettings.mStickToFloorStepDown = -up * 0.35f;
            extSettings.mWalkStairsStepUp     = up * 0.35f;

            DefaultBroadPhaseLayerFilter bpFilter(jolt->objVsBpFilter, Layers::DYNAMIC);
            DefaultObjectLayerFilter objFilter(jolt->objPairFilter, Layers::DYNAMIC);
            BodyFilter bodyFilter;
            ShapeFilter shapeFilter;

            ch->ExtendedUpdate(dt, toJPH(jolt->globalGravity), extSettings,
                               bpFilter, objFilter, bodyFilter, shapeFilter, *jolt->tempAllocator);
        }

        // Returns the current position and rotation transform of a virtual character.
        Transform PhysicsWorld::GetCharacterTransform(CharacterHandle handle) const {
            if (!IsCharacterValid(handle)) return {};
            const CharacterVirtual* ch = jolt->characterSlots[handle.index].character;
            return { toEng(ch->GetPosition()), toEng(ch->GetRotation()) };
        }

        // Sets the position and rotation of a virtual character.
        void PhysicsWorld::SetCharacterTransform(CharacterHandle handle, const Transform& tf) {
            if (!IsCharacterValid(handle)) return;
            CharacterVirtual* ch = jolt->characterSlots[handle.index].character;
            ch->SetPosition(toJPHR(tf.position));
            ch->SetRotation(toJPH(tf.rotation));
        }

        // Returns the current linear velocity of a virtual character.
        Vec3 PhysicsWorld::GetCharacterVelocity(CharacterHandle handle) const {
            if (!IsCharacterValid(handle)) return {};
            return toEng(jolt->characterSlots[handle.index].character->GetLinearVelocity());
        }

        // Sets the linear velocity of a virtual character.
        void PhysicsWorld::SetCharacterVelocity(CharacterHandle handle, Vec3 vel) {
            if (!IsCharacterValid(handle)) return;
            jolt->characterSlots[handle.index].character->SetLinearVelocity(toJPH(vel));
        }

        // Returns ground state, normal, ground velocity, ground body handle, and surface tag for a character.
        CharacterGroundInfo PhysicsWorld::GetCharacterGroundInfo(CharacterHandle handle) const {
            CharacterGroundInfo info;
            if (!IsCharacterValid(handle)) return info;
            const CharacterVirtual* ch = jolt->characterSlots[handle.index].character;

            switch (ch->GetGroundState()) {
                case CharacterVirtual::EGroundState::OnGround:      info.state = GroundState::OnGround; break;
                case CharacterVirtual::EGroundState::OnSteepGround: info.state = GroundState::OnSteepGround; break;
                case CharacterVirtual::EGroundState::NotSupported:  info.state = GroundState::NotSupported; break;
                default:                                            info.state = GroundState::InAir; break;
            }
            info.groundNormal = toEng(ch->GetGroundNormal());
            info.groundVel    = toEng(ch->GetGroundVelocity());

            uint64_t ud = 0;
            info.groundBody = jolt->contactListener.LookupHandle(ch->GetGroundBodyID(), ud, info.surface);
            return info;
        }

        // ---------------------------------------------------------------
        // Consultas Espaciales (Raycast, SphereCast, OverlapSphere)
        // ---------------------------------------------------------------

        // Casts a ray up to maxDistance and returns the closest hit, optionally ignoring a body.
        RayHit PhysicsWorld::Raycast(Vec3 origin, Vec3 direction, float maxDistance, BodyHandle ignore) const {
            RayHit out;
            if (maxDistance <= 0.0f) return out;
            Vec3 dir = direction.Normalized();
            if (dir.LengthSq() < 0.5f) return out;

            RRayCast ray(toJPHR(origin), toJPH(dir * maxDistance));
            RayCastResult hit;

            BodyID ignoreJoltId = IsValid(ignore) ? jolt->bodySlots[ignore.index].joltId : BodyID();
            IgnoreSingleBodyFilter bodyFilter(ignoreJoltId);

            if (jolt->system.GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, bodyFilter)) {
                out.hit      = true;
                out.distance = hit.mFraction * maxDistance;
                out.point    = origin + dir * out.distance;
                out.body     = jolt->contactListener.LookupHandle(hit.mBodyID, out.userData, out.surface);

                BodyLockRead lock(jolt->system.GetBodyLockInterface(), hit.mBodyID);
                if (lock.Succeeded()) {
                    out.normal = toEng(lock.GetBody().GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, toJPHR(out.point)));
                }
            }
            return out;
        }

        // Sweeps a sphere along a ray and returns the closest hit, optionally ignoring a body.
        RayHit PhysicsWorld::SphereCast(Vec3 origin, float radius, Vec3 direction, float maxDistance, BodyHandle ignore) const {
            RayHit out;
            if (maxDistance <= 0.0f || radius <= 0.0f) return out;
            Vec3 dir = direction.Normalized();
            if (dir.LengthSq() < 0.5f) return out;

            SphereShape sphere(radius);
            RShapeCast shapeCast(&sphere, JPH::Vec3::sReplicate(1.0f),
                                 RMat44::sTranslation(toJPHR(origin)), toJPH(dir * maxDistance));

            ClosestHitCollisionCollector<CastShapeCollector> collector;
            ShapeCastSettings settings;

            BodyID ignoreJoltId = IsValid(ignore) ? jolt->bodySlots[ignore.index].joltId : BodyID();
            IgnoreSingleBodyFilter bodyFilter(ignoreJoltId);

            jolt->system.GetNarrowPhaseQuery().CastShape(shapeCast, settings, toJPHR(origin), collector, {}, {}, bodyFilter);
            if (collector.HadHit()) {
                const auto& h = collector.mHit;
                out.hit      = true;
                out.distance = h.mFraction * maxDistance;
                out.point    = toEng(h.mContactPointOn2);
                out.normal   = toEng(-h.mPenetrationAxis.Normalized());
                out.body     = jolt->contactListener.LookupHandle(h.mBodyID2, out.userData, out.surface);
            }
            return out;
        }

        // Returns handles of bodies overlapping a sphere at center with the given radius.
        std::vector<BodyHandle> PhysicsWorld::OverlapSphere(Vec3 center, float radius) const {
            std::vector<BodyHandle> result;
            if (radius <= 0.0f) return result;

            AllHitCollisionCollector<CollideShapeBodyCollector> collector;
            jolt->system.GetBroadPhaseQuery().CollideSphere(toJPH(center), radius, collector);

            for (const BodyID& jid : collector.mHits) {
                uint64_t ud = 0;
                SurfaceTag surf = 0;
                BodyHandle h = jolt->contactListener.LookupHandle(jid, ud, surf);
                if (h.IsValid()) result.push_back(h);
            }
            return result;
        }

        // ---------------------------------------------------------------
        // Simulación (Step)
        // ---------------------------------------------------------------

        // Applies attractors, steps Jolt, breaks over-stressed constraints, and publishes contact/trigger events.
        void PhysicsWorld::Step(float dt, int collisionSubSteps) {
            if (dt <= 0.0f) return;

            // 1. Aplicar atractores gravitacionales puntuales a cuerpos dinámicos
            if (!jolt->attractors.empty()) {
                auto& bi = jolt->system.GetBodyInterface();
                for (uint32_t i = 0; i < (uint32_t)jolt->bodySlots.size(); ++i) {
                    const BodySlot& slot = jolt->bodySlots[i];
                    if (!slot.alive || slot.joltId.IsInvalid()) continue;
                    if (bi.GetMotionType(slot.joltId) != EMotionType::Dynamic) continue;

                    Vec3 pos = toEng(bi.GetCenterOfMassPosition(slot.joltId));
                    Vec3 totalAcc = { 0, 0, 0 };

                    for (const auto& att : jolt->attractors) {
                        if (att.ignore.IsValid() && att.ignore.index == i && att.ignore.generation == slot.generation) continue;
                        Vec3 d = att.position - pos;
                        float r2 = d.LengthSq() + att.softeningSq;
                        float invR = 1.0f / std::sqrt(r2);
                        float f = att.gm * invR * invR * invR;
                        totalAcc += d * f;
                    }

                    if (totalAcc.LengthSq() > 1e-8f) {
                        BodyLockRead lock(jolt->system.GetBodyLockInterface(), slot.joltId);
                        if (lock.Succeeded() && lock.GetBody().GetMotionProperties()) {
                            float invMass = lock.GetBody().GetMotionProperties()->GetInverseMass();
                            if (invMass > 0.0f) {
                                bi.AddForce(slot.joltId, toJPH(totalAcc * (1.0f / invMass)));
                            }
                        }
                    }
                }
            }

            // 2. Avanzar Jolt Physics
            jolt->system.Update(dt, std::max(1, collisionSubSteps), jolt->tempAllocator.get(), jolt->jobSystem.get());

            // 3. Evaluar ruptura de constraints (estilo Source / RDR2)
            jolt->frameBrokenConstraints.clear();
            for (uint32_t i = 0; i < (uint32_t)jolt->constraintSlots.size(); ++i) {
                ConstraintSlot& cs = jolt->constraintSlots[i];
                if (!cs.alive || !cs.constraint || cs.breakForce <= 0.0f) continue;

                float impulseMag = 0.0f;
                if (cs.constraint->GetSubType() == EConstraintSubType::Fixed) {
                    auto* fc = static_cast<FixedConstraint*>(cs.constraint.GetPtr());
                    impulseMag = (fc->GetTotalLambdaPosition().Length() + fc->GetTotalLambdaRotation().Length()) / dt;
                } else if (cs.constraint->GetSubType() == EConstraintSubType::Distance) {
                    auto* dc = static_cast<DistanceConstraint*>(cs.constraint.GetPtr());
                    impulseMag = std::abs(dc->GetTotalLambdaPosition()) / dt;
                }

                if (impulseMag > cs.breakForce) {
                    jolt->frameBrokenConstraints.push_back({ i, cs.generation });
                    jolt->system.RemoveConstraint(cs.constraint);
                    cs.constraint = nullptr;
                    cs.alive      = false;
                    cs.generation++;
                    jolt->freeConstraintSlots.push_back(i);
                }
            }

            // 4. Volcar eventos de contacto y triggers para AudioEngine y Scripting/Lua
            {
                std::lock_guard<std::mutex> lock(jolt->contactListener.eventMutex);
                jolt->frameContactEvents.swap(jolt->contactListener.pendingContacts);
                jolt->contactListener.pendingContacts.clear();

                jolt->frameTriggerEvents.swap(jolt->contactListener.pendingTriggers);
                jolt->contactListener.pendingTriggers.clear();
            }
        }

        // Returns contact events recorded during the last Step call.
        const std::vector<ContactEvent>& PhysicsWorld::GetContactEvents() const {
            return jolt->frameContactEvents;
        }

        // Returns sensor trigger events recorded during the last Step call.
        const std::vector<TriggerEvent>& PhysicsWorld::GetTriggerEvents() const {
            return jolt->frameTriggerEvents;
        }

        // Returns handles of constraints broken during the last Step call.
        const std::vector<ConstraintHandle>& PhysicsWorld::GetBrokenConstraints() const {
            return jolt->frameBrokenConstraints;
        }

        // ---------------------------------------------------------------
        // Debug Draw Agnóstico
        // ---------------------------------------------------------------

        #if defined(JPH_DEBUG_RENDERER)
        class CallbackDebugRenderer final : public DebugRendererSimple {
        public:
            const DebugDrawCallbacks& cb;
            // Stores debug drawing callbacks for forwarding Jolt debug geometry.
            explicit CallbackDebugRenderer(const DebugDrawCallbacks& c) : cb(c) {}

            // Forwards a world-space debug line to the configured callback.
            void DrawLine(RVec3Arg inFrom, RVec3Arg inTo, ColorArg inColor) override {
                if (cb.drawLine) cb.drawLine(toEng(inFrom), toEng(inTo), inColor.GetUInt32(), cb.userContext);
            }

            // Forwards a world-space debug triangle to the configured callback.
            void DrawTriangle(RVec3Arg inV1, RVec3Arg inV2, RVec3Arg inV3, ColorArg inColor, ECastShadow) override {
                if (cb.drawTriangle) cb.drawTriangle(toEng(inV1), toEng(inV2), toEng(inV3), inColor.GetUInt32(), cb.userContext);
            }

            // No-op stub for 3D debug text rendering.
            void DrawText3D(RVec3Arg, const string_view&, ColorArg, float) override {}
        };
        #endif

        // Draws physics bodies, bounds, and constraints via user debug callbacks when enabled.
        void PhysicsWorld::DebugDraw(const DebugDrawCallbacks& callbacks) const {
        #if defined(JPH_DEBUG_RENDERER)
            if (!callbacks.drawLine && !callbacks.drawTriangle) return;
            CallbackDebugRenderer renderer(callbacks);
            BodyManager::DrawSettings settings;
            settings.mDrawShape             = callbacks.drawShapes;
            settings.mDrawBoundingBox       = callbacks.drawBoundingBox;
            jolt->system.DrawBodies(settings, &renderer);
            if (callbacks.drawConstraints) {
                jolt->system.DrawConstraints(&renderer);
            }
        #else
            (void)callbacks;
        #endif
        }
        }
