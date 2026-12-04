#include "SandboxDebug.h"
#include "SandboxCommon.h"
#include "SandboxPlayer.h"
#include "SandboxProps.h"
#include "SandboxGravityGun.h"
#include "../tools/DrawKit.h"
#include "../tools/MeshKit.h"
#include "../tools/PhysicsKit.h"

static bool s_drawCollisionDebug = true;

void SbDebug_Toggle()  { s_drawCollisionDebug = !s_drawCollisionDebug; }
bool SbDebug_Enabled() { return s_drawCollisionDebug; }

static DrawDebugShapeKind ToDebugShapeKind(PhysBodyKind kind) {
    switch (kind) {
        case PhysBodyKind::Sphere:   return DrawDebugShapeKind::Sphere;
        case PhysBodyKind::Cylinder: return DrawDebugShapeKind::Cylinder;
        case PhysBodyKind::Capsule:  return DrawDebugShapeKind::Capsule;
        case PhysBodyKind::Box:
        case PhysBodyKind::Mesh:
        default:                     return DrawDebugShapeKind::Box;
    }
}

static void DrawBodyCenterOfMassAndAxes(uint32_t bodyId, bool isHeld) {
    PhysVec3 rawPos{};
    PhysVec3 rawRot{};
    if (!PhysicsKit_GetTransform(bodyId, rawPos, rawRot)) return;

    Vector3 center = SbToRay(rawPos);
    if (!isHeld && !SbPlayer_IsInFrontAndNear(center, 20.0f)) return;
    Quaternion rot = SbEulerDegToQuat(rawRot);

    Color comColor = isHeld ? YELLOW : RED;
    DrawSphereWires(center, 0.12f, 8, 8, comColor);

    float axisLen = 0.45f;
    Vector3 xAxis = Vector3Add(center, Vector3Scale(Vector3RotateByQuaternion({ 1.0f, 0.0f, 0.0f }, rot), axisLen));
    Vector3 yAxis = Vector3Add(center, Vector3Scale(Vector3RotateByQuaternion({ 0.0f, 1.0f, 0.0f }, rot), axisLen));
    Vector3 zAxis = Vector3Add(center, Vector3Scale(Vector3RotateByQuaternion({ 0.0f, 0.0f, 1.0f }, rot), axisLen));

    DrawLine3D(center, xAxis, RED);
    DrawLine3D(center, yAxis, GREEN);
    DrawLine3D(center, zAxis, BLUE);
}

static void DrawBodyDebugShape(uint32_t bodyId, Color color, bool isHeld) {
    if (bodyId == 0) return;

    PhysVec3 rawPos{};
    PhysVec3 rawRot{};
    PhysBodyDesc desc{};
    if (!PhysicsKit_GetTransform(bodyId, rawPos, rawRot)) return;
    if (!isHeld && !SbPlayer_IsInFrontAndNear(SbToRay(rawPos), 80.0f)) return;
    if (!PhysicsKit_GetBodyDesc(bodyId, desc)) return;

    DrawKit_DrawDebugShape(
        ToDebugShapeKind(desc.kind),
        SbToRay(rawPos),
        SbEulerDegToQuat(rawRot),
        { desc.size.x, desc.size.y, desc.size.z },
        desc.radius,
        desc.height,
        color
    );

    DrawBodyCenterOfMassAndAxes(bodyId, isHeld);
}

void SbDebug_Draw(Vector3 camPos, Vector3 forward) {
    if (!s_drawCollisionDebug) return;

    MeshKit_DrawDebug();

    if (SbPlayer_BodyId() != 0) {
        DrawBodyDebugShape(SbPlayer_BodyId(), GREEN, false);
    }

    uint32_t held = SbGun_Held();
    for (const auto &prop : SbProps_All()) {
        bool isHeld = (prop.bodyId == held);
        DrawBodyDebugShape(prop.bodyId, isHeld ? YELLOW : ORANGE, isHeld);
    }

    SbGun_DrawDebug(camPos, forward);
}
