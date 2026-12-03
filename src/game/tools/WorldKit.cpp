#include "WorldKit.h"
#include "Audio.h"
#include "PhysicsKit.h"
#include "tools/DrawKit.h"
#include "raylib.h"
#include "raymath.h"
#include <vector>
#include <unordered_map>
#include <cstring>
#include <algorithm>
#include "rlgl.h"

namespace {

std::vector<WorldPieceInstance>        g_pieces;
std::unordered_map<uint32_t, uint32_t> g_runtimeToBody;
uint32_t                               g_nextId = 1;

Color ToRlColor(uint32_t rgba) {
    return Color{
        static_cast<unsigned char>((rgba >> 24) & 0xFF),
        static_cast<unsigned char>((rgba >> 16) & 0xFF),
        static_cast<unsigned char>((rgba >> 8)  & 0xFF),
        static_cast<unsigned char>(rgba & 0xFF)
    };
}

PhysMotionType ResolveMotion(const WorldPieceDesc &desc) {
    if (!desc.staticBody) return PhysMotionType::Dynamic;
    return PhysMotionType::Static;
}

PhysBodyKind ResolveBodyKind(WorldPieceKind kind) {
    switch (kind) {
        case WorldPieceKind::Sphere:
            return PhysBodyKind::Sphere;
        case WorldPieceKind::Capsule:
            return PhysBodyKind::Capsule;
        case WorldPieceKind::Cylinder:
        case WorldPieceKind::Pipe:
        case WorldPieceKind::Cone:
            return PhysBodyKind::Cylinder;
        case WorldPieceKind::Box:
        case WorldPieceKind::Ramp:
        case WorldPieceKind::Arch:
        case WorldPieceKind::Stairs:
        case WorldPieceKind::Zone:
        case WorldPieceKind::Mesh:
        default:
            return PhysBodyKind::Box;
    }
}

PhysVec3 ResolveBodySize(const WorldPieceDesc &desc) {
    if (desc.kind == WorldPieceKind::Mesh && desc.modelPath && desc.modelPath[0] != '\0') {
        Model m = DrawKit_GetModel(desc.modelPath);
        if (m.meshCount > 0) {
            BoundingBox bb = GetModelBoundingBox(m);
            float sx = std::max(0.2f, (bb.max.x - bb.min.x) * desc.scale.x);
            float sy = std::max(0.2f, (bb.max.y - bb.min.y) * desc.scale.y);
            float sz = std::max(0.2f, (bb.max.z - bb.min.z) * desc.scale.z);
            return { sx, sy, sz };
        }
    }
    return { desc.size.x, desc.size.y, desc.size.z };
}

void CreatePhysicsBodyIfNeeded(WorldPieceInstance &inst) {
    const WorldPieceDesc &desc = inst.desc;
    if (!desc.solid && desc.kind != WorldPieceKind::Zone) return;

    PhysBodyDesc bdesc;
    bdesc.name        = desc.name ? desc.name : "world_piece";
    bdesc.kind        = ResolveBodyKind(desc.kind);
    bdesc.motion      = ResolveMotion(desc);
    bdesc.pos         = { desc.pos.x, desc.pos.y, desc.pos.z };
    bdesc.rotDeg      = { desc.rotDeg.x, desc.rotDeg.y, desc.rotDeg.z };
    bdesc.size        = ResolveBodySize(desc);
    bdesc.radius      = desc.radius;
    bdesc.height      = desc.height;
    bdesc.mass        = desc.mass;
    bdesc.friction    = desc.friction;
    bdesc.restitution = desc.restitution;
    bdesc.isSensor    = (!desc.solid || desc.kind == WorldPieceKind::Zone);
    bdesc.ownerId     = inst.runtimeId;

    uint32_t bodyId = PhysicsKit_CreateBody(bdesc);
    inst.physBodyId = bodyId;
    if (bodyId != 0) {
        g_runtimeToBody[inst.runtimeId] = bodyId;
    }
}

void SyncDynamicPieceFromPhysics(WorldPieceInstance &inst) {
    if (inst.physBodyId == 0) return;
    PhysVec3 p{};
    PhysVec3 r{};
    if (PhysicsKit_GetTransform(inst.physBodyId, p, r)) {
        inst.desc.pos    = { p.x, p.y, p.z };
        inst.desc.rotDeg = { r.x, r.y, r.z };
    }
}

WorldPieceInstance *FindMutableById(uint32_t id) {
    for (auto &inst : g_pieces) {
        if (inst.runtimeId == id) return &inst;
    }
    return nullptr;
}

void DrawSinglePiece(const WorldPieceInstance &inst) {
    if (!inst.active || !inst.desc.visible) return;
    const WorldPieceDesc &d = inst.desc;
    Color col = ToRlColor(d.color);
    Color acc = ToRlColor(d.accentColor);

    if (d.kind == WorldPieceKind::Mesh) {
        if (d.modelPath && d.modelPath[0] != '\0') {
            Vector3 pos   = { d.pos.x, d.pos.y, d.pos.z };
            Quaternion rot = QuaternionFromEuler(
                d.rotDeg.x * DEG2RAD,
                d.rotDeg.y * DEG2RAD,
                d.rotDeg.z * DEG2RAD
            );
            Vector3 scl = { d.scale.x, d.scale.y, d.scale.z };

            if (d.material && d.material[0] != '\0') {
                DrawKit_DrawModelMat(d.modelPath, pos, rot, scl, d.material, d.wireframe);
            } else {
                DrawKit_DrawModel(d.modelPath, pos, rot, scl, col, d.wireframe);
            }
        }
        return;
    }

    rlPushMatrix();
    rlTranslatef(d.pos.x, d.pos.y, d.pos.z);
    rlRotatef(d.rotDeg.y, 0.0f, 1.0f, 0.0f);
    rlRotatef(d.rotDeg.x, 1.0f, 0.0f, 0.0f);
    rlRotatef(d.rotDeg.z, 0.0f, 0.0f, 1.0f);

    switch (d.kind) {
        case WorldPieceKind::Box:
        case WorldPieceKind::Ramp: {
            if (d.wireframe) {
                DrawCubeWires(Vector3{ 0.0f, 0.0f, 0.0f }, d.size.x, d.size.y, d.size.z, col);
            } else {
                DrawCube(Vector3{ 0.0f, 0.0f, 0.0f }, d.size.x, d.size.y, d.size.z, col);
            }
            break;
        }
        case WorldPieceKind::Cylinder: {
            if (d.wireframe) {
                DrawCylinderWires(Vector3{ 0.0f, 0.0f, 0.0f }, d.radius, d.radius, d.height, 20, col);
            } else {
                DrawCylinder(Vector3{ 0.0f, 0.0f, 0.0f }, d.radius, d.radius, d.height, 20, col);
            }
            break;
        }
        case WorldPieceKind::Sphere: {
            if (d.wireframe) {
                DrawSphereWires(Vector3{ 0.0f, 0.0f, 0.0f }, d.radius, 16, 16, col);
            } else {
                DrawSphere(Vector3{ 0.0f, 0.0f, 0.0f }, d.radius, col);
            }
            break;
        }
        case WorldPieceKind::Capsule: {
            float cylH = std::max(0.1f, d.height - d.radius * 2.0f);
            float half = cylH * 0.5f;
            if (d.wireframe) {
                DrawCylinderWires(Vector3{ 0.0f, 0.0f, 0.0f }, d.radius, d.radius, cylH, 16, col);
                DrawSphereWires(Vector3{ 0.0f,  half, 0.0f }, d.radius, 12, 12, col);
                DrawSphereWires(Vector3{ 0.0f, -half, 0.0f }, d.radius, 12, 12, col);
            } else {
                DrawCylinder(Vector3{ 0.0f, 0.0f, 0.0f }, d.radius, d.radius, cylH, 16, col);
                DrawSphere(Vector3{ 0.0f,  half, 0.0f }, d.radius, col);
                DrawSphere(Vector3{ 0.0f, -half, 0.0f }, d.radius, col);
            }
            break;
        }
        case WorldPieceKind::Cone: {
            if (d.wireframe) {
                DrawCylinderWires(Vector3{ 0.0f, 0.0f, 0.0f }, 0.02f, d.radius, d.height, 20, col);
            } else {
                DrawCylinder(Vector3{ 0.0f, 0.0f, 0.0f }, 0.02f, d.radius, d.height, 20, col);
            }
            break;
        }
        case WorldPieceKind::Pipe: {
            float ringH = std::max(0.12f, d.height * 0.08f);
            DrawCylinder(Vector3{ 0.0f, 0.0f, 0.0f }, d.radius, d.radius, d.height, 20, col);
            DrawCylinder(Vector3{ 0.0f,  d.height * 0.5f - ringH * 0.5f, 0.0f },
                         d.radius * 1.12f, d.radius * 1.12f, ringH, 20, acc);
            DrawCylinder(Vector3{ 0.0f, -d.height * 0.5f + ringH * 0.5f, 0.0f },
                         d.radius * 1.12f, d.radius * 1.12f, ringH, 20, acc);
            break;
        }
        case WorldPieceKind::Arch: {
            float postW = std::max(0.25f, d.size.z);
            float beamH = std::max(0.25f, d.size.y * 0.2f);
            float postH = std::max(0.25f, d.size.y - beamH);
            float halfSpan = d.size.x * 0.5f - postW * 0.5f;

            DrawCube(Vector3{ -halfSpan, -beamH * 0.5f, 0.0f }, postW, postH, postW, col);
            DrawCube(Vector3{  halfSpan, -beamH * 0.5f, 0.0f }, postW, postH, postW, col);
            DrawCube(Vector3{  0.0f, postH * 0.5f, 0.0f }, d.size.x, beamH, postW, acc);
            break;
        }
        case WorldPieceKind::Stairs: {
            int n = std::max(1, d.steps);
            float stepH = d.size.y / static_cast<float>(n);
            float stepD = d.size.z / static_cast<float>(n);
            for (int i = 0; i < n; ++i) {
                float curH = stepH * static_cast<float>(i + 1);
                float zOff = -d.size.z * 0.5f + stepD * (static_cast<float>(i) + 0.5f);
                float yOff = -d.size.y * 0.5f + curH * 0.5f;
                DrawCube(Vector3{ 0.0f, yOff, zOff }, d.size.x, curH, stepD, col);
            }
            break;
        }
        case WorldPieceKind::Zone: {
            DrawCubeWires(Vector3{ 0.0f, 0.0f, 0.0f }, d.size.x, d.size.y, d.size.z, col);
            break;
        }
        case WorldPieceKind::Mesh:
            break;
    }

    rlPopMatrix();
}

} // namespace

void WorldKit_Clear() {
    for (const auto &inst : g_pieces) {
        if (inst.active && inst.desc.loopSound) {
            Audio_StopLoop(inst.desc.loopSound);
        }
    }
    g_pieces.clear();
    g_runtimeToBody.clear();
    g_nextId = 1;
}

void WorldKit_ClearByTag(const char *tag) {
    if (!tag) return;
    std::vector<WorldPieceInstance> kept;
    kept.reserve(g_pieces.size());
    for (const auto &inst : g_pieces) {
        if (inst.desc.tag && std::strcmp(inst.desc.tag, tag) == 0) {
            if (inst.active && inst.desc.loopSound) {
                Audio_StopLoop(inst.desc.loopSound);
            }
            g_runtimeToBody.erase(inst.runtimeId);
        } else {
            kept.push_back(inst);
        }
    }
    g_pieces.swap(kept);
}

void WorldKit_Reserve(size_t count) {
    g_pieces.reserve(count);
}

uint32_t WorldKit_Spawn(const WorldPieceDesc &desc) {
    WorldPieceInstance inst;
    inst.desc      = desc;
    inst.runtimeId = g_nextId++;
    inst.active    = true;

    CreatePhysicsBodyIfNeeded(inst);

    if (inst.desc.loopSound) {
        Audio_SetLoop(inst.desc.loopSound,
                      inst.desc.loopVol,
                      inst.desc.loopPitch,
                      true,
                      inst.desc.pos.x,
                      inst.desc.pos.y,
                      inst.desc.pos.z);
    }

    g_pieces.push_back(inst);
    return inst.runtimeId;
}

void WorldKit_SpawnBatch(const WorldPieceDesc *pieces, size_t count) {
    if (!pieces || count == 0) return;
    g_pieces.reserve(g_pieces.size() + count);
    for (size_t i = 0; i < count; ++i) {
        WorldKit_Spawn(pieces[i]);
    }
}

bool WorldKit_SetPos(uint32_t runtimeId, float x, float y, float z) {
    WorldPieceInstance *inst = FindMutableById(runtimeId);
    if (!inst) return false;
    inst->desc.pos = { x, y, z };
    if (inst->physBodyId != 0) {
        PhysicsKit_SetTransform(inst->physBodyId,
                                { inst->desc.pos.x, inst->desc.pos.y, inst->desc.pos.z },
                                { inst->desc.rotDeg.x, inst->desc.rotDeg.y, inst->desc.rotDeg.z });
    }
    return true;
}

bool WorldKit_SetRot(uint32_t runtimeId, float rx, float ry, float rz) {
    WorldPieceInstance *inst = FindMutableById(runtimeId);
    if (!inst) return false;
    inst->desc.rotDeg = { rx, ry, rz };
    if (inst->physBodyId != 0) {
        PhysicsKit_SetTransform(inst->physBodyId,
                                { inst->desc.pos.x, inst->desc.pos.y, inst->desc.pos.z },
                                { inst->desc.rotDeg.x, inst->desc.rotDeg.y, inst->desc.rotDeg.z });
    }
    return true;
}

bool WorldKit_SetActive(uint32_t runtimeId, bool active) {
    WorldPieceInstance *inst = FindMutableById(runtimeId);
    if (!inst) return false;
    inst->active = active;
    if (inst->physBodyId != 0) {
        PhysicsKit_SetActive(inst->physBodyId, active);
    }
    if (!active && inst->desc.loopSound) {
        Audio_StopLoop(inst->desc.loopSound);
    }
    return true;
}

bool WorldKit_SetVisible(uint32_t runtimeId, bool visible) {
    WorldPieceInstance *inst = FindMutableById(runtimeId);
    if (!inst) return false;
    inst->desc.visible = visible;
    return true;
}

bool WorldKit_SetColor(uint32_t runtimeId, uint32_t rgba) {
    WorldPieceInstance *inst = FindMutableById(runtimeId);
    if (!inst) return false;
    inst->desc.color = rgba;
    return true;
}

int WorldKit_FindIdByName(const char *name) {
    if (!name) return -1;
    for (const auto &inst : g_pieces) {
        if (inst.desc.name && std::strcmp(inst.desc.name, name) == 0) {
            return static_cast<int>(inst.runtimeId);
        }
    }
    return -1;
}

uint32_t WorldKit_AddFloor(const char *name, float x, float y, float z,
                           float width, float depth, float thickness,
                           uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "floor";
    d.kind       = WorldPieceKind::Box;
    d.pos        = { x, y - thickness * 0.5f, z };
    d.size       = { width, thickness, depth };
    d.color      = color;
    d.solid      = true;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddWall(const char *name, float x, float y, float z,
                          float width, float height, float thickness,
                          uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "wall";
    d.kind       = WorldPieceKind::Box;
    d.pos        = { x, y + height * 0.5f, z };
    d.size       = { width, height, thickness };
    d.color      = color;
    d.solid      = true;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddPlatform(const char *name, float x, float y, float z,
                              float width, float depth, float thickness,
                              uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "platform";
    d.kind       = WorldPieceKind::Box;
    d.pos        = { x, y, z };
    d.size       = { width, thickness, depth };
    d.color      = color;
    d.solid      = true;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddRamp(const char *name, float x, float y, float z,
                          float width, float height, float depth, float pitchDeg,
                          uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "ramp";
    d.kind       = WorldPieceKind::Ramp;
    d.pos        = { x, y + height * 0.5f, z };
    d.rotDeg     = { pitchDeg, 0.0f, 0.0f };
    d.size       = { width, std::max(0.25f, height * 0.35f), depth };
    d.color      = color;
    d.solid      = true;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddCylinder(const char *name, float x, float y, float z,
                              float radius, float height, bool staticBody,
                              float mass, uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = staticBody ? "pillar" : "dynamic_prop";
    d.kind       = WorldPieceKind::Cylinder;
    d.pos        = { x, y + height * 0.5f, z };
    d.radius     = radius;
    d.height     = height;
    d.color      = color;
    d.solid      = true;
    d.staticBody = staticBody;
    d.mass       = mass;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddSphere(const char *name, float x, float y, float z,
                            float radius, bool staticBody,
                            float mass, uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = staticBody ? "orb" : "dynamic_prop";
    d.kind       = WorldPieceKind::Sphere;
    d.pos        = { x, y + radius, z };
    d.radius     = radius;
    d.color      = color;
    d.solid      = true;
    d.staticBody = staticBody;
    d.mass       = mass;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddCapsule(const char *name, float x, float y, float z,
                             float radius, float height, bool staticBody,
                             float mass, uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = staticBody ? "capsule" : "dynamic_prop";
    d.kind       = WorldPieceKind::Capsule;
    d.pos        = { x, y + height * 0.5f, z };
    d.radius     = radius;
    d.height     = height;
    d.color      = color;
    d.solid      = true;
    d.staticBody = staticBody;
    d.mass       = mass;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddCone(const char *name, float x, float y, float z,
                          float radius, float height, bool staticBody,
                          float mass, uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "cone";
    d.kind       = WorldPieceKind::Cone;
    d.pos        = { x, y + height * 0.5f, z };
    d.radius     = radius;
    d.height     = height;
    d.color      = color;
    d.solid      = true;
    d.staticBody = staticBody;
    d.mass       = mass;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddPipe(const char *name, float x, float y, float z,
                          float radius, float height, float rotX, float rotZ,
                          uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "pipe";
    d.kind       = WorldPieceKind::Pipe;
    d.pos        = { x, y, z };
    d.rotDeg     = { rotX, 0.0f, rotZ };
    d.radius     = radius;
    d.height     = height;
    d.color      = color;
    d.solid      = true;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddArch(const char *name, float x, float y, float z,
                          float width, float height, float thickness,
                          uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "arch";
    d.kind       = WorldPieceKind::Arch;
    d.pos        = { x, y + height * 0.5f, z };
    d.size       = { width, height, thickness };
    d.color      = color;
    d.solid      = true;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddStairs(const char *name, float x, float y, float z,
                            float width, float totalHeight, float totalDepth,
                            int steps, uint32_t color) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "stairs";
    d.kind       = WorldPieceKind::Stairs;
    d.pos        = { x, y + totalHeight * 0.5f, z };
    d.size       = { width, totalHeight, totalDepth };
    d.steps      = steps;
    d.color      = color;
    d.solid      = true;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddZone(const char *name, const char *tag,
                          float x, float y, float z,
                          float width, float height, float depth,
                          uint32_t wireColor) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = tag ? tag : "zone";
    d.kind       = WorldPieceKind::Zone;
    d.pos        = { x, y + height * 0.5f, z };
    d.size       = { width, height, depth };
    d.color      = wireColor;
    d.wireframe  = true;
    d.visible    = true;
    d.solid      = false;
    d.staticBody = true;
    return WorldKit_Spawn(d);
}

uint32_t WorldKit_AddMesh(const char *name, const char *modelPath,
                          float x, float y, float z,
                          float sx, float sy, float sz,
                          bool staticBody, const char *material,
                          bool solid) {
    WorldPieceDesc d;
    d.name       = name;
    d.tag        = "mesh";
    d.kind       = WorldPieceKind::Mesh;
    d.modelPath  = modelPath;
    d.material   = material;
    d.pos        = { x, y, z };
    d.scale      = { sx, sy, sz };
    d.color      = 0xFFFFFFFF;
    d.solid      = solid;
    d.staticBody = staticBody;
    return WorldKit_Spawn(d);
}

void WorldKit_Update(float dt) {
    (void)dt;
    for (auto &inst : g_pieces) {
        if (!inst.active) continue;
        if (!inst.desc.staticBody && inst.desc.solid) {
            SyncDynamicPieceFromPhysics(inst);
        }
        if (inst.desc.loopSound) {
            Audio_SetLoop(inst.desc.loopSound,
                          inst.desc.loopVol,
                          inst.desc.loopPitch,
                          true,
                          inst.desc.pos.x,
                          inst.desc.pos.y,
                          inst.desc.pos.z);
        }
    }
}

void WorldKit_Draw() {
    for (const auto &inst : g_pieces) {
        DrawSinglePiece(inst);
    }
}

size_t WorldKit_Count() {
    return g_pieces.size();
}

const WorldPieceInstance *WorldKit_Get(size_t index) {
    if (index >= g_pieces.size()) return nullptr;
    return &g_pieces[index];
}
