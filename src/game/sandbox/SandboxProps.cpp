#include "SandboxProps.h"
#include "SandboxCommon.h"
#include "SandboxPlayer.h"
#include "../tools/DrawKit.h"
#include <cmath>

static std::vector<PhysPropRender> s_physProps;
static int s_spawnShapeMode = 0;

static const char *GetShapeModeName(int mode) {
    switch (mode) {
        case 0:  return "CAJA";
        case 1:  return "CILINDRO";
        case 2:  return "ESFERA";
        case 3:  return "CAPSULA";
        default: return "CAJA";
    }
}

void SbProps_SetupMaterials() {
    DrawKit_SetMaterial("perro",     "Textures/a.png", WHITE, 1.0f);
    DrawKit_SetMaterial("gato_boom", "Textures/a.png", WHITE, 1.0f);
}

void SbProps_Clear() { s_physProps.clear(); }

const std::vector<PhysPropRender> &SbProps_All() { return s_physProps; }

bool SbProps_IsKnown(uint32_t bodyId) {
    if (bodyId == 0) return false;
    for (const auto &prop : s_physProps) {
        if (prop.bodyId == bodyId) return true;
    }
    return false;
}

uint32_t SbProps_SpawnDynamic(PhysBodyKind shapeKind, Vector3 pos, Vector3 halfExtents, float mass, Color color,
                              const char *materialName, const char *textureFile) {
    PhysBodyDesc desc{};
    desc.name        = "dynamic_prop";
    desc.kind        = shapeKind;
    desc.motion      = PhysMotionType::Dynamic;
    desc.pos         = SbToPhys(pos);
    desc.rotDeg      = { 15.0f, 25.0f, 10.0f };
    desc.vel         = { 0.0f, 0.0f, 0.0f };
    desc.mass        = mass;
    desc.friction    = 0.6f;
    desc.restitution = 0.15f;

    switch (shapeKind) {
        case PhysBodyKind::Box:
            desc.size = { halfExtents.x * 2.0f, halfExtents.y * 2.0f, halfExtents.z * 2.0f };
            break;
        case PhysBodyKind::Sphere:
            desc.radius = halfExtents.x;
            break;
        case PhysBodyKind::Cylinder:
        case PhysBodyKind::Capsule:
        default:
            desc.radius = halfExtents.x;
            desc.height = halfExtents.y * 2.0f;
            break;
    }

    uint32_t bodyId = PhysicsKit_CreateBody(desc);
    if (bodyId != 0) {
        s_physProps.emplace_back(bodyId, shapeKind, halfExtents, color, materialName, textureFile);
    }
    return bodyId;
}

void SbProps_CycleSpawnShape() {
    s_spawnShapeMode = (s_spawnShapeMode + 1) % 4;
    TraceLog(LOG_INFO, "[PhysicsTest] Forma de spawn: %s", GetShapeModeName(s_spawnShapeMode));
}

void SbProps_SpawnSelectedAt(Vector3 pos) {
    switch (s_spawnShapeMode) {
        case 0:
            SbProps_SpawnDynamic(PhysBodyKind::Box,      pos, { 0.75f, 0.75f, 0.75f }, 3.0f, WHITE, "perro", nullptr);
            break;
        case 1:
            SbProps_SpawnDynamic(PhysBodyKind::Cylinder, pos, { 0.60f, 0.90f, 0.0f  }, 3.5f, WHITE, "perro", nullptr);
            break;
        case 2:
            SbProps_SpawnDynamic(PhysBodyKind::Sphere,   pos, { 0.75f, 0.0f,  0.0f  }, 2.5f, WHITE, "perro", nullptr);
            break;
        case 3:
            SbProps_SpawnDynamic(PhysBodyKind::Capsule,  pos, { 0.50f, 0.75f, 0.0f  }, 3.0f, WHITE, nullptr, "Textures/a.png");
            break;
        default:
            SbProps_SpawnDynamic(PhysBodyKind::Box,      pos, { 0.75f, 0.75f, 0.75f }, 3.0f, WHITE, "perro", nullptr);
            break;
    }
}

void SbProps_SpawnTestSet() {
    for (int i = 0; i < 3; ++i) {
        SbProps_SpawnDynamic(PhysBodyKind::Box, { -4.0f + i * 2.2f, 1.2f, 7.0f },
                             { 0.75f, 0.75f, 0.75f }, 3.0f, WHITE, "perro", nullptr);
    }
    for (int i = 0; i < 3; ++i) {
        SbProps_SpawnDynamic(PhysBodyKind::Cylinder, { -4.0f + i * 2.2f, 2.2f + i * 0.6f, 4.5f },
                             { 0.60f, 0.90f, 0.0f }, 3.5f, WHITE, "perro", nullptr);
    }
    for (int i = 0; i < 3; ++i) {
        SbProps_SpawnDynamic(PhysBodyKind::Sphere, { 2.5f + i * 2.2f, 1.5f + i * 0.5f, 7.0f },
                             { 0.75f, 0.0f, 0.0f }, 2.5f, WHITE, "perro", nullptr);
    }
    for (int i = 0; i < 3; ++i) {
        SbProps_SpawnDynamic(PhysBodyKind::Capsule, { 2.5f + i * 2.2f, 2.0f + i * 0.5f, 4.5f },
                             { 0.50f, 0.75f, 0.0f }, 3.0f, WHITE, nullptr, "Textures/a.png");
    }
}

static void DrawSinglePropOriented(const PhysPropRender &prop, Vector3 pos, Quaternion rot, bool isHeld) {
    Vector3 he = prop.halfExtents;
    // La fisica trata height como altura TOTAL (cilindro = he.y - radio). Dibujar igual.
    float capHalf = fmaxf(0.0f, he.y - he.x);

    if (prop.materialName && prop.materialName[0] != '\0') {
        switch (prop.shapeKind) {
            case PhysBodyKind::Box:      DrawKit_DrawBoxMat(pos, rot, he, prop.materialName, isHeld); return;
            case PhysBodyKind::Cylinder: DrawKit_DrawCylinderMat(pos, rot, he.x, he.y, prop.materialName, isHeld); return;
            case PhysBodyKind::Sphere:   DrawKit_DrawSphereMat(pos, rot, he.x, prop.materialName, isHeld); return;
            case PhysBodyKind::Capsule:  DrawKit_DrawCapsuleMat(pos, rot, he.x, capHalf, prop.materialName, isHeld); return;
            default:                     DrawKit_DrawBoxMat(pos, rot, { 0.5f, 0.5f, 0.5f }, prop.materialName, isHeld); return;
        }
    }

    if (prop.textureFile && prop.textureFile[0] != '\0') {
        switch (prop.shapeKind) {
            case PhysBodyKind::Box:      DrawKit_DrawBoxFile(pos, rot, he, prop.textureFile, prop.color, isHeld); return;
            case PhysBodyKind::Cylinder: DrawKit_DrawCylinderFile(pos, rot, he.x, he.y, prop.textureFile, prop.color, isHeld); return;
            case PhysBodyKind::Sphere:   DrawKit_DrawSphereFile(pos, rot, he.x, prop.textureFile, prop.color, isHeld); return;
            case PhysBodyKind::Capsule:  DrawKit_DrawCapsuleFile(pos, rot, he.x, capHalf, prop.textureFile, prop.color, isHeld); return;
            default:                     DrawKit_DrawBoxFile(pos, rot, { 0.5f, 0.5f, 0.5f }, prop.textureFile, prop.color, isHeld); return;
        }
    }

    switch (prop.shapeKind) {
        case PhysBodyKind::Box:      DrawKit_DrawBox(pos, rot, he, prop.color, isHeld); break;
        case PhysBodyKind::Cylinder: DrawKit_DrawCylinder(pos, rot, he.x, he.y, prop.color, isHeld); break;
        case PhysBodyKind::Sphere:   DrawKit_DrawSphere(pos, rot, he.x, prop.color, isHeld); break;
        case PhysBodyKind::Capsule:  DrawKit_DrawCapsule(pos, rot, he.x, capHalf, prop.color, isHeld); break;
        default:                     DrawKit_DrawBox(pos, rot, { 0.5f, 0.5f, 0.5f }, prop.color, isHeld); break;
    }
}

void SbProps_Draw(uint32_t heldBodyId) {
    for (const auto &prop : s_physProps) {
        if (prop.bodyId == 0) continue;
        PhysVec3 rawPos{};
        PhysVec3 rawRot{};
        if (!PhysicsKit_GetTransform(prop.bodyId, rawPos, rawRot)) continue;

        Vector3 pos = SbToRay(rawPos);
        bool isHeld = (prop.bodyId == heldBodyId);
        if (!isHeld && !SbPlayer_IsInFrontAndNear(pos, 1.0e6f)) continue;
        Quaternion rot = SbEulerDegToQuat(rawRot);
        DrawSinglePropOriented(prop, pos, rot, isHeld);
    }
}
