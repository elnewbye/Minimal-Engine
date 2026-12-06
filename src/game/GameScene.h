#ifndef GAME_SCENE_H
#define GAME_SCENE_H

#include <raylib.h>

// Contrato entre el host (Game.cpp, generico) y un "juego/escena" concreto.
// Game.cpp ocupa ventana, input, audio, display, scripting, HUD y el loop de tiempo fijo.
// La escena ocupa TODO lo del mundo: fisica, kits, nivel, jugador, camara, dibujo 3D.
//
// Orden de llamadas:
//   Game_Init:     onLoad -> Script_Init -> onStart
//   Game_Frame:    Input_Update -> (atajos del motor) -> onFrame(dt) -> Script_OnUpdate
//                  -> onFixedUpdate(tick) x N (100 Hz) -> onLateUpdate(dt) -> Display_Frame(camera)
//                     (dentro del render 3D: DrawKit_BeginFrame -> onRender3D -> DrawKit_EndFrame;
//                      despues del 3D y antes del HUD del motor: onRender2D)
//   Game_Shutdown: onShutdown -> Script/Hud/Display/Audio
// Cualquier callback puede ser nullptr, excepto getCamera.
struct Scene {
    const char *name                   = "scene";
    bool  (*onLoad)()                  = nullptr;  // assets, fisica, nivel (antes de Script_Init)
    bool  (*onStart)()                 = nullptr;  // crear el mundo: entidades, jugador, camara
    void  (*onShutdown)()              = nullptr;  // liberar lo de la escena
    void  (*onFrame)(float dt)         = nullptr;  // una vez por frame: input de juego, camara
    void  (*onFixedUpdate)(float tick) = nullptr;  // paso fijo: fisica y simulacion
    void  (*onLateUpdate)(float dt)    = nullptr;  // tras los pasos fijos, antes de dibujar (camara)
    void  (*onRender3D)()              = nullptr;  // dibujo 3D (ya dentro de DrawKit_BeginFrame)
    void  (*onRender2D)()              = nullptr;  // HUD / dibujo 2D de la escena
    const Camera &(*getCamera)()       = nullptr;  // camara con la que se renderiza
};

// Devuelve la escena a ejecutar. Se define en GameSceneSelect.cpp (aqui se cambia de escena).
const Scene *Scene_Select();

#endif
