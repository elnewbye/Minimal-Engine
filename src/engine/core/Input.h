#ifndef INPUT_H
#define INPUT_H

#include <raylib.h>

// Defines how a logical input action is evaluated from raw devices.
enum InputKind { INPUT_HOLD, INPUT_PRESS, INPUT_AXIS };

// Resets all registered actions, bindings, and runtime input state.
void    Input_Clear();

// Polls hardware devices (keyboard, mouse, gamepad) and refreshes action states for the current frame.
void    Input_Update();

// Registers a named action with a given InputKind and returns its action ID (or negative on failure).
int     Input_Define(const char *name, InputKind kind);

// Looks up an existing action ID by name; returns a negative value if not found.
int     Input_Find(const char *name);

// Binds keyboard keys to an action ID; negKey allows bipolar/axis inputs (0 = unused).
void    Input_BindKey(int id, int posKey, int negKey = 0);

// Binds mouse buttons to an action ID; negBtn allows bipolar/axis inputs (-1 = unused).
void    Input_BindMouse(int id, int posBtn, int negBtn = -1);

// Binds gamepad buttons to an action ID; negBtn allows bipolar/axis inputs (-1 = unused).
void    Input_BindPadButton(int id, int posBtn, int negBtn = -1);

// Binds a gamepad analog axis or trigger to an action ID with scaling and trigger normalization.
void    Input_BindPadAxis(int id, int axis, float scale = 1.0f, bool isTrigger = false);

// Adjusts a named tuning parameter (such as deadzone, sensitivity, or smoothing).
void    Input_SetParam(const char *param, float value);

// Returns the evaluated axis value in [-1, 1] (or [0, 1] for triggers/unipolar bindings) by action name.
float   Input_Axis(const char *name);

// Returns true while the named action is held down during the current frame.
bool    Input_Down(const char *name);

// Returns true only on the frame the named action transitions to pressed.
bool    Input_Pressed(const char *name);

// Returns per-frame mouse cursor movement delta in pixels.
Vector2 Input_MouseDelta();

// Serializes current input bindings and parameters to a config file on disk.
bool    Input_Save(const char *cfgPath = "Configs/input.cfg");

// Loads input bindings and parameters from a config file on disk.
bool    Input_Load(const char *cfgPath = "Configs/input.cfg");

// Returns true if an active gamepad is currently connected.
bool        InputGamepadConnected();

// Returns the active gamepad index/ID, or -1 if none is connected.
int         InputGamepadId();

// Returns a human-readable label for the last active input device or binding.
const char *InputInputName();

#endif
