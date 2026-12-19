#include "PropKit.h"
#include "DrawKit.h"
#include "LightKit.h"
#include "Display.h"
#include <raymath.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace {

std::vector<PropKitInstance>         g_props;
std::unordered_map<uint32_t, size_t> g_idToIndex;
uint32_t                             g_nextPropId = 1;

// Converts a Raylib Vector3 into a PhysVec3.
static PhysVec3 ToPhys(Vector3 v) {
    return { v.x, v.y, v.z };
}

// Converts a PhysVec3 into a Raylib Vector3.
static Vector3 ToRay(PhysVec3 v) {
    return { v.x, v.y, v.z };
}

// Converts Euler angles in degrees into a Raylib Quaternion.
static Quaternion ToQuatDeg(Vector3 deg) {
    return QuaternionFromEuler(deg.x * DEG2RAD, deg.y * DEG2RAD, deg.z * DEG2RAD);
}

// Computes the world-space position of a prop's attached light offset.
static Vector3 ComputeWorldLightPos(const PropKitInstance &p) {
    Quaternion q = ToQuatDeg(p.rotDeg);
    Vector3 rotatedOffset = Vector3RotateByQuaternion(p.desc.lightOffset, q);
    return Vector3Add(p.pos, rotatedOffset);
}

// Creates, updates, or destroys the LightKit point light associated with a prop.
static void SyncPropLight(PropKitInstance &p) {
    if (!p.desc.emitsLight) {
        if (p.lightId != 0) {
            LightKit_Destroy(p.lightId);
            p.lightId = 0;
        }
        return;
    }

    if (p.lightId == 0) {
        LightKitDesc ldesc{};
        ldesc.type     = LightKitType::Point;
        ldesc.position = ComputeWorldLightPos(p);
        ldesc.target   = p.pos;
        ldesc.color    = p.desc.lightColor;
        ldesc.enabled  = p.active && p.desc.lightEnabled;
        p.lightId      = LightKit_Create(ldesc);
        return;
    }

    LightKit_SetPosition(p.lightId, ComputeWorldLightPos(p));
    LightKit_SetColor(p.lightId, p.desc.lightColor);
    LightKit_SetEnabled(p.lightId, p.active && p.desc.lightEnabled);
}

// Destroys the light and physics body owned by a prop instance.
static void DestroyPropResources(PropKitInstance &p) {
    if (p.lightId != 0) {
        LightKit_Destroy(p.lightId);
        p.lightId = 0;
    }
    if (p.bodyId != 0) {
        PhysicsKit_DestroyBody(p.bodyId);
        p.bodyId = 0;
    }
}

// Returns a mutable pointer to the prop instance matching propId, or nullptr if not found.
static PropKitInstance *FindMutableById(uint32_t propId) {
    auto it = g_idToIndex.find(propId);
    if (it == g_idToIndex.end() || it->second >= g_props.size()) return nullptr;
    return &g_props[it->second];
}

// Draws a prop's 3D model or primitive geometry with its configured material, texture, or color.
static void DrawPropGeometry(const PropKitInstance &p, bool isHeld, bool isSelected) {
    Quaternion rot = ToQuatDeg(p.rotDeg);
    Vector3 he = p.desc.halfExtents;
    float radius = std::max(0.05f, he.x);
    float halfH  = std::max(0.05f, he.y);
    float capHalf = fmaxf(0.0f, halfH - radius);

    if (p.desc.modelPath && p.desc.modelPath[0] != '\0') {
        if (p.desc.materialName && p.desc.materialName[0] != '\0') {
            DrawKit_DrawModelMat(p.desc.modelPath, p.pos, rot, p.desc.scale, p.desc.materialName, isHeld || isSelected);
        } else {
            DrawKit_DrawModel(p.desc.modelPath, p.pos, rot, p.desc.scale, p.desc.color, isHeld || isSelected);
        }
        return;
    }

    if (p.desc.materialName && p.desc.materialName[0] != '\0') {
        switch (p.desc.kind) {
            case PhysBodyKind::Box:      DrawKit_DrawBoxMat(p.pos, rot, he, p.desc.materialName, isHeld); return;
            case PhysBodyKind::Cylinder: DrawKit_DrawCylinderMat(p.pos, rot, radius, halfH, p.desc.materialName, isHeld); return;
            case PhysBodyKind::Sphere:   DrawKit_DrawSphereMat(p.pos, rot, radius, p.desc.materialName, isHeld); return;
            case PhysBodyKind::Capsule:  DrawKit_DrawCapsuleMat(p.pos, rot, radius, capHalf, p.desc.materialName, isHeld); return;
            default:                     DrawKit_DrawBoxMat(p.pos, rot, he, p.desc.materialName, isHeld); return;
        }
    }

    if (p.desc.textureFile && p.desc.textureFile[0] != '\0') {
        switch (p.desc.kind) {
            case PhysBodyKind::Box:      DrawKit_DrawBoxFile(p.pos, rot, he, p.desc.textureFile, p.desc.color, isHeld); return;
            case PhysBodyKind::Cylinder: DrawKit_DrawCylinderFile(p.pos, rot, radius, halfH, p.desc.textureFile, p.desc.color, isHeld); return;
            case PhysBodyKind::Sphere:   DrawKit_DrawSphereFile(p.pos, rot, radius, p.desc.textureFile, p.desc.color, isHeld); return;
            case PhysBodyKind::Capsule:  DrawKit_DrawCapsuleFile(p.pos, rot, radius, capHalf, p.desc.textureFile, p.desc.color, isHeld); return;
            default:                     DrawKit_DrawBoxFile(p.pos, rot, he, p.desc.textureFile, p.desc.color, isHeld); return;
        }
    }

    switch (p.desc.kind) {
        case PhysBodyKind::Box:      DrawKit_DrawBox(p.pos, rot, he, p.desc.color, isHeld); break;
        case PhysBodyKind::Cylinder: DrawKit_DrawCylinder(p.pos, rot, radius, halfH, p.desc.color, isHeld); break;
        case PhysBodyKind::Sphere:   DrawKit_DrawSphere(p.pos, rot, radius, p.desc.color, isHeld); break;
        case PhysBodyKind::Capsule:  DrawKit_DrawCapsule(p.pos, rot, radius, capHalf, p.desc.color, isHeld); break;
        default:                     DrawKit_DrawBox(p.pos, rot, he, p.desc.color, isHeld); break;
    }
}

// Draws a wireframe debug hitbox outline for a prop's physics body or fallback extents.
static void DrawPropHitbox(const PropKitInstance &p, bool isSelected) {
    PhysBodyDesc bdesc{};
    if (p.bodyId != 0 && PhysicsKit_GetBodyDesc(p.bodyId, bdesc)) {
        DrawDebugShapeKind dk = DrawDebugShapeKind::Box;
        switch (bdesc.kind) {
            case PhysBodyKind::Sphere:   dk = DrawDebugShapeKind::Sphere; break;
            case PhysBodyKind::Cylinder: dk = DrawDebugShapeKind::Cylinder; break;
            case PhysBodyKind::Capsule:  dk = DrawDebugShapeKind::Capsule; break;
            case PhysBodyKind::Box:
            case PhysBodyKind::Mesh:
            default:                     dk = DrawDebugShapeKind::Box; break;
        }
        DrawKit_DrawDebugShape(
            dk,
            p.pos,
            ToQuatDeg(p.rotDeg),
            { bdesc.size.x, bdesc.size.y, bdesc.size.z },
            bdesc.radius,
            bdesc.height,
            isSelected ? YELLOW : LIME
        );
        return;
    }

    DrawKit_DrawDebugShape(
        DrawDebugShapeKind::Box,
        p.pos,
        ToQuatDeg(p.rotDeg),
        { p.desc.halfExtents.x * 2.0f, p.desc.halfExtents.y * 2.0f, p.desc.halfExtents.z * 2.0f },
        p.desc.halfExtents.x,
        p.desc.halfExtents.y * 2.0f,
        isSelected ? YELLOW : LIME
    );
}

} // namespace

// Clears all prop instances and resets the prop ID counter.
void PropKit_Init() {
    PropKit_Clear();
    g_nextPropId = 1;
}

// Destroys all props and their associated physics bodies and lights.
void PropKit_Clear() {
    for (auto &p : g_props) {
        DestroyPropResources(p);
    }
    g_props.clear();
    g_idToIndex.clear();
}

// Shuts down PropKit and clears all prop resources.
void PropKit_Shutdown() {
    PropKit_Clear();
    g_nextPropId = 1;
}

// Creates a physics body and optional light for desc, returning the new prop ID (or 0 on failure).
uint32_t PropKit_Spawn(const PropKitDesc &desc) {
    PhysBodyDesc bdesc{};
    bdesc.name     = desc.name ? desc.name : "prop";
    bdesc.kind     = desc.kind;
    bdesc.motion   = desc.motion;
    bdesc.pos      = ToPhys(desc.pos);
    bdesc.rotDeg   = ToPhys(desc.rotDeg);
    bdesc.isSensor = desc.isSensor;
    bdesc.ownerId  = desc.ownerId;

    float radius = std::max(0.05f, desc.halfExtents.x);
    float halfH  = std::max(0.05f, desc.halfExtents.y);

    switch (desc.kind) {
        case PhysBodyKind::Box:
            bdesc.size = {
                std::max(0.1f, desc.halfExtents.x * 2.0f),
                std::max(0.1f, desc.halfExtents.y * 2.0f),
                std::max(0.1f, desc.halfExtents.z * 2.0f)
            };
            break;
        case PhysBodyKind::Sphere:
            bdesc.radius = radius;
            break;
        case PhysBodyKind::Cylinder:
        case PhysBodyKind::Capsule:
        default:
            bdesc.radius = radius;
            bdesc.height = halfH * 2.0f;
            break;
    }

    uint32_t bodyId = PhysicsKit_CreateBody(bdesc);
    if (bodyId == 0) return 0;

    PropKitInstance inst{};
    inst.id     = g_nextPropId++;
    inst.bodyId = bodyId;
    inst.desc   = desc;
    inst.pos    = desc.pos;
    inst.rotDeg = desc.rotDeg;
    inst.active = true;

    SyncPropLight(inst);

    size_t idx = g_props.size();
    g_props.push_back(inst);
    g_idToIndex[inst.id] = idx;
    return inst.id;
}

// Destroys the prop matching propId and removes it from the registry.
bool PropKit_Destroy(uint32_t propId) {
    auto it = g_idToIndex.find(propId);
    if (it == g_idToIndex.end() || it->second >= g_props.size()) return false;

    size_t idx = it->second;
    DestroyPropResources(g_props[idx]);

    size_t last = g_props.size() - 1;
    g_idToIndex.erase(it);
    if (idx != last) {
        g_props[idx] = std::move(g_props[last]);
        g_idToIndex[g_props[idx].id] = idx;
    }
    g_props.pop_back();
    return true;
}

// Activates or deactivates a prop, its physics body, and its attached light.
bool PropKit_SetActive(uint32_t propId, bool active) {
    PropKitInstance *p = FindMutableById(propId);
    if (!p) return false;

    p->active = active;
    if (p->bodyId != 0) {
        PhysicsKit_SetActive(p->bodyId, active);
    }
    SyncPropLight(*p);
    return true;
}

// Updates a prop's position and Euler rotation in both PropKit and PhysicsKit.
bool PropKit_SetTransform(uint32_t propId, Vector3 pos, Vector3 rotDeg) {
    PropKitInstance *p = FindMutableById(propId);
    if (!p) return false;

    p->pos = pos;
    p->rotDeg = rotDeg;
    if (p->bodyId != 0) {
        PhysicsKit_SetTransform(p->bodyId, ToPhys(pos), ToPhys(rotDeg));
    }
    SyncPropLight(*p);
    return true;
}

// Retrieves a prop's current position and Euler rotation in degrees.
bool PropKit_GetTransform(uint32_t propId, Vector3 &outPos, Vector3 &outRotDeg) {
    const PropKitInstance *p = PropKit_GetById(propId);
    if (!p) return false;
    outPos = p->pos;
    outRotDeg = p->rotDeg;
    return true;
}

// Enables or disables light emission on a prop and synchronizes its light state.
bool PropKit_SetLightEnabled(uint32_t propId, bool enabled) {
    PropKitInstance *p = FindMutableById(propId);
    if (!p) return false;

    p->desc.emitsLight = p->desc.emitsLight || enabled;
    p->desc.lightEnabled = enabled;
    SyncPropLight(*p);
    return true;
}

// Returns true if propId exists and currently has light emission enabled.
bool PropKit_IsLightEnabled(uint32_t propId) {
    const PropKitInstance *p = PropKit_GetById(propId);
    return p ? (p->desc.emitsLight && p->desc.lightEnabled) : false;
}

// Sets the light color on a prop and synchronizes its attached light.
bool PropKit_SetLightColor(uint32_t propId, Color color) {
    PropKitInstance *p = FindMutableById(propId);
    if (!p) return false;

    p->desc.lightColor = color;
    SyncPropLight(*p);
    return true;
}

// Returns a read-only pointer to the prop matching propId, or nullptr if not found.
const PropKitInstance *PropKit_GetById(uint32_t propId) {
    auto it = g_idToIndex.find(propId);
    if (it == g_idToIndex.end() || it->second >= g_props.size()) return nullptr;
    return &g_props[it->second];
}

// Returns a read-only pointer to the prop associated with bodyId, or nullptr if not found.
const PropKitInstance *PropKit_GetByBodyId(uint32_t bodyId) {
    if (bodyId == 0) return nullptr;
    for (const auto &p : g_props) {
        if (p.bodyId == bodyId) return &p;
    }
    return nullptr;
}

// Returns the total number of registered prop instances.
size_t PropKit_Count() {
    return g_props.size();
}

// Returns a read-only pointer to the prop at index, or nullptr if out of range.
const PropKitInstance *PropKit_Get(size_t index) {
    if (index >= g_props.size()) return nullptr;
    return &g_props[index];
}

// Syncs prop transforms from physics bodies and updates attached lights.
void PropKit_Update(float dt) {
    (void)dt;
    bool anyLightChanged = false;

    for (auto &p : g_props) {
        if (!p.active) continue;

        if (p.bodyId != 0) {
            PhysVec3 rawPos{};
            PhysVec3 rawRot{};
            if (PhysicsKit_GetTransform(p.bodyId, rawPos, rawRot)) {
                p.pos = ToRay(rawPos);
                p.rotDeg = ToRay(rawRot);
            }
        }

        if (p.desc.emitsLight) {
            SyncPropLight(p);
            anyLightChanged = true;
        }
    }

    if (anyLightChanged) {
        LightKit_SyncAll();
    }
}

// Renders active props along with optional hitboxes, selection outlines, and light gizmos.
void PropKit_Draw(uint32_t heldBodyId, uint32_t selectedPropId, bool drawHitboxes) {
    const bool shadowPass = Display_IsShadowPass();
    for (const auto &p : g_props) {
        if (!p.active) continue;
        // Sensor props (e.g. flashlight anchor) must not block shadow maps.
        if (shadowPass && p.desc.isSensor) continue;

        bool isHeld = (heldBodyId != 0 && p.bodyId == heldBodyId);
        bool isSelected = (selectedPropId != 0 && p.id == selectedPropId);

        DrawPropGeometry(p, isHeld, isSelected);

        if (!shadowPass) {
            if (drawHitboxes || isSelected) {
                DrawPropHitbox(p, isSelected);
            }

            if (p.desc.emitsLight && p.desc.lightEnabled) {
                Vector3 lpos = ComputeWorldLightPos(p);
                DrawSphereWires(lpos, 0.14f, 8, 8, p.desc.lightColor);
            }
        }
    }
}
