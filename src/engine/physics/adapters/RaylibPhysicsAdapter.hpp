#pragma once
#include <raylib.h>
#include "../engine/core/MathTypes.hpp"
#include "../engine/physics/PhysicsTypes.hpp"

namespace Game::Adapters {

inline Vector3 ToRaylib(const Engine::Vec3& v) { return { v.x, v.y, v.z }; }
inline Engine::Vec3 FromRaylib(Vector3 v)      { return { v.x, v.y, v.z }; }

inline Quaternion ToRaylib(const Engine::Quat& q) { return { q.x, q.y, q.z, q.w }; }
inline Engine::Quat FromRaylib(Quaternion q)      { return { q.x, q.y, q.z, q.w }; }

inline Engine::Physics::DebugDrawCallbacks MakeRaylibDebugDraw() {
    Engine::Physics::DebugDrawCallbacks cb;
    cb.drawLine = [](Engine::Vec3 from, Engine::Vec3 to, uint32_t rgba, void*) {
        Color c = {
            (unsigned char)((rgba >> 24) & 0xFF),
            (unsigned char)((rgba >> 16) & 0xFF),
            (unsigned char)((rgba >> 8)  & 0xFF),
            (unsigned char)(rgba & 0xFF)
        };
        DrawLine3D(ToRaylib(from), ToRaylib(to), c);
    };
    cb.drawTriangle = [](Engine::Vec3 v0, Engine::Vec3 v1, Engine::Vec3 v2, uint32_t rgba, void*) {
        Color c = {
            (unsigned char)((rgba >> 24) & 0xFF),
            (unsigned char)((rgba >> 16) & 0xFF),
            (unsigned char)((rgba >> 8)  & 0xFF),
            (unsigned char)(rgba & 0xFF)
        };
        DrawTriangle3D(ToRaylib(v0), ToRaylib(v1), ToRaylib(v2), c);
    };
    return cb;
}

} // namespace Game::Adapters
