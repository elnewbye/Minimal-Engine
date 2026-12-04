#include "Display.h"
#include "../../src/game/tools/DrawKit.h"
#include "LoadSettings.h"
#include "Profiler.h"
#include <cstdio>
#include <raymath.h>
#include "rlgl.h"
#define RLIGHTS_IMPLEMENTATION
#include "rlights.h"

Model  cubeModel;
Shader vectorShader;

static DisplayConfig   s_cfg;
static Shader          lightShader;
static Shader          postProcessShader = { 0 };
static Texture2D       quadDummyTex;
static RenderTexture2D screenTarget;
static Light           lights[MAX_LIGHTS];

static int s_locLightAmbient   = -1;
static int s_locLightViewPos    = -1;
static int s_locVectorViewPos   = -1;

static void (*s_onRender3D)(const Camera &) = nullptr;
static void (*s_onRender2D)()               = nullptr;
static double prevEndDrawMs = 0.0;

// Builds a shader from optional vertex and fragment filenames inside a directory.
static Shader LoadFromDir(const char *dir, const char *vs, const char *fs) {
    char vsPath[256] = { 0 };
    char fsPath[256] = { 0 };
    if (vs && vs[0] != '\0') snprintf(vsPath, sizeof(vsPath), "%s/%s", dir, vs);
    if (fs && fs[0] != '\0') snprintf(fsPath, sizeof(fsPath), "%s/%s", dir, fs);
    return LoadShader(vsPath[0] ? vsPath : nullptr, fsPath[0] ? fsPath : nullptr);
}

// Loads display and shader parameters from a settings config file into s_cfg.
static void LoadDisplayConfig(const char *cfgPath) {
    s_cfg = DisplayConfig{};
    if (!cfgPath || cfgPath[0] == '\0') return;

    SettingsTable tbl = Settings_Load(cfgPath);
    if (tbl.count == 0) return;

    s_cfg.renderScale = Settings_GetFloat(tbl,  "render_scale", s_cfg.renderScale);
    s_cfg.nearClip    = Settings_GetFloat(tbl,  "near_clip",    s_cfg.nearClip);
    s_cfg.farClip     = Settings_GetFloat(tbl,  "far_clip",     s_cfg.farClip);
    s_cfg.fogDistance = Settings_GetFloat(tbl,  "fog_distance", s_cfg.fogDistance);
    s_cfg.shaderDir   = Settings_GetString(tbl, "shader_dir",   s_cfg.shaderDir);
    s_cfg.vectorVs    = Settings_GetString(tbl, "vector_vs",    s_cfg.vectorVs);
    s_cfg.vectorFs    = Settings_GetString(tbl, "vector_fs",    s_cfg.vectorFs);
    s_cfg.lightVs     = Settings_GetString(tbl, "light_vs",     s_cfg.lightVs);
    s_cfg.lightFs     = Settings_GetString(tbl, "light_fs",     s_cfg.lightFs);
}

// Allocates a bilinear-filtered offscreen render target scaled from current screen size.
static void CreateScaledRenderTarget(float renderScale) {
    float safeScale = (renderScale > 0.1f && renderScale <= 2.0f) ? renderScale : 1.0f;
    s_cfg.renderScale = safeScale;
    int rtW = (int)(GetScreenWidth()  * safeScale);
    int rtH = (int)(GetScreenHeight() * safeScale);
    if (rtW < 1) rtW = 1;
    if (rtH < 1) rtH = 1;
    screenTarget = LoadRenderTexture(rtW, rtH);
    SetTextureFilter(screenTarget.texture, TEXTURE_FILTER_BILINEAR);
}

// Initializes display resources, shaders, render target, lights, and DrawKit.
void Display_Init(const char *cfgPath) {
    LoadDisplayConfig(cfgPath);
    rlEnableBackfaceCulling();

    cubeModel = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));

    vectorShader = LoadFromDir(s_cfg.shaderDir, s_cfg.vectorVs, s_cfg.vectorFs);
    s_locVectorViewPos = GetShaderLocation(vectorShader, "viewPos");
    vectorShader.locs[SHADER_LOC_VECTOR_VIEW] = s_locVectorViewPos;

    lightShader = LoadFromDir(s_cfg.shaderDir, s_cfg.lightVs, s_cfg.lightFs);
    s_locLightViewPos = GetShaderLocation(lightShader, "viewPos");
    s_locLightAmbient = GetShaderLocation(lightShader, "ambient");
    lightShader.locs[SHADER_LOC_VECTOR_VIEW] = s_locLightViewPos;

    Image whiteImg = GenImageColor(1, 1, WHITE);
    quadDummyTex = LoadTextureFromImage(whiteImg);
    UnloadImage(whiteImg);

    CreateScaledRenderTarget(s_cfg.renderScale);

    cubeModel.materials[0].shader = lightShader;
    cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    float ambient[4] = { 0.15f, 0.18f, 0.22f, 1.0f };
    if (s_locLightAmbient >= 0) {
        SetShaderValue(lightShader, s_locLightAmbient, ambient, SHADER_UNIFORM_VEC4);
    }

    lights[0] = CreateLight(LIGHT_POINT, { -2, 1, -2 }, Vector3Zero(), YELLOW, lightShader);
    lights[1] = CreateLight(LIGHT_POINT, {  2, 1,  2 }, Vector3Zero(), RED,    lightShader);
    lights[2] = CreateLight(LIGHT_POINT, { -2, 1,  2 }, Vector3Zero(), GREEN,  lightShader);
    lights[3] = CreateLight(LIGHT_POINT, {  2, 1, -2 }, Vector3Zero(), BLUE,   lightShader);
    for (int i = 0; i < MAX_LIGHTS; i++) UpdateLightValues(lightShader, lights[i]);

    DrawKit_Init(lightShader);
}

// Recreates the scaled render target with a new renderScale factor.
void Display_ReloadTarget(float renderScale) {
    if (screenTarget.id != 0) {
        UnloadRenderTexture(screenTarget);
        screenTarget = { 0 };
    }
    CreateScaledRenderTarget(renderScale);
}

// Releases all GPU resources owned by the display module.
void Display_Shutdown() {
    DrawKit_Shutdown();

    if (screenTarget.id != 0) {
        UnloadRenderTexture(screenTarget);
        screenTarget = { 0 };
    }
    if (quadDummyTex.id != 0) {
        UnloadTexture(quadDummyTex);
        quadDummyTex = { 0 };
    }
    if (vectorShader.id != 0) {
        UnloadShader(vectorShader);
        vectorShader = { 0 };
    }
    if (lightShader.id != 0) {
        UnloadShader(lightShader);
        lightShader = { 0 };
    }
    if (cubeModel.meshCount > 0) {
        UnloadModel(cubeModel);
        cubeModel = { 0 };
    }
}

// Returns the active display configuration.
const DisplayConfig& Display_GetConfig()                     { return s_cfg; }

// Returns the primary 3D lighting shader.
Shader               Display_LightingShader()                { return lightShader; }

// Returns a 1x1 white dummy texture.
Texture2D            Display_DummyTexture()                  { return quadDummyTex; }

// Sets an optional full-screen post-processing shader.
void                 Display_SetPostProcessShader(Shader s)  { postProcessShader = s; }

// Registers the callback invoked during the 3D scene pass.
void                 Display_SetRender3DCallback(void (*cb)(const Camera &)) { s_onRender3D = cb; }

// Registers the callback invoked during the 2D / HUD pass.
void                 Display_SetRender2DCallback(void (*cb)())               { s_onRender2D = cb; }

// Toggles a light slot and pushes updated uniform values to lightShader.
void Display_ToggleLight(int i) {
    if (i < 0 || i >= MAX_LIGHTS) return;
    lights[i].enabled = !lights[i].enabled;
    UpdateLightValues(lightShader, lights[i]);
}

// Renders 3D geometry into the scaled target, composites to screen, and runs 2D/UI passes.
void Display_Frame(const Camera &camera, int fps) {
    float camPos[3] = { camera.position.x, camera.position.y, camera.position.z };
    if (s_locLightViewPos >= 0) {
        SetShaderValue(lightShader, s_locLightViewPos, camPos, SHADER_UNIFORM_VEC3);
    }
    if (s_locVectorViewPos >= 0) {
        SetShaderValue(vectorShader, s_locVectorViewPos, camPos, SHADER_UNIFORM_VEC3);
    }

    Profiler_Begin(PROF_DRAW3D);
    BeginTextureMode(screenTarget);
        ClearBackground(BLACK);
        if (s_cfg.nearClip > 0.001f && s_cfg.farClip > s_cfg.nearClip) {
            rlSetClipPlanes(s_cfg.nearClip, s_cfg.farClip);
        }
        BeginMode3D(camera);
            if (s_onRender3D) s_onRender3D(camera);
            DrawKit_Flush3D(lightShader);
        EndMode3D();
    EndTextureMode();
    Profiler_End(PROF_DRAW3D);

    BeginDrawing();
        if (postProcessShader.id > 0) BeginShaderMode(postProcessShader);
        DrawTexturePro(screenTarget.texture,
            { 0, 0, (float)screenTarget.texture.width, -(float)screenTarget.texture.height },
            { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() }, { 0, 0 }, 0.0f, WHITE);
        if (postProcessShader.id > 0) EndShaderMode();

        if (s_onRender2D) s_onRender2D();
        Profiler_Draw(fps);

        if (Profiler_Visible()) {
            DrawText(TextFormat("GPU/Swap: %.2f ms", prevEndDrawMs), 20, 405, 20, SKYBLUE);
        }

        double tSwap = GetTime();
    EndDrawing();
    prevEndDrawMs = (GetTime() - tSwap) * 1000.0;
}
