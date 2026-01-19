#include "LevelLoader.h"
#include <fstream>
#include <sstream>
#include <iostream>

LevelLoader::LevelLoader() {}
LevelLoader::~LevelLoader() {
    Unload();
}

bool LevelLoader::Load(const std::string& fileName) {
    Unload();
    
    std::ifstream file(fileName);
    std::string line;

    if (!file.is_open()) {
        std::cerr << "CROWBAR_ERROR: No se pudo abrir el archivo de nivel: " << fileName << std::endl;
        return false;
    }

    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::stringstream ss(line);
        std::string part;
        std::vector<std::string> parts;
        while (std::getline(ss, part, '|')) parts.push_back(part);

        // type|x|y|z|sx|sy|sz|path
        if (parts.size() >= 8) {
            LevelEntity e;
            e.position = { std::stof(parts[1]), std::stof(parts[2]), std::stof(parts[3]) };
            e.size     = { std::stof(parts[4]), std::stof(parts[5]), std::stof(parts[6]) };
            e.textPath = parts[7];

            if (e.textPath != "NONE") {
                if (textureCache.find(e.textPath) == textureCache.end()) {
                    textureCache[e.textPath] = LoadTexture(e.textPath.c_str());
                }
                e.texture = textureCache[e.textPath];
                e.isLoaded = true;
            } else {
                e.isLoaded = false;
            }
            worldObjects.push_back(e);
        }
    }
    file.close();
    std::cout << "CROWBAR: Nivel cargado. Objetos: " << worldObjects.size() << " | Texturas únicas: " << textureCache.size() << std::endl;
    return true;
}

extern Model cubeModel; 

void LevelLoader::Draw(Shader lightingShader) {
    for (const auto& obj : worldObjects) {
        if (obj.isLoaded) {
            cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = obj.texture;
            cubeModel.materials[0].shader = lightingShader;

            DrawModelEx(cubeModel, obj.position, (Vector3){0, 0, 0}, 0.0f, obj.size, WHITE);
        } else {
            BeginShaderMode(lightingShader);
                DrawCubeV(obj.position, obj.size, GRAY);
            EndShaderMode();
        }
        DrawCubeWiresV(obj.position, obj.size, BLACK);
    }
}

void LevelLoader::Unload() {
    for (auto const& [path, tex] : textureCache) {
        UnloadTexture(tex);
    }
    textureCache.clear();
    worldObjects.clear();
}