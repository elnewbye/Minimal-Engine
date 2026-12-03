#pragma once
#include <cstdint>
#include <cmath>

namespace Engine {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;

    Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator*(float s) const       { return { x * s, y * s, z * s }; }
    Vec3 operator/(float s) const       { float inv = 1.0f / s; return { x * inv, y * inv, z * inv }; }
    Vec3& operator+=(const Vec3& o)     { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o)     { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s)           { x *= s; y *= s; z *= s; return *this; }

    float LengthSq() const { return x * x + y * y + z * z; }
    float Length() const   { return std::sqrt(LengthSq()); }

    Vec3 Normalized() const {
        float len = Length();
        return (len > 1e-6f) ? (*this / len) : Vec3{ 0.0f, 0.0f, 0.0f };
    }

    static float Dot(const Vec3& a, const Vec3& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    static Vec3 Cross(const Vec3& a, const Vec3& b) {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    }
};

struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
    static Quat Identity() { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
};

struct Transform {
    Vec3 position = { 0.0f, 0.0f, 0.0f };
    Quat rotation = Quat::Identity();
};

// Handle generacional: evita colisiones si un índice se destruye y se recicla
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
using SurfaceTag       = uint16_t; // Puente hacia AudioEngine (Metal, Roca, Madera, etc.)

} // namespace Engine

