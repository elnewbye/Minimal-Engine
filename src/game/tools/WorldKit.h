#ifndef WORLD_KIT_H
#define WORLD_KIT_H

#include <cstddef>
#include <cstdint>

enum class WorldPieceKind {
    Box = 0,      // Suelos, muros, techos, plataformas, bloques
    Cylinder,     // Columnas, pilares, tanques, torres
    Sphere,       // Orbes, planetas, boyas, núcleos
    Ramp,         // Rampas o planos inclinados
    Capsule,      // Postes redondeados, pilares suaves, obstáculos
    Cone,         // Conos, puntas, techos cónicos, balizas
    Pipe,         // Tuberías o conductos huecos/cilíndricos
    Arch,         // Arcos o marcos de puerta/puente
    Stairs,       // Escalones escalonados
    Zone,         // Zona invisible/trigger (daño, checkpoint, reverb, etc.)
    Mesh          // Modelo 3D externo (ej. .obj) gestionado por DrawKit
};

struct WVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct WorldPieceDesc {
    const char    *name        = "piece";
    const char    *tag         = "default";   // ej: "cover", "hazard", "prop", "map"
    WorldPieceKind kind        = WorldPieceKind::Box;

    // Transformación
    WVec3          pos         = { 0.0f, 0.0f, 0.0f };
    WVec3          rotDeg      = { 0.0f, 0.0f, 0.0f };

    // Dimensiones según kind:
    // - Box / Ramp / Arch / Zone: size = ancho (X), alto (Y), profundo (Z)
    // - Cylinder / Cone / Pipe:   radius y height
    // - Sphere:                   radius
    // - Capsule:                  radius y height (altura total del cuerpo)
    // - Stairs:                   size = ancho total (X), alto total (Y), profundo total (Z) y steps
    // - Mesh:                     usa scale y modelPath
    WVec3          size        = { 4.0f, 1.0f, 4.0f };
    float          radius      = 1.0f;
    float          height      = 3.0f;
    int            steps       = 6;

    // Apariencia
    uint32_t       color       = 0x6E7F8DFF; // RGBA
    uint32_t       accentColor = 0x94A3B8FF; // Detalle secundario (ej. bordes/escalones)
    const char    *modelPath   = nullptr;    // Ruta del modelo (ej. "bldings/church.obj")
    const char    *material    = nullptr;    // Material registrado en DrawKit (opcional)
    WVec3          scale       = { 1.0f, 1.0f, 1.0f };
    bool           wireframe   = false;
    bool           visible     = true;

    // Física
    bool           solid       = true;       // false = solo visual o trigger
    bool           staticBody  = true;       // true = estático, false = dinámico
    float          mass        = 25.0f;
    float          friction    = 0.6f;
    float          restitution = 0.1f;

    // Audio 3D opcional anclado a la pieza
    const char    *loopSound   = nullptr;
    float          loopVol     = 0.5f;
    float          loopPitch   = 1.0f;
    float          muffleOnHit = 0.0f;       // Opcional: filtro al acercarse/entrar
};

struct WorldPieceInstance {
    WorldPieceDesc desc;
    uint32_t       runtimeId   = 0;
    uint32_t       physBodyId  = 0;
    bool           active      = true;
};

// Gestión de colección de piezas del mundo
void WorldKit_Clear();
void WorldKit_ClearByTag(const char *tag);
void WorldKit_Reserve(size_t count);

// Crear una pieza o un arreglo completo de piezas
uint32_t WorldKit_Spawn(const WorldPieceDesc &desc);
void     WorldKit_SpawnBatch(const WorldPieceDesc *pieces, size_t count);

// Modificar piezas existentes por runtimeId o nombre
bool WorldKit_SetPos(uint32_t runtimeId, float x, float y, float z);
bool WorldKit_SetRot(uint32_t runtimeId, float rx, float ry, float rz);
bool WorldKit_SetActive(uint32_t runtimeId, bool active);
bool WorldKit_SetVisible(uint32_t runtimeId, bool visible);
bool WorldKit_SetColor(uint32_t runtimeId, uint32_t rgba);
int  WorldKit_FindIdByName(const char *name);

// Helpers rápidos para armar mundo
uint32_t WorldKit_AddFloor(const char *name, float x, float y, float z,
                           float width, float depth, float thickness = 1.0f,
                           uint32_t color = 0x4A5568FF);

uint32_t WorldKit_AddWall(const char *name, float x, float y, float z,
                          float width, float height, float thickness = 0.6f,
                          uint32_t color = 0x718096FF);

uint32_t WorldKit_AddPlatform(const char *name, float x, float y, float z,
                              float width, float depth, float thickness = 0.5f,
                              uint32_t color = 0x5E81ACFF);

uint32_t WorldKit_AddRamp(const char *name, float x, float y, float z,
                          float width, float height, float depth, float pitchDeg = -20.0f,
                          uint32_t color = 0x8FBCBBFF);

uint32_t WorldKit_AddCylinder(const char *name, float x, float y, float z,
                              float radius, float height, bool staticBody = true,
                              float mass = 20.0f, uint32_t color = 0xA0AEC0FF);

uint32_t WorldKit_AddSphere(const char *name, float x, float y, float z,
                            float radius, bool staticBody = false,
                            float mass = 10.0f, uint32_t color = 0xCBD5E0FF);

uint32_t WorldKit_AddCapsule(const char *name, float x, float y, float z,
                             float radius, float height, bool staticBody = true,
                             float mass = 15.0f, uint32_t color = 0x7FA1C3FF);

uint32_t WorldKit_AddCone(const char *name, float x, float y, float z,
                          float radius, float height, bool staticBody = true,
                          float mass = 12.0f, uint32_t color = 0xD08770FF);

uint32_t WorldKit_AddPipe(const char *name, float x, float y, float z,
                          float radius, float height, float rotX = 0.0f, float rotZ = 0.0f,
                          uint32_t color = 0x88C0D0FF);

uint32_t WorldKit_AddArch(const char *name, float x, float y, float z,
                          float width, float height, float thickness = 0.8f,
                          uint32_t color = 0xB48EADFF);

uint32_t WorldKit_AddStairs(const char *name, float x, float y, float z,
                            float width, float totalHeight, float totalDepth,
                            int steps = 8, uint32_t color = 0x9AA5B1FF);

uint32_t WorldKit_AddZone(const char *name, const char *tag,
                          float x, float y, float z,
                          float width, float height, float depth,
                          uint32_t wireColor = 0x4FD1C5AA);

uint32_t WorldKit_AddMesh(const char *name, const char *modelPath,
                          float x, float y, float z,
                          float sx = 1.0f, float sy = 1.0f, float sz = 1.0f,
                          bool staticBody = true, const char *material = nullptr,
                          bool solid = false);

// Actualización y dibujado
void WorldKit_Update(float dt);
void WorldKit_Draw();

size_t                  WorldKit_Count();
const WorldPieceInstance *WorldKit_Get(size_t index);

#endif
