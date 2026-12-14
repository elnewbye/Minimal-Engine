#ifndef WORLD_KIT_H
#define WORLD_KIT_H

#include <cstddef>
#include <cstdint>

enum class WorldPieceKind {
    Box = 0,      // Floors, walls, ceilings, platforms, blocks
    Cylinder,     // Columns, pillars, tanks, towers
    Sphere,       // Orbs, planets, buoys, cores
    Ramp,         // Ramps or inclined planes
    Capsule,      // Rounded posts, soft pillars, obstacles
    Cone,         // Cones, tips, conical roofs, beacons
    Pipe,         // Pipes or hollow/cylindrical ducts
    Arch,         // Arches or door/bridge frames
    Stairs,       // Stepped stairs
    Zone,         // Invisible/trigger zone (damage, checkpoint, reverb, etc.)
    Mesh          // External 3D model (e.g. .obj) managed by DrawKit
};

struct WVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct WorldPieceDesc {
    const char    *name        = "piece";
    const char    *tag         = "default";   // e.g. "cover", "hazard", "prop", "map"
    WorldPieceKind kind        = WorldPieceKind::Box;

    // Transform
    WVec3          pos         = { 0.0f, 0.0f, 0.0f };
    WVec3          rotDeg      = { 0.0f, 0.0f, 0.0f };

    // Dimensions by kind:
    // - Box / Ramp / Arch / Zone: size = width (X), height (Y), depth (Z)
    // - Cylinder / Cone / Pipe:   radius and height
    // - Sphere:                   radius
    // - Capsule:                  radius and height (total body height)
    // - Stairs:                   size = total width (X), total height (Y), total depth (Z), and steps
    // - Mesh:                     uses scale and modelPath
    WVec3          size        = { 4.0f, 1.0f, 4.0f };
    float          radius      = 1.0f;
    float          height      = 3.0f;
    int            steps       = 6;

    // Appearance
    uint32_t       color       = 0x6E7F8DFF; // RGBA
    uint32_t       accentColor = 0x94A3B8FF; // Secondary detail (e.g. trims/steps)
    const char    *modelPath   = nullptr;    // Model path (e.g. "bldings/church.obj")
    const char    *material    = nullptr;    // Material registered in DrawKit (optional)
    WVec3          scale       = { 1.0f, 1.0f, 1.0f };
    bool           wireframe   = false;
    bool           visible     = true;

    // Physics
    bool           solid       = true;       // false = visual only or trigger
    bool           staticBody  = true;       // true = static, false = dynamic
    float          mass        = 25.0f;
    float          friction    = 0.6f;
    float          restitution = 0.1f;

    // Optional 3D audio anchored to the piece
    const char    *loopSound   = nullptr;
    float          loopVol     = 0.5f;
    float          loopPitch   = 1.0f;
    float          muffleOnHit = 0.0f;       // Optional filter when approaching/entering
};

struct WorldPieceInstance {
    WorldPieceDesc desc;
    uint32_t       runtimeId   = 0;
    uint32_t       physBodyId  = 0;
    bool           active      = true;
};

// World piece collection management
// Removes all world pieces, stops active loop sounds, and resets runtime IDs.
void WorldKit_Clear();
// Removes all world pieces matching tag and stops their active loop sounds.
void WorldKit_ClearByTag(const char *tag);
// Reserves capacity for world piece instances.
void WorldKit_Reserve(size_t count);

// Spawn a single piece or an array of pieces
// Spawns a world piece from desc, creates physics if needed, starts loop audio, and returns its runtime ID.
uint32_t WorldKit_Spawn(const WorldPieceDesc &desc);
// Spawns count world pieces from the pieces array.
void     WorldKit_SpawnBatch(const WorldPieceDesc *pieces, size_t count);

// Modify existing pieces by runtimeId or name
// Sets the world position of runtimeId and syncs its physics transform if present.
bool WorldKit_SetPos(uint32_t runtimeId, float x, float y, float z);
// Sets the Euler rotation (in degrees) of runtimeId and syncs its physics transform if present.
bool WorldKit_SetRot(uint32_t runtimeId, float rx, float ry, float rz);
// Sets whether runtimeId is active in simulation, rendering, and loop audio.
bool WorldKit_SetActive(uint32_t runtimeId, bool active);
// Sets whether runtimeId is visible during rendering.
bool WorldKit_SetVisible(uint32_t runtimeId, bool visible);
// Sets the RGBA tint color of runtimeId.
bool WorldKit_SetColor(uint32_t runtimeId, uint32_t rgba);
// Finds the runtime ID of the first piece matching name, or returns -1 if not found.
int  WorldKit_FindIdByName(const char *name);

// Quick helpers for building worlds
// Adds a static floor box with its top surface at y.
uint32_t WorldKit_AddFloor(const char *name, float x, float y, float z,
                           float width, float depth, float thickness = 1.0f,
                           uint32_t color = 0x4A5568FF);

// Adds a static wall box with its base at y.
uint32_t WorldKit_AddWall(const char *name, float x, float y, float z,
                          float width, float height, float thickness = 0.6f,
                          uint32_t color = 0x718096FF);

// Adds a static centered platform box at (x, y, z).
uint32_t WorldKit_AddPlatform(const char *name, float x, float y, float z,
                              float width, float depth, float thickness = 0.5f,
                              uint32_t color = 0x5E81ACFF);

// Adds a static pitched ramp starting at base y.
uint32_t WorldKit_AddRamp(const char *name, float x, float y, float z,
                          float width, float height, float depth, float pitchDeg = -20.0f,
                          uint32_t color = 0x8FBCBBFF);

// Adds a static or dynamic cylinder with its base at y.
uint32_t WorldKit_AddCylinder(const char *name, float x, float y, float z,
                              float radius, float height, bool staticBody = true,
                              float mass = 20.0f, uint32_t color = 0xA0AEC0FF);

// Adds a static or dynamic sphere resting on y.
uint32_t WorldKit_AddSphere(const char *name, float x, float y, float z,
                            float radius, bool staticBody = false,
                            float mass = 10.0f, uint32_t color = 0xCBD5E0FF);

// Adds a static or dynamic capsule with its bottom at y.
uint32_t WorldKit_AddCapsule(const char *name, float x, float y, float z,
                             float radius, float height, bool staticBody = true,
                             float mass = 15.0f, uint32_t color = 0x7FA1C3FF);

// Adds a static or dynamic cone with its base at y.
uint32_t WorldKit_AddCone(const char *name, float x, float y, float z,
                          float radius, float height, bool staticBody = true,
                          float mass = 12.0f, uint32_t color = 0xD08770FF);

// Adds a static pipe with flange rings centered at (x, y, z) and rotated by rotX/rotZ.
uint32_t WorldKit_AddPipe(const char *name, float x, float y, float z,
                          float radius, float height, float rotX = 0.0f, float rotZ = 0.0f,
                          uint32_t color = 0x88C0D0FF);

// Adds a static archway with two posts and a top beam starting at base y.
uint32_t WorldKit_AddArch(const char *name, float x, float y, float z,
                          float width, float height, float thickness = 0.8f,
                          uint32_t color = 0xB48EADFF);

// Adds a static stepped staircase starting at base y.
uint32_t WorldKit_AddStairs(const char *name, float x, float y, float z,
                            float width, float totalHeight, float totalDepth,
                            int steps = 8, uint32_t color = 0x9AA5B1FF);

// Adds a non-solid wireframe sensor zone starting at base y.
uint32_t WorldKit_AddZone(const char *name, const char *tag,
                          float x, float y, float z,
                          float width, float height, float depth,
                          uint32_t wireColor = 0x4FD1C5AA);

// Adds a 3D model mesh piece with optional collision and material override.
uint32_t WorldKit_AddMesh(const char *name, const char *modelPath,
                          float x, float y, float z,
                          float sx = 1.0f, float sy = 1.0f, float sz = 1.0f,
                          bool staticBody = true, const char *material = nullptr,
                          bool solid = false);

// Update and draw
// Syncs dynamic pieces from physics and updates spatial loop audio positions.
void WorldKit_Update(float dt);
// Renders all registered world pieces.
void WorldKit_Draw();

// Returns the number of registered world pieces.
size_t                  WorldKit_Count();
// Returns a read-only pointer to the world piece at index, or nullptr if out of bounds.
const WorldPieceInstance *WorldKit_Get(size_t index);

#endif
