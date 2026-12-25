#include "GameScene.h"
#include "SceneRegistry.h"
#include "LoadSettings.h"
#include <string>

// La escena la define Configs/engine.cfg del proyecto (scene = id).
// Se cambia desde el editor; el juego no muestra ningun menu.

std::vector<SceneEntry> &Scene_Registry() {
    static std::vector<SceneEntry> list;   // se crea en el primer uso
    return list;
}

const Scene *Scene_Select() {
    SettingsTable cfg = Settings_Load("Configs/engine.cfg");
    std::string name = Settings_GetString(cfg, "scene", "sandbox");
    const auto &list = Scene_Registry();

    for (const auto &entry : list)
        if (name == entry.id) return entry.get();

    TraceLog(LOG_WARNING, "Escena '%s' no existe", name.c_str());
    return list.empty() ? nullptr : list.front().get();
}
