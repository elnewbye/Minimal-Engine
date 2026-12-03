#ifndef HUD_H
#define HUD_H

#include <raylib.h>

void Hud_Init(const char *cfgPath = "Configs/hud.cfg");
void Hud_Shutdown();

// API genérica para que cualquier juego manipule capas y uniforms
int  Hud_FindLayer(const char *name);
int  Hud_AddLayer(const char *name, const char *vsPath, const char *fsPath,
                  Rectangle rect, bool centered = false, bool isPostProcess = false);
void Hud_SetLayerOffset(int layerId, float offsetX, float offsetY);
void Hud_SetLayerVisible(int layerId, bool visible);

// Envía un float a TODOS los shaders del HUD que declaren ese uniform (cacheado)
void Hud_SetFloat(const char *uniformName, float value);

void Hud_Draw();

#endif
