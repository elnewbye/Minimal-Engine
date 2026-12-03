#include "PhysicsKit.h"
#include "../../engine/physics/PhysicsWorld.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

namespace {

constexpr float kDegToRad = 0.01745329251994329577f;
constexpr float kRadToDeg = 57.2957795130823208768f;

struct MaterialKey {
    float friction    = 0.6f;
    float restitution = 0.15f;

    bool operator==(const MaterialKey &other) const {
        return std::fabs(friction - other.friction) < 1e-5f &&
               std::fabs(restitution - other.restitution) < 1e-5f;
    }
};

struct MaterialKeyHash {
    size_t operator()(const MaterialKey &k) const {
        auto quant = [](float v) -> size_t {
            return static_cast<size_t>(std::llround(static_cast<double>(v) * 10000.0));
        };
        return quant(k.friction) ^ (quant(k.restitution) * 2654435761u);
    }
};

struct KitBodyRecord {
    PhysBodyState      state;
    Engine::BodyHandle handle;
    bool               ownsBody = true;
};

Engine::Physics::PhysicsWorld                *g_world      = nullptr;
std::unique_ptr<Engine::Physics::PhysicsWorld> g_ownedWorld;

std::vector<KitBodyRecord>                   g_bodies;
std::unordered_map<uint32_t, size_t>         g_idToIndex;
std::unordered_map<MaterialKey, Engine::MaterialID, MaterialKeyHash> g_matCache;

uint32_t g_nextBodyId  = 1;
float    g_gravityY    = -18.0f;
bool     g_initialized = false;

Engine::Vec3 ToEngVec(PhysVec3 v) {
    return { v.x, v.y, v.z };
}

PhysVec3 ToPhysVec(Engine::Vec3 v) {
    return { v.x, v.y, v.z };
}

Engine::Quat EulerDegToQuat(PhysVec3 deg) {
    float rx = deg.x * kDegToRad * 0.5f;
    float ry = deg.y * kDegToRad * 0.5f;
    float rz = deg.z * kDegToRad * 0.5f;

    float cx = std::cos(rx), sx = std::sin(rx);
    float cy = std::cos(ry), sy = std::sin(ry);
    float cz = std::cos(rz), sz = std::sin(rz);

    Engine::Quat qx{ sx, 0.0f, 0.0f, cx };
    Engine::Quat qy{ 0.0f, sy, 0.0f, cy };
    Engine::Quat qz{ 0.0f, 0.0f, sz, cz };

    auto mul = [](const Engine::Quat &a, const Engine::Quat &b) -> Engine::Quat {
        return {
            a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
        };
    };

    Engine::Quat q = mul(mul(qz, qy), qx);
    float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (len > 1e-6f) {
        float inv = 1.0f / len;
        q.x *= inv; q.y *= inv; q.z *= inv; q.w *= inv;
    }
    return q;
}

PhysVec3 QuatToEulerDeg(const Engine::Quat &q) {
    float sinr_cosp = 2.0f * (q.w * q.x + q.y * q.z);
    float cosr_cosp = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
    float roll = std::atan2(sinr_cosp, cosr_cosp);

    float sinp = 2.0f * (q.w * q.y - q.z * q.x);
    float pitch = (std::fabs(sinp) >= 1.0f)
                      ? std::copysign(1.57079632679f, sinp)
                      : std::asin(sinp);

    float siny_cosp = 2.0f * (q.w * q.z + q.x * q.y);
    float cosy_cosp = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    float yaw = std::atan2(siny_cosp, cosy_cosp);

    return {
        roll  * kRadToDeg,
        pitch * kRadToDeg,
        yaw   * kRadToDeg
    };
}

Engine::Physics::MotionType ToEngMotion(PhysMotionType m) {
    switch (m) {
        case PhysMotionType::Static:    return Engine::Physics::MotionType::Static;
        case PhysMotionType::Kinematic: return Engine::Physics::MotionType::Kinematic;
        case PhysMotionType::Dynamic:   return Engine::Physics::MotionType::Dynamic;
        default:                        return Engine::Physics::MotionType::Static;
    }
}

Engine::MaterialID GetOrRegisterMaterial(float friction, float restitution) {
    if (!g_world) return 0;
    MaterialKey key{ friction, restitution };
    auto it = g_matCache.find(key);
    if (it != g_matCache.end()) {
        return it->second;
    }

    Engine::Physics::PhysicsMaterial mat{};
    mat.friction    = friction;
    mat.restitution = restitution;
    Engine::MaterialID id = g_world->RegisterMaterial(mat);
    g_matCache[key] = id;
    return id;
}

Engine::Physics::ShapeDesc BuildEngShape(const PhysBodyDesc &desc) {
    Engine::Physics::ShapeDesc sd{};
    switch (desc.kind) {
        case PhysBodyKind::Sphere: {
            sd.type = Engine::Physics::ShapeType::Sphere;
            float r = std::max(0.05f, desc.radius);
            sd.halfExtents = { r, r, r };
            break;
        }
        case PhysBodyKind::Capsule: {
            sd.type = Engine::Physics::ShapeType::Capsule;
            float r = std::max(0.05f, desc.radius);
            float halfH = std::max(0.05f, desc.height * 0.5f - r);
            sd.halfExtents = { r, halfH, r };
            break;
        }
        case PhysBodyKind::Cylinder: {
            sd.type = Engine::Physics::ShapeType::Cylinder;
            float r = std::max(0.05f, desc.radius);
            float halfH = std::max(0.05f, desc.height * 0.5f);
            sd.halfExtents = { r, halfH, r };
            break;
        }
        case PhysBodyKind::Box:
        case PhysBodyKind::Mesh:
        default: {
            sd.type = Engine::Physics::ShapeType::Box;
            sd.halfExtents = {
                std::max(0.05f, desc.size.x * 0.5f),
                std::max(0.05f, desc.size.y * 0.5f),
                std::max(0.05f, desc.size.z * 0.5f)
            };
            break;
        }
    }
    return sd;
}

void RebuildIndexMap() {
    g_idToIndex.clear();
    g_idToIndex.reserve(g_bodies.size());
    for (size_t i = 0; i < g_bodies.size(); ++i) {
        g_idToIndex[g_bodies[i].state.id] = i;
    }
}

KitBodyRecord *FindRecord(uint32_t bodyId) {
    auto it = g_idToIndex.find(bodyId);
    if (it == g_idToIndex.end() || it->second >= g_bodies.size()) return nullptr;
    return &g_bodies[it->second];
}

const KitBodyRecord *FindRecordConst(uint32_t bodyId) {
    auto it = g_idToIndex.find(bodyId);
    if (it == g_idToIndex.end() || it->second >= g_bodies.size()) return nullptr;
    return &g_bodies[it->second];
}

uint32_t FindKitBodyIdByHandle(Engine::BodyHandle handle) {
    if (!handle.IsValid()) return 0;
    for (const auto &rec : g_bodies) {
        if (rec.state.active &&
            rec.handle.index == handle.index &&
            rec.handle.generation == handle.generation) {
            return rec.state.id;
        }
    }
    return 0;
}

void SyncDynamicBodiesFromWorld() {
    if (!g_world) return;
    for (auto &rec : g_bodies) {
        if (!rec.state.active) continue;
        if (rec.state.desc.motion != PhysMotionType::Dynamic) continue;
        if (!g_world->IsValid(rec.handle)) continue;

        Engine::Transform tf = g_world->GetTransform(rec.handle);
        Engine::Vec3 lv = g_world->GetLinearVelocity(rec.handle);

        rec.state.pos    = ToPhysVec(tf.position);
        rec.state.rotDeg = QuatToEulerDeg(tf.rotation);
        rec.state.linVel = ToPhysVec(lv);
    }
}

} // namespace

void PhysicsKit_AttachWorld(Engine::Physics::PhysicsWorld *world) {
    PhysicsKit_Clear();
    g_ownedWorld.reset();
    g_world = world;
    g_initialized = (g_world != nullptr);
    if (g_world) {
        g_world->SetGravity({ 0.0f, g_gravityY, 0.0f });
    }
}

void PhysicsKit_Init(float gravityY) {
    g_gravityY = gravityY;

    if (!g_world) {
        g_ownedWorld = std::make_unique<Engine::Physics::PhysicsWorld>();
        g_world = g_ownedWorld.get();
    }

    g_world->SetGravity({ 0.0f, g_gravityY, 0.0f });
    g_initialized = true;
}

void PhysicsKit_Clear() {
    if (g_world) {
        for (auto &rec : g_bodies) {
            if (rec.ownsBody && g_world->IsValid(rec.handle)) {
                g_world->DestroyBody(rec.handle);
            }
            rec.handle = {};
        }
    }
    g_bodies.clear();
    g_idToIndex.clear();
    g_matCache.clear();
    g_nextBodyId = 1;
}

void PhysicsKit_Shutdown() {
    PhysicsKit_Clear();
    g_ownedWorld.reset();
    g_world = nullptr;
    g_initialized = false;
}

uint32_t PhysicsKit_CreateBody(const PhysBodyDesc &desc) {
    if (!g_initialized || !g_world) PhysicsKit_Init(g_gravityY);
    if (!g_world) return 0;

    uint32_t kitId = g_nextBodyId++;

    Engine::Physics::BodyDesc bdesc{};
    bdesc.shape            = BuildEngShape(desc);
    bdesc.transform.position = ToEngVec(desc.pos);
    bdesc.transform.rotation = EulerDegToQuat(desc.rotDeg);
    bdesc.motionType       = ToEngMotion(desc.motion);
    bdesc.layer            = desc.isSensor
                                 ? Engine::Physics::CollisionLayer::Sensor
                                 : (desc.motion == PhysMotionType::Static
                                        ? Engine::Physics::CollisionLayer::Static
                                        : Engine::Physics::CollisionLayer::Dynamic);
    bdesc.material         = GetOrRegisterMaterial(desc.friction, desc.restitution);
    bdesc.mass             = (desc.motion == PhysMotionType::Dynamic) ? std::max(0.01f, desc.mass) : 0.0f;
    bdesc.isSensor         = desc.isSensor;
    bdesc.useGlobalGravity = (std::fabs(desc.gravityScale) > 1e-4f);
    bdesc.userData         = desc.ownerId ? static_cast<uint64_t>(desc.ownerId) : static_cast<uint64_t>(kitId);

    Engine::BodyHandle handle = g_world->CreateBody(bdesc);
    if (!handle.IsValid()) return 0;

    if (desc.motion != PhysMotionType::Static &&
        (std::fabs(desc.vel.x) > 1e-5f || std::fabs(desc.vel.y) > 1e-5f || std::fabs(desc.vel.z) > 1e-5f)) {
        g_world->SetLinearVelocity(handle, ToEngVec(desc.vel));
    }

    KitBodyRecord rec{};
    rec.state.id     = kitId;
    rec.state.desc   = desc;
    rec.state.pos    = desc.pos;
    rec.state.rotDeg = desc.rotDeg;
    rec.state.linVel = desc.vel;
    rec.state.active = true;
    rec.handle       = handle;
    rec.ownsBody     = true;

    size_t idx = g_bodies.size();
    g_bodies.push_back(rec);
    g_idToIndex[kitId] = idx;

    return kitId;
}

uint32_t PhysicsKit_CreateMeshBody(
    const PhysBodyDesc &desc,
    const float *vertices,
    size_t vertexCount,
    const uint32_t *indices,
    size_t indexCount
) {
    if (!g_initialized || !g_world) PhysicsKit_Init(g_gravityY);
    if (!g_world) return 0;

    if (!vertices || vertexCount < 3 || !indices || indexCount < 3) {
        return PhysicsKit_CreateBody(desc);
    }

    std::vector<Engine::Vec3> engVerts;
    engVerts.reserve(vertexCount);
    for (size_t i = 0; i < vertexCount; ++i) {
        engVerts.push_back({
            vertices[i * 3 + 0],
            vertices[i * 3 + 1],
            vertices[i * 3 + 2]
        });
    }

    std::vector<uint32_t> validIndices;
    validIndices.reserve(indexCount);
    for (size_t i = 0; i + 2 < indexCount; i += 3) {
        uint32_t i0 = indices[i + 0];
        uint32_t i1 = indices[i + 1];
        uint32_t i2 = indices[i + 2];
        if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount) continue;
        if (i0 == i1 || i1 == i2 || i0 == i2) continue;
        validIndices.push_back(i0);
        validIndices.push_back(i1);
        validIndices.push_back(i2);
    }

    if (validIndices.size() < 3) {
        return PhysicsKit_CreateBody(desc);
    }

    uint32_t kitId = g_nextBodyId++;

    Engine::Physics::BodyDesc bdesc{};
    bdesc.shape.type        = Engine::Physics::ShapeType::TriangleMesh;
    bdesc.shape.vertices    = engVerts.data();
    bdesc.shape.vertexCount = engVerts.size();
    bdesc.shape.indices     = validIndices.data();
    bdesc.shape.indexCount  = validIndices.size();

    bdesc.transform.position = ToEngVec(desc.pos);
    bdesc.transform.rotation = EulerDegToQuat(desc.rotDeg);
    bdesc.motionType       = Engine::Physics::MotionType::Static;
    bdesc.layer            = Engine::Physics::CollisionLayer::Static;
    bdesc.material         = GetOrRegisterMaterial(desc.friction, desc.restitution);
    bdesc.isSensor         = desc.isSensor;
    bdesc.useGlobalGravity = false;
    bdesc.userData         = desc.ownerId ? static_cast<uint64_t>(desc.ownerId) : static_cast<uint64_t>(kitId);

    Engine::BodyHandle handle = g_world->CreateBody(bdesc);
    if (!handle.IsValid()) {
        return PhysicsKit_CreateBody(desc);
    }

    PhysBodyDesc storedDesc = desc;
    storedDesc.kind   = PhysBodyKind::Mesh;
    storedDesc.motion = PhysMotionType::Static;

    KitBodyRecord rec{};
    rec.state.id     = kitId;
    rec.state.desc   = storedDesc;
    rec.state.pos    = desc.pos;
    rec.state.rotDeg = desc.rotDeg;
    rec.state.linVel = { 0.0f, 0.0f, 0.0f };
    rec.state.active = true;
    rec.handle       = handle;
    rec.ownsBody     = true;

    size_t idx = g_bodies.size();
    g_bodies.push_back(rec);
    g_idToIndex[kitId] = idx;

    return kitId;
}

bool PhysicsKit_DestroyBody(uint32_t bodyId) {
    auto it = g_idToIndex.find(bodyId);
    if (it == g_idToIndex.end() || it->second >= g_bodies.size()) return false;

    size_t idx = it->second;
    if (g_world && g_bodies[idx].ownsBody && g_world->IsValid(g_bodies[idx].handle)) {
        g_world->DestroyBody(g_bodies[idx].handle);
    }

    g_bodies.erase(g_bodies.begin() + static_cast<long>(idx));
    RebuildIndexMap();
    return true;
}

bool PhysicsKit_SetActive(uint32_t bodyId, bool active) {
    KitBodyRecord *rec = FindRecord(bodyId);
    if (!rec) return false;

    rec->state.active = active;
    if (g_world && g_world->IsValid(rec->handle)) {
        g_world->SetBodyActive(rec->handle, active);
    }
    return true;
}

bool PhysicsKit_SetTransform(uint32_t bodyId, PhysVec3 pos, PhysVec3 rotDeg) {
    KitBodyRecord *rec = FindRecord(bodyId);
    if (!rec) return false;

    rec->state.pos    = pos;
    rec->state.rotDeg = rotDeg;

    if (g_world && g_world->IsValid(rec->handle)) {
        Engine::Transform tf{ ToEngVec(pos), EulerDegToQuat(rotDeg) };
        bool activate = (rec->state.desc.motion != PhysMotionType::Static) && rec->state.active;
        g_world->SetTransform(rec->handle, tf, activate);
    }
    return true;
}

bool PhysicsKit_GetTransform(uint32_t bodyId, PhysVec3 &outPos, PhysVec3 &outRotDeg) {
    const KitBodyRecord *rec = FindRecordConst(bodyId);
    if (!rec) return false;

    if (g_world && rec->state.active && g_world->IsValid(rec->handle)) {
        Engine::Transform tf = g_world->GetTransform(rec->handle);
        outPos    = ToPhysVec(tf.position);
        outRotDeg = QuatToEulerDeg(tf.rotation);
    } else {
        outPos    = rec->state.pos;
        outRotDeg = rec->state.rotDeg;
    }
    return true;
}

bool PhysicsKit_GetBodyDesc(uint32_t bodyId, PhysBodyDesc &outDesc) {
    const KitBodyRecord *rec = FindRecordConst(bodyId);
    if (!rec) return false;
    outDesc = rec->state.desc;
    return true;
}

bool PhysicsKit_SetLinearVelocity(uint32_t bodyId, PhysVec3 vel) {
    KitBodyRecord *rec = FindRecord(bodyId);
    if (!rec) return false;

    rec->state.linVel = vel;
    if (g_world && rec->state.desc.motion != PhysMotionType::Static && g_world->IsValid(rec->handle)) {
        g_world->SetLinearVelocity(rec->handle, ToEngVec(vel));
    }
    return true;
}

bool PhysicsKit_GetLinearVelocity(uint32_t bodyId, PhysVec3 &outVel) {
    const KitBodyRecord *rec = FindRecordConst(bodyId);
    if (!rec) return false;

    if (g_world && rec->state.desc.motion != PhysMotionType::Static && g_world->IsValid(rec->handle)) {
        outVel = ToPhysVec(g_world->GetLinearVelocity(rec->handle));
    } else {
        outVel = rec->state.linVel;
    }
    return true;
}

bool PhysicsKit_ApplyImpulse(uint32_t bodyId, PhysVec3 impulse) {
    KitBodyRecord *rec = FindRecord(bodyId);
    if (!rec || rec->state.desc.motion != PhysMotionType::Dynamic) return false;
    if (!g_world || !g_world->IsValid(rec->handle)) return false;

    g_world->ApplyImpulse(rec->handle, ToEngVec(impulse));
    return true;
}

bool PhysicsKit_ApplyForce(uint32_t bodyId, PhysVec3 force) {
    KitBodyRecord *rec = FindRecord(bodyId);
    if (!rec || rec->state.desc.motion != PhysMotionType::Dynamic) return false;
    if (!g_world || !g_world->IsValid(rec->handle)) return false;

    g_world->ApplyForce(rec->handle, ToEngVec(force));
    return true;
}

PhysRaycastHit PhysicsKit_Raycast(PhysVec3 origin, PhysVec3 dir, float maxDist) {
    PhysRaycastHit result{};
    if (!g_initialized || !g_world || maxDist <= 0.0f) return result;

    float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1e-5f) return result;

    Engine::Vec3 normDir{ dir.x / len, dir.y / len, dir.z / len };
    Engine::Physics::RayHit hit = g_world->Raycast(ToEngVec(origin), normDir, maxDist, {});
    if (!hit.hit) return result;

    result.hit      = true;
    result.distance = hit.distance;
    result.point    = ToPhysVec(hit.point);
    result.normal   = ToPhysVec(hit.normal);
    result.bodyId   = FindKitBodyIdByHandle(hit.body);
    result.ownerId  = static_cast<uint32_t>(hit.userData);

    if (result.bodyId != 0) {
        if (const KitBodyRecord *rec = FindRecordConst(result.bodyId)) {
            if (rec->state.desc.ownerId != 0) {
                result.ownerId = rec->state.desc.ownerId;
            }
        }
    }

    return result;
}

bool PhysicsKit_PointInSensor(PhysVec3 point, uint32_t &outOwnerId) {
    if (!g_initialized || !g_world) return false;

    for (const auto &rec : g_bodies) {
        if (!rec.state.active || !rec.state.desc.isSensor) continue;
        float hx = rec.state.desc.size.x * 0.5f;
        float hy = rec.state.desc.size.y * 0.5f;
        float hz = rec.state.desc.size.z * 0.5f;
        if (std::fabs(point.x - rec.state.pos.x) <= hx &&
            std::fabs(point.y - rec.state.pos.y) <= hy &&
            std::fabs(point.z - rec.state.pos.z) <= hz) {
            outOwnerId = rec.state.desc.ownerId;
            return true;
        }
    }
    return false;
}

void PhysicsKit_Step(float dt) {
    if (!g_initialized || !g_world) PhysicsKit_Init(g_gravityY);
    if (!g_world || dt <= 0.0f) return;

    float clampedDt = std::min(dt, 0.05f);
    int subSteps = (clampedDt > (1.0f / 120.0f)) ? 2 : 1;
    g_world->Step(clampedDt, subSteps);
    SyncDynamicBodiesFromWorld();
}

size_t PhysicsKit_Count() {
    return g_bodies.size();
}

const PhysBodyState *PhysicsKit_Get(size_t index) {
    if (index >= g_bodies.size()) return nullptr;
    return &g_bodies[index].state;
}
