#ifndef INPUT_KIT_H
#define INPUT_KIT_H

#include <raylib.h>
#include "Input.h"

// InputKit: conecta el sistema de acciones (Input.h) con el juego.
// Define las acciones con sus teclas/mouse/gamepad por defecto, las carga/guarda en
// Configs/input.cfg y ofrece ayudas de alto nivel (mirada con mouse + stick derecho).
//
// Uso en el juego:   if (Input_Pressed(Act::Jump)) ...      float f = Input_Axis(Act::MoveForward);

// Nombres de acciones (constantes para evitar errores de tipeo).
namespace Act {
    // Jugador
    constexpr const char *MoveForward  = "move_forward";   // eje: W/S, stick izquierdo Y
    constexpr const char *MoveRight    = "move_right";     // eje: D/A, stick izquierdo X
    constexpr const char *LookX        = "look_x";         // eje: flechas, stick derecho X
    constexpr const char *LookY        = "look_y";         // eje: flechas, stick derecho Y
    constexpr const char *Jump         = "jump";
    constexpr const char *Boost        = "boost";
    constexpr const char *Fire         = "fire";           // lanzar objeto sujetado
    constexpr const char *Drop         = "drop";           // soltar objeto
    constexpr const char *SpawnProp    = "spawn_prop";
    constexpr const char *CycleShape   = "cycle_shape";
    constexpr const char *ToggleCursor = "toggle_cursor";
    // Desarrollo / debug
    constexpr const char *DebugProfiler  = "debug_profiler";
    constexpr const char *Fullscreen     = "fullscreen";
    constexpr const char *ReloadLevel    = "reload_level";
    constexpr const char *ReloadScript   = "reload_script";
    constexpr const char *ToggleModel    = "toggle_model";
    constexpr const char *CyclePreset    = "cycle_preset";
    constexpr const char *ToggleHitboxes = "toggle_hitboxes";
    constexpr const char *ToggleWire     = "toggle_wire";
    constexpr const char *ToggleGrid     = "toggle_grid";
    constexpr const char *ToggleLightG   = "toggle_light_g";
    constexpr const char *ToggleLightB   = "toggle_light_b";
    constexpr const char *Audio1         = "audio_test_1";
    constexpr const char *Audio2         = "audio_test_2";
    constexpr const char *Audio3         = "audio_test_3";
}

// Carga Configs/input.cfg (si existe), completa con los valores por defecto las acciones
// que falten y guarda el archivo si hubo cambios. Llamar tras InitWindow().
void InputKit_Init(const char *cfgPath = "Configs/input.cfg");

// Definicion de una accion con sus bindings por defecto (para que cada escena registre las suyas).
struct InputKitDef {
    const char *name;
    InputKind   kind;
    int         keyPos, keyNeg;       // 0  = sin tecla
    int         mousePos, mouseNeg;   // -1 = sin boton de mouse
    int         padBtnPos, padBtnNeg; // -1 = sin boton de mando
    int         padAxis;              // -1 = sin eje de mando
    float       padScale;
    bool        padTrigger;
};

// Define las acciones que falten (config nueva o de una version anterior) y guarda input.cfg si hubo cambios.
void InputKit_Ensure(const InputKitDef *defs, int count, const char *cfgPath = "Configs/input.cfg");

// Rotacion de camara en radianes para este frame: x = derecha (+), y = abajo (+).
// Suma mouse (solo si mouseActive, p. ej. cursor capturado) y stick derecho / flechas (por segundo * dt).
Vector2 InputKit_Look(float dt, bool mouseActive);

// Sensibilidades (radianes por pixel de mouse / radianes por segundo a tope de stick).
void InputKit_SetMouseSensitivity(float radiansPerPixel);
void InputKit_SetPadLookSpeed(float radiansPerSecond);

#endif
