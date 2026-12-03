#pragma once
#include <raylib.h>
#include <string>
#include <vector>
#include <cstdint>

struct LevelEntity {
    std::string type = "box";      // "box", "sphere", "capsule", "cylinder", "mesh", "sensor"
    Vector3 position{0.0f, 0.0f, 0.0f};
    Vector3 rotation{0.0f, 0.0f, 0.0f}; // grados (roll, pitch, yaw)
    Vector3 size{1.0f, 1.0f, 1.0f};
    Color color{255, 255, 255, 255};
    std::string surfaceTag = "default";
    float mass = 0.0f;             // <= 0.0f: estático en GPU batch + Jolt; > 0.0f: dinámico
    bool isSensor = false;         // true: trigger sin colisión física
    std::string modelPath;         // opcional si usa malla externa en lugar de primitiva

    // Derivados de modelo 3D, medidas de hitbox y enlace físico
    bool hasModel = false;
    Vector3 hitboxSize{1.0f, 1.0f, 1.0f};
    float hitboxRadius = 0.5f;
    uint32_t physBodyId = 0;
    int cachedModelIndex = -1;
};

struct LevelWorldSettings {
    Vector3 gravity{0.0f, -9.81f, 0.0f};
    uint32_t seed = 1337;
    std::string generatorScript;   // script Lua opcional (ej. "scripts/space_generator.lua")
};

struct RenderChunk {
    Model model{};
    Vector3 center{0.0f, 0.0f, 0.0f};
    float radius = 0.0f;
};

class LevelLoader {
public:
    LevelLoader();
    ~LevelLoader();

    bool Load(const std::string& filename);
    bool Save(const std::string& filename) const;
    void BuildBatchedChunks();
    void SyncPhysics();
    void Draw(Shader vectorShader);
    void DrawWithCamera(Shader vectorShader, const Camera& camera);
    void Unload();

    // Datos expuestos al motor (física y scripting)
    LevelWorldSettings worldSettings;
    std::vector<LevelEntity> worldObjects;   // Cajas estáticas batcheadas en GPU + colisión estática
    std::vector<LevelEntity> dynamicObjects; // Entidades dinámicas o sensores para instanciar en Jolt/Lua

private:
    void RegisterPhysicsBodies();
    std::vector<RenderChunk> batchedChunks;
};
