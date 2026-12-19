#ifndef DISPLAY_H
#define DISPLAY_H

#include <raylib.h>

struct DisplayConfig {
    float renderScale      = 0.85f;
    float nearClip         = 1.0f;
    float farClip          = 35000.0f;
    float fogDistance      = 4850.0f;
    int   shadowMapRes     = 1024;    // resolución por tile (atlas = clamp(res, 256, 2048) * 4)
    float shadowMaxDist    = 120.0f;
    float shadowDirSize    = 60.0f;
    float shadowRange      = 120.0f;
    int   shadowMaxPoint   = 2;       // cada luz puntual consume 6 tiles de los 16
    bool  shadows          = true;
    const char *shaderDir  = "resources/shaders/glsl330";
    const char *vectorVs   = "vector_wire.vs";
    const char *vectorFs   = "vector_wire.fs";
    const char *lightVs    = "lighting.vs";
    const char *lightFs    = "lighting.fs";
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

// Control del atlas de sombras
void      Display_SetShadowLightSlot(int slot); // -1 = automático
void      Display_SetLightCastShadow(int slot, bool cast);
bool      Display_GetLightCastShadow(int slot);
void      Display_SetShadowsEnabled(bool enabled);
bool      Display_ShadowsEnabled();
bool      Display_IsShadowPass();
int       Display_ShadowTilesUsed();
void      Display_DrawShadowAtlasDebug(int x, int y, int size);

// Soporte para LightKit y control ambiental
int       Display_MaxLights();
void      Display_SetAmbient(Color ambient);
void      Display_SyncLight(int slot, int type, Vector3 position, Vector3 target, Color color, bool enabled);

void      Display_SetPostProcessShader(Shader shader);
void      Display_SetRender3DCallback(void (*cb)(const Camera &cam));
void      Display_SetRender2DCallback(void (*cb)());

void      Display_Frame(const Camera &camera, int fps);

#endif
