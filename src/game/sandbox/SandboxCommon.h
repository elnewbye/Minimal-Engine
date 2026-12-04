#ifndef SANDBOX_COMMON_H
#define SANDBOX_COMMON_H

#include <raylib.h>
#include <raymath.h>
#include "../tools/PhysicsKit.h"

// Conversiones compartidas entre los modulos del sandbox.
inline PhysVec3 SbToPhys(Vector3 v) { return { v.x, v.y, v.z }; }
inline Vector3  SbToRay(PhysVec3 v) { return { v.x, v.y, v.z }; }
inline Quaternion SbEulerDegToQuat(PhysVec3 deg) {
    return QuaternionFromEuler(deg.x * DEG2RAD, deg.y * DEG2RAD, deg.z * DEG2RAD);
}

#endif
