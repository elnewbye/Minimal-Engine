#include "InputKit.h"
#include "Input.h"
#include <raylib.h>

namespace {

float s_mouseSens   = 0.0022f; // igual que el valor que usaba Game.cpp
float s_padLookSpeed = 2.6f;   // rad/s a tope de stick

constexpr int NK = 0;   // sin tecla
constexpr int NM = -1;  // sin boton de mouse
constexpr int NP = -1;  // sin boton de gamepad
constexpr int NA = -1;  // sin eje de gamepad

using Def = InputKitDef;

//  nombre              tipo          tecla+   tecla-        mouse+                 mouse- gpad btn+                          gpad btn- eje gpad                 escala  trigger
const Def kDefaults[] = {
    { Act::MoveForward, INPUT_AXIS,  KEY_W,    KEY_S,        NM,                    NM,    NP,                               NP,  GAMEPAD_AXIS_LEFT_Y,     -1.0f, false },
    { Act::MoveRight,   INPUT_AXIS,  KEY_D,    KEY_A,        NM,                    NM,    NP,                               NP,  GAMEPAD_AXIS_LEFT_X,      1.0f, false },
    { Act::LookX,       INPUT_AXIS,  KEY_RIGHT,KEY_LEFT,     NM,                    NM,    NP,                               NP,  GAMEPAD_AXIS_RIGHT_X,     1.0f, false },
    { Act::LookY,       INPUT_AXIS,  KEY_DOWN, KEY_UP,       NM,                    NM,    NP,                               NP,  GAMEPAD_AXIS_RIGHT_Y,     1.0f, false },

    { Act::Jump,        INPUT_PRESS, KEY_SPACE,NK,           NM,                    NM,    GAMEPAD_BUTTON_RIGHT_FACE_DOWN,   NP,  NA,                       1.0f, false },
    { Act::Boost,       INPUT_HOLD,  KEY_LEFT_SHIFT, NK,     NM,                    NM,    GAMEPAD_BUTTON_LEFT_THUMB,        NP,  NA,                       1.0f, false },
    { Act::Fire,        INPUT_PRESS, NK,       NK,           MOUSE_BUTTON_LEFT,     NM,    GAMEPAD_BUTTON_RIGHT_TRIGGER_2,   NP,  NA,                       1.0f, false },
    { Act::Drop,        INPUT_PRESS, NK,       NK,           MOUSE_BUTTON_RIGHT,    NM,    GAMEPAD_BUTTON_LEFT_TRIGGER_2,    NP,  NA,                       1.0f, false },
    { Act::SpawnProp,   INPUT_PRESS, KEY_F,    NK,           NM,                    NM,    GAMEPAD_BUTTON_RIGHT_FACE_LEFT,   NP,  NA,                       1.0f, false },
    { Act::CycleShape,  INPUT_PRESS, KEY_R,    NK,           NM,                    NM,    GAMEPAD_BUTTON_RIGHT_FACE_UP,     NP,  NA,                       1.0f, false },
    { Act::ToggleCursor,INPUT_PRESS, KEY_TAB,  NK,           NM,                    NM,    GAMEPAD_BUTTON_MIDDLE_RIGHT,      NP,  NA,                       1.0f, false },

    { Act::DebugProfiler,  INPUT_PRESS, KEY_F3,  NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::Fullscreen,     INPUT_PRESS, KEY_F11, NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ReloadLevel,    INPUT_PRESS, KEY_F5,  NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ReloadScript,   INPUT_PRESS, KEY_F9,  NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ToggleModel,    INPUT_PRESS, KEY_M,   NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::CyclePreset,    INPUT_PRESS, KEY_C,   NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ToggleHitboxes, INPUT_PRESS, KEY_V,   NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ToggleWire,     INPUT_PRESS, KEY_Z,   NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ToggleGrid,     INPUT_PRESS, KEY_X,   NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ToggleLightG,   INPUT_PRESS, KEY_G,   NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::ToggleLightB,   INPUT_PRESS, KEY_B,   NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::Audio1,         INPUT_PRESS, KEY_ONE, NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::Audio2,         INPUT_PRESS, KEY_TWO, NK, NM, NM, NP, NP, NA, 1.0f, false },
    { Act::Audio3,         INPUT_PRESS, KEY_THREE, NK, NM, NM, NP, NP, NA, 1.0f, false },
};

void ApplyDefault(const InputKitDef &d) {
    int id = Input_Define(d.name, d.kind);
    Input_BindKey(id, d.keyPos, d.keyNeg);
    Input_BindMouse(id, d.mousePos, d.mouseNeg);
    Input_BindPadButton(id, d.padBtnPos, d.padBtnNeg);
    Input_BindPadAxis(id, d.padAxis, d.padScale, d.padTrigger);
}

} // namespace

void InputKit_Init(const char *cfgPath) {
    bool loaded = Input_Load(cfgPath);

    // Completa lo que falte (config inexistente o de una version anterior).
    int added = 0;
    for (const Def &d : kDefaults) {
        if (Input_Find(d.name) < 0) {
            ApplyDefault(d);
            added++;
        }
    }

    if (!loaded || added > 0) Input_Save(cfgPath);

    TraceLog(LOG_INFO, "[InputKit] %s: %d acciones por defecto agregadas | mando: %s",
             loaded ? "config cargada" : "config nueva", added, InputInputName());
}

Vector2 InputKit_Look(float dt, bool mouseActive) {
    Vector2 out = { 0.0f, 0.0f };
    if (mouseActive) {
        Vector2 md = Input_MouseDelta();
        out.x += md.x * s_mouseSens;
        out.y += md.y * s_mouseSens;
    }
    out.x += Input_Axis(Act::LookX) * s_padLookSpeed * dt;
    out.y += Input_Axis(Act::LookY) * s_padLookSpeed * dt;
    return out;
}

void InputKit_SetMouseSensitivity(float radiansPerPixel) { if (radiansPerPixel > 0.0f) s_mouseSens = radiansPerPixel; }
void InputKit_SetPadLookSpeed(float radiansPerSecond)    { if (radiansPerSecond > 0.0f) s_padLookSpeed = radiansPerSecond; }

void InputKit_Ensure(const InputKitDef *defs, int count, const char *cfgPath) {
    int added = 0;
    for (int i = 0; i < count; i++) {
        if (Input_Find(defs[i].name) < 0) {
            ApplyDefault(defs[i]);
            added++;
        }
    }
    if (added > 0) Input_Save(cfgPath);
}
