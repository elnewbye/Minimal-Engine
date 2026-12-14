#include "GameScene.h"
#include "LoadSettings.h"
#include "sandbox/SandboxScene.h"
#include "spaceflight/SfScene.h"
#include <cstring>

// Unico lugar donde se decide que escena corre.
// En Configs/engine.cfg:   scene = sandbox        (por defecto)
//                          scene = spaceflight
// Reads the configured scene name and returns the matching scene definition.
const Scene *Scene_Select() {
    SettingsTable cfg = Settings_Load("Configs/engine.cfg");
    const char *name = Settings_GetString(cfg, "scene", "sandbox");
    if (name && std::strcmp(name, "spaceflight") == 0) return Sf_GetScene();
    return Sandbox_GetScene();
}
