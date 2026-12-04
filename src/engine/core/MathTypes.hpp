#pragma once
#include <cstdint>
#include <cmath>

namespace Engine {

// 3D floating-point vector for positions, directions, velocities, and extents.
struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;

    Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator*(float s) const       { return { x * s, y * s, z * s }; }
    Vec3 operator/(float s) const       { float inv = 1.0f / s; return { x * inv, y * inv, z * inv }; }
    Vec3& operator+=(const Vec3& o)     { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o)     { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s)           { x *= s; y *= s; z *= s; return *this; }

    // Squared Euclidean length (avoids a square root when comparing distances).
    float LengthSq() const { return x * x + y * y + z * z; }

    // Euclidean vector length.
    float Length() const   { return std::sqrt(LengthSq()); }

    // Returns a unit-length vector, or zero if length is near zero.
    Vec3 Normalized() const {
        float len = Length();
        return (len > 1e-6f) ? (*this / len) : Vec3{ 0.0f, 0.0f, 0.0f };
    }

    // Dot product of two 3D vectors.
    static float Dot(const Vec3& a, const Vec3& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    // Cross product of two 3D vectors (right-handed).
    static Vec3 Cross(const Vec3& a, const Vec3& b) {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    }
};

// Unit quaternion representing 3D orientation (identity: x=0, y=0, z=0, w=1).
struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
    static Quat Identity() { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
};

// Spatial pose combining world position and orientation.
struct Transform {
    Vec3 position = { 0.0f, 0.0f, 0.0f };
    Quat rotation = Quat::Identity();
};

// Generational handle: prevents stale references when a slot index is destroyed and recycled.
struct Handle {
    uint32_t index      = UINT32_MAX;
    uint32_t generation = 0;

    bool IsValid() const { return index != UINT32_MAX; }
    bool operator==(const Handle& o) const { return index == o.index && generation == o.generation; }
    bool operator!=(const Handle& o) const { return !(*this == o); }
};

using BodyHandle       = Handle;
using ConstraintHandle = Handle;
using CharacterHandle  = Handle;
using MaterialID       = uint16_t;
using SurfaceTag       = uint16_t; // Bridge to AudioEngine (Metal, Rock, Wood, etc.)

} // namespace Engine
