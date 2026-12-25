#ifndef SCENE_REGISTRY_H
#define SCENE_REGISTRY_H

#include <vector>
#include "GameScene.h"

struct SceneEntry {
    const char *id;                // nombre usado en engine.cfg
    const char *title;             // texto del menu
    const Scene *(*get)();
};

// Lista de todos los proyectos registrados.
std::vector<SceneEntry> &Scene_Registry();

// Declarar una variable static de este tipo en un .cpp registra el proyecto.
struct SceneRegistrar {
    SceneRegistrar(const char *id, const char *title, const Scene *(*get)()) {
        Scene_Registry().push_back({ id, title, get });
    }
};

#endif
