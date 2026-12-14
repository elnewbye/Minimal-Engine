#pragma once
#include <raylib.h>
#include <string>
#include <vector>
#include <cstdint>

// Represents a single entity parsed from or serialized to a level file.
struct LevelEntity {
    std::string type = "box";      // Supported types: "box", "sphere", "capsule", "cylinder", "mesh", "sensor"
    Vector3 position{0.0f, 0.0f, 0.0f};
    Vector3 rotation{0.0f, 0.0f, 0.0f}; // Euler angles in degrees (roll, pitch, yaw)
    Vector3 size{1.0f, 1.0f, 1.0f};
    Color color{255, 255, 255, 255};
    std::string surfaceTag = "default";
    float mass = 0.0f;             // <= 0.0f: static in GPU batch + physics; > 0.0f: dynamic
    bool isSensor = false;         // true: non-solid trigger volume
    std::string modelPath;         // Optional external 3D model path
    std::string texturePath;       // Optional diffuse texture path (e.g., "Textures/a.png")

    // Derived 3D model data, collision bounds, and physics/resource cache handles
    bool hasModel = false;
    Vector3 hitboxSize{1.0f, 1.0f, 1.0f};
    float hitboxRadius = 0.5f;
    uint32_t physBodyId = 0;
    int cachedModelIndex = -1;
    int cachedTextureIndex = -1;
};

// Global world configuration directives parsed from '@'-prefixed level lines.
struct LevelWorldSettings {
    Vector3 gravity{0.0f, -9.81f, 0.0f};
    uint32_t seed = 1337;
    std::string generatorScript;   // Optional Lua generator script path (e.g., "scripts/space_generator.lua")
};

// Batched static geometry chunk used for frustum/cone culling and rendering.
struct RenderChunk {
    Model model{};
    Vector3 center{0.0f, 0.0f, 0.0f};
    float radius = 0.0f;
    int textureIndex = -1;
};

// Loads, saves, batches, physics-registers, and renders level entities.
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

    // Level data exposed to physics and gameplay/scripting systems
    LevelWorldSettings worldSettings;
    std::vector<LevelEntity> worldObjects;   // Static boxes batched on GPU + static collision bodies
    std::vector<LevelEntity> dynamicObjects; // Dynamic bodies, sensors, or external model entities

private:
    void RegisterPhysicsBodies();
    void DrawDynamicEntities(Shader vectorShader, const Camera& camera, float maxDist);
    std::vector<RenderChunk> batchedChunks;
};
