#ifndef INPUT_H
#define INPUT_H

#include <raylib.h>

enum InputKind { INPUT_HOLD, INPUT_PRESS, INPUT_AXIS };

void    Input_Clear();
void    Input_Update();

int     Input_Define(const char *name, InputKind kind);
int     Input_Find(const char *name);
void    Input_BindKey(int id, int posKey, int negKey = 0);
void    Input_BindMouse(int id, int posBtn, int negBtn = -1);
void    Input_BindPadButton(int id, int posBtn, int negBtn = -1);
void    Input_BindPadAxis(int id, int axis, float scale = 1.0f, bool isTrigger = false);
void    Input_SetParam(const char *param, float value);

float   Input_Axis(const char *name);
bool    Input_Down(const char *name);
bool    Input_Pressed(const char *name);
Vector2 Input_MouseDelta();

bool    Input_Save(const char *cfgPath = "Configs/input.cfg");
bool    Input_Load(const char *cfgPath = "Configs/input.cfg");

bool        InputGamepadConnected();
int         InputGamepadId();
const char *InputInputName();

#endif
