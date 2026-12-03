#include "hud.h"
#include "Display.h"
#include "LoadSettings.h"
#include <cstring>
#include <cstdio>

static constexpr int MAX_HUD_LAYERS   = 16;
static constexpr int MAX_HUD_UNIFORMS = 32;

struct HudLayer {
    char      name[32];
    Shader    shader;
    Rectangle rect;
    float     offsetX;
    float     offsetY;
    bool      centered;
    bool      isPostProcess;
    bool      visible;
    int       uniformLocs[MAX_HUD_UNIFORMS];
};

struct HudUniform {
    char  name[32];
    float value;
    bool  dirty;
};

static HudLayer   s_layers[MAX_HUD_LAYERS];
static int        s_layerCount = 0;

static HudUniform s_uniforms[MAX_HUD_UNIFORMS];
static int        s_uniformCount = 0;

static int GetOrCreateUniform(const char *name) {
    for (int i = 0; i < s_uniformCount; i++) {
        if (strcmp(s_uniforms[i].name, name) == 0) return i;
    }
    if (s_uniformCount >= MAX_HUD_UNIFORMS) return -1;

    int idx = s_uniformCount++;
    strncpy(s_uniforms[idx].name, name, sizeof(s_uniforms[idx].name) - 1);
    s_uniforms[idx].name[sizeof(s_uniforms[idx].name) - 1] = '\0';
    s_uniforms[idx].value = 0.0f;
    s_uniforms[idx].dirty = true;

    for (int l = 0; l < s_layerCount; l++) {
        s_layers[l].uniformLocs[idx] = GetShaderLocation(s_layers[l].shader, name);
    }
    return idx;
}

int Hud_FindLayer(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < s_layerCount; i++) {
        if (strcmp(s_layers[i].name, name) == 0) return i;
    }
    return -1;
}

int Hud_AddLayer(const char *name, const char *vsPath, const char *fsPath,
                 Rectangle rect, bool centered, bool isPostProcess) {
    if (s_layerCount >= MAX_HUD_LAYERS) return -1;

    int id = s_layerCount++;
    HudLayer &L = s_layers[id];
    memset(&L, 0, sizeof(L));

    strncpy(L.name, name ? name : "layer", sizeof(L.name) - 1);
    L.shader        = LoadShader(vsPath, fsPath);
    L.rect          = rect;
    L.centered      = centered;
    L.isPostProcess = isPostProcess;
    L.visible       = true;

    for (int u = 0; u < s_uniformCount; u++) {
        L.uniformLocs[u] = GetShaderLocation(L.shader, s_uniforms[u].name);
    }

    if (isPostProcess) {
        Display_SetPostProcessShader(L.shader);
    }
    return id;
}

void Hud_SetLayerOffset(int layerId, float offsetX, float offsetY) {
    if (layerId < 0 || layerId >= s_layerCount) return;
    s_layers[layerId].offsetX = offsetX;
    s_layers[layerId].offsetY = offsetY;
}

void Hud_SetLayerVisible(int layerId, bool visible) {
    if (layerId < 0 || layerId >= s_layerCount) return;
    s_layers[layerId].visible = visible;
}

void Hud_SetFloat(const char *uniformName, float value) {
    int u = GetOrCreateUniform(uniformName);
    if (u < 0) return;

    if (s_uniforms[u].value != value || s_uniforms[u].dirty) {
        s_uniforms[u].value = value;
        s_uniforms[u].dirty = true;
    }
}

void Hud_Init(const char *cfgPath) {
    s_layerCount   = 0;
    s_uniformCount = 0;

    SettingsTable tbl = Settings_Load(cfgPath);
    if (tbl.count == 0) return;

    const char *dir = Settings_GetString(tbl, "shader_dir", Display_GetConfig().shaderDir);
    int count       = (int)Settings_GetFloat(tbl, "layer_count", 0.0f);

    for (int i = 0; i < count && i < MAX_HUD_LAYERS; i++) {
        char nameBuf[32];
        snprintf(nameBuf, sizeof(nameBuf), "layer_%d", i);

        const char *name = Settings_GetString(tbl, TextFormat("layer%d_name", i), nameBuf);
        const char *vs   = Settings_GetString(tbl, TextFormat("layer%d_vs",   i), "");
        const char *fs   = Settings_GetString(tbl, TextFormat("layer%d_fs",   i), "");

        char vsPath[256] = { 0 };
        char fsPath[256] = { 0 };
        if (vs && vs[0] != '\0') snprintf(vsPath, sizeof(vsPath), "%s/%s", dir, vs);
        if (fs && fs[0] != '\0') snprintf(fsPath, sizeof(fsPath), "%s/%s", dir, fs);

        Rectangle rect = {
            Settings_GetFloat(tbl, TextFormat("layer%d_x", i), 0.0f),
            Settings_GetFloat(tbl, TextFormat("layer%d_y", i), 0.0f),
            Settings_GetFloat(tbl, TextFormat("layer%d_w", i), (float)GetScreenWidth()),
            Settings_GetFloat(tbl, TextFormat("layer%d_h", i), (float)GetScreenHeight())
        };

        bool centered = Settings_GetFloat(tbl, TextFormat("layer%d_centered", i), 0.0f) > 0.5f;
        bool isPost   = Settings_GetFloat(tbl, TextFormat("layer%d_post",     i), 0.0f) > 0.5f;

        Hud_AddLayer(name,
                     vsPath[0] ? vsPath : nullptr,
                     fsPath[0] ? fsPath : nullptr,
                     rect, centered, isPost);
    }
}

void Hud_Shutdown() {
    Display_SetPostProcessShader({ 0 });
    for (int i = 0; i < s_layerCount; i++) {
        UnloadShader(s_layers[i].shader);
    }
    s_layerCount   = 0;
    s_uniformCount = 0;
}

void Hud_Draw() {
    Hud_SetFloat("uTime", (float)GetTime());

    // 1. Subir solo los uniforms que cambiaron a las capas que los usen
    for (int u = 0; u < s_uniformCount; u++) {
        if (!s_uniforms[u].dirty) continue;
        for (int l = 0; l < s_layerCount; l++) {
            SetShaderValue(s_layers[l].shader, s_layers[l].uniformLocs[u],
                           &s_uniforms[u].value, SHADER_UNIFORM_FLOAT);
        }
        s_uniforms[u].dirty = false;
    }

    // 2. Dibujar capas 2D (las de post-proceso las dibuja Display_Frame)
    Texture2D dummy = Display_DummyTexture();
    float screenW   = (float)GetScreenWidth();
    float screenH   = (float)GetScreenHeight();

    for (int l = 0; l < s_layerCount; l++) {
        const HudLayer &L = s_layers[l];
        if (!L.visible || L.isPostProcess) continue;

        Rectangle dst = L.rect;
        if (L.centered) {
            dst.x = (screenW - dst.width)  * 0.5f;
            dst.y = (screenH - dst.height) * 0.5f;
        }
        dst.x += L.offsetX;
        dst.y += L.offsetY;

        BeginShaderMode(L.shader);
            DrawTexturePro(dummy, { 0, 0, 1, 1 }, dst, { 0, 0 }, 0.0f, WHITE);
        EndShaderMode();
    }
}
