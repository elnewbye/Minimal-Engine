#ifndef LEVEL_LOADER_H
#define LEVEL_LOADER_H

#include <raylib.h>
#include <vector>
#include <string>
#include <map> 

//----------------------------------------------------------------------------------
// Level Loader
//----------------------------------------------------------------------------------

struct LevelEntity {
    Vector3 position;
    Vector3 size;
    std::string textPath;
    Texture2D texture;
    bool isLoaded;
};

class LevelLoader {
public:
    LevelLoader();
    ~LevelLoader();

    bool Load(const std::string& fileName);
    void Draw(Shader lightingShader); 
    void Unload();

    const std::vector<LevelEntity>& GetWorldObjects() const { return worldObjects; }

private:
    std::vector<LevelEntity> worldObjects;
    std::map<std::string, Texture2D> textureCache; 
};

extern LevelLoader level;

#endif