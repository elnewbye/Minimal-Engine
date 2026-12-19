#pragma once
#include <raylib.h>
#include <string>
#include <vector>
#include <cstdint>

// Point or spot light declared in a level file:
// "@light | x | y | z | #RRGGBB | intensity"
// "@spot  | x | y | z | tx | ty | tz | #RRGGBB | intensity"
// Created through LightKit on Load and destroyed on Unload.
struct LevelLight {
    Vector3 position{0.0f, 5.0f, 0.0f};
    Vector3 target{0.0f, 0.0f, 0.0f}; // Used when isSpot == true
    Color color{255, 255, 255, 255};
    float intensity = 1.0f;           // Multiplies the color (clamped to 255 per channel)
    bool isSpot = false;              // true: spotlight (@spot), false: point light (@light)
    uint32_t lightId = 0;             // Runtime LightKit handle (0 = not spawned)
};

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
    uint32_t lightId = 0;          // Runtime LightKit handle for entities tagged "prop_light" or "prop_spot" (0 = none)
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
    std::vector<LevelLight> lights;          // "@light" / "@spot" directives (kept so Save() writes them back)
    std::vector<LevelEntity> worldObjects;   // Static boxes batched on GPU + static collision bodies
    std::vector<LevelEntity> dynamicObjects; // Dynamic bodies, sensors, or external model entities

private:
    void RegisterPhysicsBodies();
    void SpawnLights();     // Creates LightKit lights for "@light"/"@spot" directives and "prop_light"/"prop_spot" entities
    void DestroyLights();   // Destroys every LightKit light owned by this level
    void DrawDynamicEntities(Shader vectorShader, const Camera& camera, float maxDist);
    std::vector<RenderChunk> batchedChunks;
};
