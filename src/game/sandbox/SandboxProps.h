#ifndef SANDBOX_PROPS_H
#define SANDBOX_PROPS_H

#include <raylib.h>
#include <cstdint>
#include <vector>
#include "../tools/PhysicsKit.h"

// Objetos dinamicos de prueba (cajas, cilindros, esferas, capsulas): crear, dibujar, consultar.
struct PhysPropRender {
    uint32_t     bodyId;
    PhysBodyKind shapeKind;
    Vector3      halfExtents;
    Color        color;
    const char  *materialName;
    const char  *textureFile;

    PhysPropRender(uint32_t id, PhysBodyKind sk, Vector3 he, Color col,
                   const char *matName = nullptr, const char *texFile = nullptr)
        : bodyId(id), shapeKind(sk), halfExtents(he), color(col), materialName(matName), textureFile(texFile) {}
};

void     SbProps_SetupMaterials();   // materiales de DrawKit usados por los props
void     SbProps_Clear();            // olvida todos los props (no destruye cuerpos)
uint32_t SbProps_SpawnDynamic(PhysBodyKind shapeKind, Vector3 pos, Vector3 halfExtents, float mass, Color color,
                              const char *materialName = nullptr, const char *textureFile = nullptr);
void     SbProps_SpawnTestSet();     // los 12 props iniciales de la escena de prueba
void     SbProps_CycleSpawnShape();  // cambia la forma que crea SbProps_SpawnSelectedAt
void     SbProps_SpawnSelectedAt(Vector3 pos);
bool     SbProps_IsKnown(uint32_t bodyId);
const std::vector<PhysPropRender> &SbProps_All();
void     SbProps_Draw(uint32_t heldBodyId);

#endif
