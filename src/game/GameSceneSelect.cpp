#include "GameScene.h"
#include "sandbox/SandboxScene.h"

// Unico lugar donde se decide que escena corre. Para otro juego: devolver su escena aqui.
const Scene *Scene_Select() {
    return Sandbox_GetScene();
}
