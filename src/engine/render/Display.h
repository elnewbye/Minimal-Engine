#ifndef DISPLAY_H
#define DISPLAY_H

#include <raylib.h>

struct DisplayConfig {
    float renderScale     = 0.85f;
    float nearClip        = 1.0f;
    float farClip         = 35000.0f;
    float fogDistance     = 4850.0f;
    const char *shaderDir = "resources/shaders/glsl330";
    const char *vectorVs  = "vector_wire.vs";
    const char *vectorFs  = "vector_wire.fs";
    const char *lightVs   = "lighting.vs";
    const char *lightFs   = "lighting.fs";
};

extern Model  cubeModel;
extern Shader vectorShader;

void                 Display_Init(const char *cfgPath = "resources/config/display.cfg");
void                 Display_Shutdown();
void                 Display_ReloadTarget(float renderScale);
const DisplayConfig& Display_GetConfig();

Shader    Display_LightingShader();
Texture2D Display_DummyTexture();
void      Display_ToggleLight(int i);

// Soporte para LightKit y control ambiental
int       Display_MaxLights();
void      Display_SetAmbient(Color ambient);
void      Display_SyncLight(int slot, int type, Vector3 position, Vector3 target, Color color, bool enabled);

void      Display_SetPostProcessShader(Shader shader);
void      Display_SetRender3DCallback(void (*cb)(const Camera &cam));
void      Display_SetRender2DCallback(void (*cb)());

void      Display_Frame(const Camera &camera, int fps);

#endif
