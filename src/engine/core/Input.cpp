#include "Input.h"
#include <raymath.h>
#include <cmath>
#include <cstdio>
#include <cstring>

static constexpr int MAX_ACTIONS = 64;
static constexpr int MAX_PADS    = 4;

// Logical action entry storing hardware bindings and current-frame state.
struct InputAction {
    char      name[32];
    InputKind kind;

    int       keyPos, keyNeg;
    int       mousePos, mouseNeg;
    int       padBtnPos, padBtnNeg;
    int       padAxis;
    float     padAxisScale;
    bool      padIsTrigger;

    float     value;
    bool      active;  // True while held or active above threshold
    bool      pressed; // True only on the frame the action transitions to pressed
};

static InputAction s_actions[MAX_ACTIONS];
static int         s_actionCount     = 0;
static float       s_stickDeadzone   = 0.1f;
static float       s_triggerDeadzone = -0.9f;
static char        s_cfgPath[256]    = "Configs/input.cfg";

//----------------------------------------------------------------------------------
// Internal helpers
//----------------------------------------------------------------------------------

// Reads an analog stick axis with radial/axial deadzone and linear rescaling.
static float ReadStick(int pad, int axis) {
    float v = GetGamepadAxisMovement(pad, axis);
    float a = fabsf(v);
    if (a < s_stickDeadzone) return 0.0f;
    return copysignf((a - s_stickDeadzone) / (1.0f - s_stickDeadzone), v);
}

// Reads a trigger axis and normalizes it into [0.0, 1.0] past the configured threshold.
static float ReadTrigger(int pad, int axis) {
    float raw = GetGamepadAxisMovement(pad, axis);
    if (raw < s_triggerDeadzone) return 0.0f;
    return Clamp((raw - s_triggerDeadzone) / (1.0f - s_triggerDeadzone), 0.0f, 1.0f);
}

// Evaluates a keyboard key either as a single-frame press or held state.
static bool KeyOn(int code, bool pressed) {
    if (code <= 0) return false;
    return pressed ? IsKeyPressed(code) : IsKeyDown(code);
}

// Evaluates a mouse button either as a single-frame press or held state.
static bool MouseOn(int btn, bool pressed) {
    if (btn < 0) return false;
    return pressed ? IsMouseButtonPressed(btn) : IsMouseButtonDown(btn);
}

// Evaluates a gamepad button either as a single-frame press or held state.
static bool PadBtnOn(int pad, int btn, bool pressed) {
    if (pad < 0 || btn < 0) return false;
    return pressed ? IsGamepadButtonPressed(pad, btn) : IsGamepadButtonDown(pad, btn);
}

//----------------------------------------------------------------------------------
// Action registration and in-memory bindings
//----------------------------------------------------------------------------------

// Clears all defined actions.
void Input_Clear() {
    s_actionCount = 0;
}

// Returns the index of a registered action by name, or -1 if not found.
int Input_Find(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < s_actionCount; i++) {
        if (strcmp(s_actions[i].name, name) == 0) return i;
    }
    return -1;
}

// Defines a new action or resets an existing one with the same name.
int Input_Define(const char *name, InputKind kind) {
    int id = Input_Find(name);
    if (id < 0) {
        if (s_actionCount >= MAX_ACTIONS) return -1;
        id = s_actionCount++;
    }
    InputAction &A = s_actions[id];
    memset(&A, 0, sizeof(A));
    strncpy(A.name, name ? name : "action", sizeof(A.name) - 1);
    A.kind         = kind;
    A.mousePos     = -1;
    A.mouseNeg     = -1;
    A.padBtnPos    = -1;
    A.padBtnNeg    = -1;
    A.padAxis      = -1;
    A.padAxisScale = 1.0f;
    return id;
}

// Assigns positive and optional negative keyboard keys to an action.
void Input_BindKey(int id, int posKey, int negKey) {
    if (id < 0 || id >= s_actionCount) return;
    s_actions[id].keyPos = posKey;
    s_actions[id].keyNeg = negKey;
}

// Assigns positive and optional negative mouse buttons to an action.
void Input_BindMouse(int id, int posBtn, int negBtn) {
    if (id < 0 || id >= s_actionCount) return;
    s_actions[id].mousePos = posBtn;
    s_actions[id].mouseNeg = negBtn;
}

// Assigns positive and optional negative gamepad buttons to an action.
void Input_BindPadButton(int id, int posBtn, int negBtn) {
    if (id < 0 || id >= s_actionCount) return;
    s_actions[id].padBtnPos = posBtn;
    s_actions[id].padBtnNeg = negBtn;
}

// Assigns a gamepad analog axis or trigger to an action.
void Input_BindPadAxis(int id, int axis, float scale, bool isTrigger) {
    if (id < 0 || id >= s_actionCount) return;
    s_actions[id].padAxis      = axis;
    s_actions[id].padAxisScale = scale;
    s_actions[id].padIsTrigger = isTrigger;
}

// Updates global input tuning parameters (such as deadzones).
void Input_SetParam(const char *param, float value) {
    if (!param) return;
    if (strcmp(param, "stick_deadzone")   == 0) s_stickDeadzone   = Clamp(value, 0.0f, 0.95f);
    if (strcmp(param, "trigger_deadzone") == 0) s_triggerDeadzone = Clamp(value, -1.0f, 0.9f);
}

//----------------------------------------------------------------------------------
// Disk persistence (Configs/input.cfg)
//----------------------------------------------------------------------------------

// Writes deadzone parameters and action bindings to a plain-text config file.
bool Input_Save(const char *cfgPath) {
    if (cfgPath && cfgPath[0] != '\0') {
        strncpy(s_cfgPath, cfgPath, sizeof(s_cfgPath) - 1);
        s_cfgPath[sizeof(s_cfgPath) - 1] = '\0';
    }

    FILE *f = fopen(s_cfgPath, "w");
    if (!f) {
        TraceLog(LOG_ERROR, "[input] failed to save %s", s_cfgPath);
        return false;
    }

    fprintf(f, "stick_deadzone = %.4f\n",   s_stickDeadzone);
    fprintf(f, "trigger_deadzone = %.4f\n", s_triggerDeadzone);

    for (int i = 0; i < s_actionCount; i++) {
        const InputAction &A = s_actions[i];
        fprintf(f, "act_%s = %d %d %d %d %d %d %d %d %.4f %d\n",
                A.name, (int)A.kind,
                A.keyPos, A.keyNeg,
                A.mousePos, A.mouseNeg,
                A.padBtnPos, A.padBtnNeg,
                A.padAxis, A.padAxisScale, A.padIsTrigger ? 1 : 0);
    }

    fclose(f);
    TraceLog(LOG_INFO, "[input] saved to %s (%d actions)", s_cfgPath, s_actionCount);
    return true;
}

// Loads deadzone parameters and action bindings from a plain-text config file.
bool Input_Load(const char *cfgPath) {
    if (cfgPath && cfgPath[0] != '\0') {
        strncpy(s_cfgPath, cfgPath, sizeof(s_cfgPath) - 1);
        s_cfgPath[sizeof(s_cfgPath) - 1] = '\0';
    }

    FILE *f = fopen(s_cfgPath, "r");
    if (!f) return false;

    Input_Clear();
    char line[256];

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;

        float paramVal = 0.0f;
        if (sscanf(line, "stick_deadzone = %f", &paramVal) == 1) {
            Input_SetParam("stick_deadzone", paramVal);
            continue;
        }
        if (sscanf(line, "trigger_deadzone = %f", &paramVal) == 1) {
            Input_SetParam("trigger_deadzone", paramVal);
            continue;
        }

        char name[32];
        int kind, kPos, kNeg, mPos, mNeg, pPos, pNeg, pAxis, pTrig;
        float pScale;
        if (sscanf(line, "act_%31s = %d %d %d %d %d %d %d %d %f %d",
                   name, &kind, &kPos, &kNeg, &mPos, &mNeg, &pPos, &pNeg, &pAxis, &pScale, &pTrig) == 11) {
            int id = Input_Define(name, (InputKind)kind);
            Input_BindKey(id, kPos, kNeg);
            Input_BindMouse(id, mPos, mNeg);
            Input_BindPadButton(id, pPos, pNeg);
            Input_BindPadAxis(id, pAxis, pScale, pTrig != 0);
        }
    }

    fclose(f);
    TraceLog(LOG_INFO, "[input] loaded from %s (%d actions)", s_cfgPath, s_actionCount);
    return s_actionCount > 0;
}

//----------------------------------------------------------------------------------
// Per-frame evaluation and state queries
//----------------------------------------------------------------------------------

// Polls all registered actions for the current frame.
void Input_Update() {
    int pad = InputGamepadId();

    for (int i = 0; i < s_actionCount; i++) {
        InputAction &A = s_actions[i];

        A.pressed = KeyOn(A.keyPos, true)
                 || MouseOn(A.mousePos, true)
                 || PadBtnOn(pad, A.padBtnPos, true);

        if (A.kind == INPUT_AXIS) {
            float v = ((float)KeyOn(A.keyPos, false)   - (float)KeyOn(A.keyNeg, false))
                    + ((float)MouseOn(A.mousePos, false) - (float)MouseOn(A.mouseNeg, false));

            if (pad >= 0) {
                v += (float)PadBtnOn(pad, A.padBtnPos, false)
                   - (float)PadBtnOn(pad, A.padBtnNeg, false);

                if (A.padAxis >= 0) {
                    float ax = A.padIsTrigger ? ReadTrigger(pad, A.padAxis)
                                              : ReadStick(pad, A.padAxis);
                    if (ax != 0.0f) v = ax * A.padAxisScale;
                }
            }
            A.value  = Clamp(v, -1.0f, 1.0f);
            A.active = (fabsf(A.value) > 0.001f);
        } else {
            bool on = KeyOn(A.keyPos, false)
                   || MouseOn(A.mousePos, false)
                   || PadBtnOn(pad, A.padBtnPos, false);
            A.active = on;
            A.value  = on ? 1.0f : 0.0f;
        }
    }
}

// Returns the current-frame axis value for a named action.
float Input_Axis(const char *name) {
    int id = Input_Find(name);
    return (id >= 0) ? s_actions[id].value : 0.0f;
}

// Returns true while the named action is held/active.
bool Input_Down(const char *name) {
    int id = Input_Find(name);
    return (id >= 0) ? s_actions[id].active : false;
}

// Returns true only on the frame the named action was newly pressed.
bool Input_Pressed(const char *name) {
    int id = Input_Find(name);
    return (id >= 0) ? s_actions[id].pressed : false;
}

// Returns per-frame mouse delta in pixels.
Vector2 Input_MouseDelta() {
    return GetMouseDelta();
}

// Returns the first available gamepad slot index, or -1 if none is connected.
int InputGamepadId() {
    for (int i = 0; i < MAX_PADS; i++) if (IsGamepadAvailable(i)) return i;
    return -1;
}

// Returns true if at least one gamepad is connected.
bool InputGamepadConnected() {
    return InputGamepadId() >= 0;
}

// Returns the active gamepad name, or a fallback label when using keyboard and mouse.
const char *InputInputName() {
    int p = InputGamepadId();
    return (p >= 0) ? GetGamepadName(p) : "Keyboard + Mouse";
}
