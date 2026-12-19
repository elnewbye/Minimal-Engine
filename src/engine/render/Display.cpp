#include "Display.h"
#include "../../src/game/tools/DrawKit.h"
#include "LoadSettings.h"
#include "Profiler.h"
#include <algorithm>
#include <cmath>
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
static RenderTexture2D shadowAtlas = { 0 };
static Light           lights[MAX_LIGHTS];

// ---- Atlas de sombras -------------------------------------------------------------------------
// Una textura de profundidad kShadowGrid x kShadowGrid tiles. Direccional/spot usan 1 tile; las
// puntuales 6 (cubemap). Cada frame se eligen las luces que entran en el presupuesto de tiles.
static const int kShadowGrid     = 4;
static const int kMaxShadowTiles = kShadowGrid * kShadowGrid;   // debe coincidir con MAX_SHADOW_TILES del shader
static_assert(MAX_LIGHTS <= 20, "lighting.fs declara 20 luces");

static const float kSpotFov  = 92.0f;   // el cono visible del spot es ~88 grados
static const float kPointFov = 94.0f;   // 90 + margen para que el PCF no salga de la cara
static const float kShadowNear = 0.2f;

struct ShadowPlan { int light; int firstTile; int tileCount; };

struct ShadowTile {
    Camera3D cam;
    float    nearP;
    float    farP;
    bool     ortho;
    float    texelWorld;   // ortográfica: metros por texel; perspectiva: 2*tan(fov/2)/res (se multiplica por la profundidad)
    Matrix   viewProj;
};

static ShadowTile s_tiles[kMaxShadowTiles];
static bool       s_castShadow[MAX_LIGHTS];
static bool       s_shadowsEnabled = true;
static bool       s_inShadowPass   = false;
static int        s_tileRes        = 1024;
static int        s_atlasRes       = 4096;
static int        s_usedTiles      = 0;

static int s_locLightAmbient    = -1;
static int s_locLightViewPos    = -1;
static int s_locShadowMap       = -1;
static int s_locShadowBase      = -1;
static int s_locShadowRect      = -1;
static int s_locShadowParams    = -1;
static int s_locShadowVP[kMaxShadowTiles];
static int s_locVectorViewPos   = -1;
static int s_shadowLightSlot    = -1;

static void (*s_onRender3D)(const Camera &) = nullptr;
static void (*s_onRender2D)()               = nullptr;
static double prevEndDrawMs = 0.0;

static RenderTexture2D LoadShadowmapRenderTexture(int width, int height) {
    RenderTexture2D target = { 0 };
    if (width < 1) width = 1;
    if (height < 1) height = 1;

    target.id = rlLoadFramebuffer();
    target.texture.width = width;
    target.texture.height = height;

    if (target.id > 0) {
        rlEnableFramebuffer(target.id);

        target.depth.id = rlLoadTextureDepth(width, height, false);
        target.depth.width = width;
        target.depth.height = height;
        target.depth.format = 19; // DEPTH_COMPONENT_24BIT
        target.depth.mipmaps = 1;

        rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);

        if (rlFramebufferComplete(target.id)) {
            TRACELOG(LOG_INFO, "FBO: [ID %i] Shadowmap framebuffer created successfully", target.id);
        }

        rlDisableFramebuffer();
    } else {
        TRACELOG(LOG_WARNING, "FBO: Shadowmap framebuffer can not be created");
    }

    return target;
}

static void UnloadShadowmapRenderTexture(RenderTexture2D target) {
    if (target.id > 0) {
        rlUnloadFramebuffer(target.id);
    }
}

static Vector3 SafeNormalize(Vector3 v, Vector3 fallback) {
    float len = Vector3Length(v);
    return (len > 1e-5f) ? Vector3Scale(v, 1.0f / len) : fallback;
}

// "Arriba" para la cámara de la luz: evita el caso degenerado dir ~ paralelo a Y (foco apuntando al suelo).
static Vector3 PickUp(Vector3 dir) {
    return (std::fabs(dir.y) > 0.98f) ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 0.0f, 1.0f, 0.0f };
}

static ShadowTile MakeDirectionalTile(const Light &L, const Camera &viewer) {
    ShadowTile t{};
    Vector3 dir   = SafeNormalize(Vector3Subtract(L.target, L.position), { -0.35f, -1.0f, -0.35f });
    Vector3 up    = PickUp(dir);
    Vector3 right = Vector3Normalize(Vector3CrossProduct(dir, up));
    Vector3 trueUp = Vector3CrossProduct(right, dir);

    float size  = s_cfg.shadowDirSize;
    float texel = size / (float)s_tileRes;

    // Ajusta el centro a la rejilla de texels (en el espacio de la luz) para que el borde no "nade" al mover la cámara.
    Vector3 c = viewer.position;
    float cx = std::floor(Vector3DotProduct(c, right)  / texel) * texel;
    float cy = std::floor(Vector3DotProduct(c, trueUp) / texel) * texel;
    float cz = Vector3DotProduct(c, dir);
    Vector3 center = Vector3Add(Vector3Add(Vector3Scale(right, cx), Vector3Scale(trueUp, cy)), Vector3Scale(dir, cz));

    t.cam.up         = up;
    t.cam.target     = center;
    t.cam.position   = Vector3Subtract(center, Vector3Scale(dir, s_cfg.shadowRange * 0.5f));
    t.cam.fovy       = size;                    // en ortográfica fovy = alto del volumen
    t.cam.projection = CAMERA_ORTHOGRAPHIC;
    t.nearP = kShadowNear;
    t.farP  = s_cfg.shadowRange;
    t.ortho = true;
    t.texelWorld = texel;
    return t;
}

static ShadowTile MakeSpotTile(const Light &L) {
    ShadowTile t{};
    Vector3 dir = SafeNormalize(Vector3Subtract(L.target, L.position), { 0.0f, -1.0f, 0.0f });
    t.cam.position   = L.position;
    t.cam.target     = Vector3Add(L.position, dir);
    t.cam.up         = PickUp(dir);
    t.cam.fovy       = kSpotFov;
    t.cam.projection = CAMERA_PERSPECTIVE;
    t.nearP = kShadowNear;
    t.farP  = s_cfg.shadowRange;
    t.ortho = false;
    t.texelWorld = 2.0f * std::tan(kSpotFov * 0.5f * DEG2RAD) / (float)s_tileRes;
    return t;
}

// Orden de caras: +X, -X, +Y, -Y, +Z, -Z (el shader usa el mismo orden en pointFace()).
static ShadowTile MakePointFaceTile(const Light &L, int face) {
    static const Vector3 kFaceDir[6] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    ShadowTile t{};
    t.cam.position   = L.position;
    t.cam.target     = Vector3Add(L.position, kFaceDir[face]);
    t.cam.up         = (face == 2 || face == 3) ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 0.0f, 1.0f, 0.0f };
    t.cam.fovy       = kPointFov;
    t.cam.projection = CAMERA_PERSPECTIVE;
    t.nearP = kShadowNear;
    t.farP  = s_cfg.shadowRange;
    t.ortho = false;
    t.texelWorld = 2.0f * std::tan(kPointFov * 0.5f * DEG2RAD) / (float)s_tileRes;
    return t;
}

// Elige qué luces proyectan sombra este frame y les asigna tiles (direccionales > spots > puntuales; puntuales cuestan 6).
static int PlanShadows(const Camera &viewer, ShadowPlan *out) {
    struct Cand { int idx; float score; int cost; };
    Cand cands[MAX_LIGHTS];
    int n = 0;

    for (int i = 0; i < MAX_LIGHTS; i++) {
        const Light &L = lights[i];
        if (!L.enabled || !s_castShadow[i]) continue;
        if (L.color.r + L.color.g + L.color.b < 6) continue;   // luz prácticamente negra

        float score;
        if (L.type == 0) {
            score = -1.0e9f;                                       // el "sol" siempre primero
        } else if (L.type == 2) {
            float dist = Vector3Distance(L.position, viewer.position);
            if (dist > s_cfg.shadowMaxDist) continue;
            score = -5.0e8f + dist;                                // spots (linterna) antes que puntuales
        } else {
            float dist = Vector3Distance(L.position, viewer.position);
            if (dist > s_cfg.shadowMaxDist) continue;
            score = dist;                                          // puntuales al final (cuestan 6 tiles)
        }
        if (i == s_shadowLightSlot) score = -2.0e9f;               // prioridad manual
        cands[n++] = { i, score, (L.type == 1) ? 6 : 1 };
    }
    std::sort(cands, cands + n, [](const Cand &a, const Cand &b) { return a.score < b.score; });

    int planCount = 0, used = 0, points = 0;
    for (int k = 0; k < n; k++) {
        const Cand &c = cands[k];
        if (used + c.cost > kMaxShadowTiles) continue;
        if (lights[c.idx].type == 1) {
            if (points >= s_cfg.shadowMaxPoint) continue;
            points++;
        }
        out[planCount++] = { c.idx, used, c.cost };
        used += c.cost;
    }
    return planCount;
}

// Renderiza todos los tiles planificados en el atlas y deja en s_tiles[] sus matrices.
static void RenderShadowAtlas(const Camera &viewer, const ShadowPlan *plans, int planCount) {
    // Mientras se escribe el atlas el shader no debe muestrearlo (feedback loop).
    int none[MAX_LIGHTS];
    for (int i = 0; i < MAX_LIGHTS; i++) none[i] = -1;
    SetShaderValueV(lightShader, s_locShadowBase, none, SHADER_UNIFORM_INT, MAX_LIGHTS);

    s_inShadowPass = true;
    BeginTextureMode(shadowAtlas);
    rlEnableScissorTest();

    for (int p = 0; p < planCount; p++) {
        const Light &L = lights[plans[p].light];
        for (int f = 0; f < plans[p].tileCount; f++) {
            int ti = plans[p].firstTile + f;
            ShadowTile &t = s_tiles[ti];
            if (L.type == 0)      t = MakeDirectionalTile(L, viewer);
            else if (L.type == 2) t = MakeSpotTile(L);
            else                  t = MakePointFaceTile(L, f);

            int x = (ti % kShadowGrid) * s_tileRes;
            int y = (ti / kShadowGrid) * s_tileRes;
            rlViewport(x, y, s_tileRes, s_tileRes);
            rlScissor(x, y, s_tileRes, s_tileRes);   // el clear y el dibujo no se salen del tile
            ClearBackground(WHITE);

            rlSetClipPlanes(t.nearP, t.farP);
            rlSetCullFace(RL_CULL_FACE_FRONT);       // renderiza caras traseras: evita acné en las caras iluminadas
            BeginMode3D(t.cam);
                t.viewProj = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
                s_onRender3D(t.cam);
                DrawKit_Flush3D(lightShader);        // cajas/esferas/cilindros de DrawKit también proyectan sombra
            EndMode3D();
            rlSetCullFace(RL_CULL_FACE_BACK);
        }
    }

    rlDisableScissorTest();
    EndTextureMode();
    s_inShadowPass = false;
}

static Shader LoadFromDir(const char *dir, const char *vs, const char *fs) {
    char vsPath[256] = { 0 };
    char fsPath[256] = { 0 };
    if (vs && vs[0] != '\0') snprintf(vsPath, sizeof(vsPath), "%s/%s", dir, vs);
    if (fs && fs[0] != '\0') snprintf(fsPath, sizeof(fsPath), "%s/%s", dir, fs);
    return LoadShader(vsPath[0] ? vsPath : nullptr, fsPath[0] ? fsPath : nullptr);
}

static void LoadDisplayConfig(const char *cfgPath) {
    s_cfg = DisplayConfig{};
    if (!cfgPath || cfgPath[0] == '\0') return;

    SettingsTable tbl = Settings_Load(cfgPath);
    if (tbl.count == 0) return;

    s_cfg.renderScale  = Settings_GetFloat(tbl,  "render_scale",   s_cfg.renderScale);
    s_cfg.nearClip     = Settings_GetFloat(tbl,  "near_clip",      s_cfg.nearClip);
    s_cfg.farClip      = Settings_GetFloat(tbl,  "far_clip",       s_cfg.farClip);
    s_cfg.fogDistance  = Settings_GetFloat(tbl,  "fog_distance",   s_cfg.fogDistance);
    s_cfg.shadowMapRes = (int)Settings_GetFloat(tbl, "shadow_map_res", (float)s_cfg.shadowMapRes);
    s_cfg.shadowMaxDist  = Settings_GetFloat(tbl, "shadow_max_dist",  s_cfg.shadowMaxDist);
    s_cfg.shadowDirSize  = Settings_GetFloat(tbl, "shadow_dir_size",  s_cfg.shadowDirSize);
    s_cfg.shadowRange    = Settings_GetFloat(tbl, "shadow_range",     s_cfg.shadowRange);
    s_cfg.shadowMaxPoint = (int)Settings_GetFloat(tbl, "shadow_max_point", (float)s_cfg.shadowMaxPoint);
    s_cfg.shadows        = Settings_GetFloat(tbl, "shadows", s_cfg.shadows ? 1.0f : 0.0f) > 0.5f;
    s_cfg.shaderDir    = Settings_GetString(tbl, "shader_dir",     s_cfg.shaderDir);
    s_cfg.vectorVs     = Settings_GetString(tbl, "vector_vs",      s_cfg.vectorVs);
    s_cfg.vectorFs     = Settings_GetString(tbl, "vector_fs",      s_cfg.vectorFs);
    s_cfg.lightVs      = Settings_GetString(tbl, "light_vs",       s_cfg.lightVs);
    s_cfg.lightFs      = Settings_GetString(tbl, "light_fs",       s_cfg.lightFs);
}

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

void Display_Init(const char *cfgPath) {
    LoadDisplayConfig(cfgPath);
    rlEnableBackfaceCulling();

    cubeModel = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));

    vectorShader = LoadFromDir(s_cfg.shaderDir, s_cfg.vectorVs, s_cfg.vectorFs);
    s_locVectorViewPos = GetShaderLocation(vectorShader, "viewPos");
    vectorShader.locs[SHADER_LOC_VECTOR_VIEW] = s_locVectorViewPos;

    lightShader = LoadFromDir(s_cfg.shaderDir, s_cfg.lightVs, s_cfg.lightFs);
    s_locLightViewPos   = GetShaderLocation(lightShader, "viewPos");
    s_locLightAmbient   = GetShaderLocation(lightShader, "ambient");
    s_locShadowMap      = GetShaderLocation(lightShader, "shadowMap");
    s_locShadowBase     = GetShaderLocation(lightShader, "lightShadowBase");
    s_locShadowRect     = GetShaderLocation(lightShader, "shadowRect");
    s_locShadowParams   = GetShaderLocation(lightShader, "shadowParams");
    for (int i = 0; i < kMaxShadowTiles; i++) {
        s_locShadowVP[i] = GetShaderLocation(lightShader, TextFormat("shadowVP[%d]", i));
    }
    lightShader.locs[SHADER_LOC_VECTOR_VIEW] = s_locLightViewPos;

    s_tileRes  = std::clamp(s_cfg.shadowMapRes, 256, 2048);
    s_atlasRes = s_tileRes * kShadowGrid;
    s_shadowsEnabled = s_cfg.shadows;
    for (int i = 0; i < MAX_LIGHTS; i++) s_castShadow[i] = true;
    shadowAtlas = LoadShadowmapRenderTexture(s_atlasRes, s_atlasRes);

    Image whiteImg = GenImageColor(1, 1, WHITE);
    quadDummyTex = LoadTextureFromImage(whiteImg);
    UnloadImage(whiteImg);

    CreateScaledRenderTarget(s_cfg.renderScale);

    cubeModel.materials[0].shader = lightShader;
    cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    Display_SetAmbient({ 38, 46, 56, 255 });

    for (int i = 0; i < MAX_LIGHTS; i++) {
        lights[i] = CreateLight(LIGHT_POINT, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, WHITE, lightShader);
        lights[i].enabled = false;
        UpdateLightValues(lightShader, lights[i]);
    }

    // Sin sombras hasta que Display_Frame planifique el primer frame.
    int none[MAX_LIGHTS];
    for (int i = 0; i < MAX_LIGHTS; i++) none[i] = -1;
    SetShaderValueV(lightShader, s_locShadowBase, none, SHADER_UNIFORM_INT, MAX_LIGHTS);

    DrawKit_Init(lightShader);
}

void Display_ReloadTarget(float renderScale) {
    if (screenTarget.id != 0) {
        UnloadRenderTexture(screenTarget);
        screenTarget = { 0 };
    }
    CreateScaledRenderTarget(renderScale);
}

void Display_Shutdown() {
    DrawKit_Shutdown();

    UnloadShadowmapRenderTexture(shadowAtlas);
    shadowAtlas = { 0 };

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

const DisplayConfig& Display_GetConfig()                     { return s_cfg; }
Shader               Display_LightingShader()                { return lightShader; }
Texture2D            Display_DummyTexture()                  { return quadDummyTex; }
int                  Display_MaxLights()                     { return MAX_LIGHTS; }
void                 Display_SetShadowLightSlot(int slot)    { s_shadowLightSlot = slot; }

void Display_SetAmbient(Color ambient) {
    if (s_locLightAmbient < 0 || lightShader.id == 0) return;
    float amb[4] = {
        ambient.r / 255.0f,
        ambient.g / 255.0f,
        ambient.b / 255.0f,
        ambient.a / 255.0f
    };
    SetShaderValue(lightShader, s_locLightAmbient, amb, SHADER_UNIFORM_VEC4);
}

void Display_SyncLight(int slot, int type, Vector3 position, Vector3 target, Color color, bool enabled) {
    if (slot < 0 || slot >= MAX_LIGHTS || lightShader.id == 0) return;
    lights[slot].type     = type;
    lights[slot].position = position;
    lights[slot].target   = target;
    lights[slot].color    = color;
    lights[slot].enabled  = enabled;
    UpdateLightValues(lightShader, lights[slot]);
}

void Display_SetLightCastShadow(int slot, bool cast) {
    if (slot < 0 || slot >= MAX_LIGHTS) return;
    s_castShadow[slot] = cast;
}

bool Display_GetLightCastShadow(int slot) {
    return (slot >= 0 && slot < MAX_LIGHTS) ? s_castShadow[slot] : false;
}

void Display_SetShadowsEnabled(bool enabled)  { s_shadowsEnabled = enabled; }
bool Display_ShadowsEnabled()                 { return s_shadowsEnabled; }
bool Display_IsShadowPass()                   { return s_inShadowPass; }
int  Display_ShadowTilesUsed()                { return s_usedTiles; }

void Display_DrawShadowAtlasDebug(int x, int y, int size) {
    if (shadowAtlas.depth.id == 0) return;
    Texture2D tex = shadowAtlas.depth;
    tex.width  = s_atlasRes;
    tex.height = s_atlasRes;
    DrawRectangle(x - 2, y - 2, size + 4, size + 4, Color{ 0, 0, 0, 200 });
    DrawTexturePro(tex, { 0, 0, (float)s_atlasRes, -(float)s_atlasRes },
                   { (float)x, (float)y, (float)size, (float)size }, { 0, 0 }, 0.0f, WHITE);
    for (int i = 1; i < kShadowGrid; i++) {
        int o = i * size / kShadowGrid;
        DrawLine(x + o, y, x + o, y + size, Color{ 255, 255, 255, 60 });
        DrawLine(x, y + o, x + size, y + o, Color{ 255, 255, 255, 60 });
    }
    DrawText(TextFormat("shadow atlas: %d/%d tiles (%d px)", s_usedTiles, kMaxShadowTiles, s_atlasRes), x, y + size + 6, 14, SKYBLUE);
}

void                 Display_SetPostProcessShader(Shader s)  { postProcessShader = s; }
void                 Display_SetRender3DCallback(void (*cb)(const Camera &)) { s_onRender3D = cb; }
void                 Display_SetRender2DCallback(void (*cb)())               { s_onRender2D = cb; }

void Display_ToggleLight(int i) {
    if (i < 0 || i >= MAX_LIGHTS) return;
    lights[i].enabled = !lights[i].enabled;
    UpdateLightValues(lightShader, lights[i]);
}

void Display_Frame(const Camera &camera, int fps) {
    float camPos[3] = { camera.position.x, camera.position.y, camera.position.z };
    if (s_locLightViewPos >= 0) {
        SetShaderValue(lightShader, s_locLightViewPos, camPos, SHADER_UNIFORM_VEC3);
    }
    if (s_locVectorViewPos >= 0) {
        SetShaderValue(vectorShader, s_locVectorViewPos, camPos, SHADER_UNIFORM_VEC3);
    }

    Profiler_Begin(PROF_DRAW3D);

    // PASS 01: atlas de sombras (todas las luces con sombra que entren en el presupuesto de tiles)
    ShadowPlan plans[MAX_LIGHTS];
    int planCount = 0;
    s_usedTiles = 0;
    if (s_shadowsEnabled && shadowAtlas.id > 0 && s_onRender3D) {
        planCount = PlanShadows(camera, plans);
        if (planCount > 0) RenderShadowAtlas(camera, plans, planCount);
    }

    {
        int   bases[MAX_LIGHTS];
        float rects[kMaxShadowTiles * 4]  = { 0 };
        float params[kMaxShadowTiles * 4] = { 0 };
        for (int i = 0; i < MAX_LIGHTS; i++) bases[i] = -1;

        const float inv = 1.0f / (float)s_atlasRes;
        for (int p = 0; p < planCount; p++) {
            bases[plans[p].light] = plans[p].firstTile;
            for (int f = 0; f < plans[p].tileCount; f++) {
                int ti = plans[p].firstTile + f;
                const ShadowTile &t = s_tiles[ti];
                rects[ti * 4 + 0] = (float)((ti % kShadowGrid) * s_tileRes) * inv;
                rects[ti * 4 + 1] = (float)((ti / kShadowGrid) * s_tileRes) * inv;
                rects[ti * 4 + 2] = (float)s_tileRes * inv;
                rects[ti * 4 + 3] = (float)s_tileRes * inv;
                params[ti * 4 + 0] = t.nearP;
                params[ti * 4 + 1] = t.farP;
                params[ti * 4 + 2] = t.ortho ? 1.0f : 0.0f;
                params[ti * 4 + 3] = t.texelWorld;
                if (s_locShadowVP[ti] >= 0) SetShaderValueMatrix(lightShader, s_locShadowVP[ti], t.viewProj);
            }
            s_usedTiles += plans[p].tileCount;
        }
        SetShaderValueV(lightShader, s_locShadowBase,   bases,  SHADER_UNIFORM_INT,  MAX_LIGHTS);
        SetShaderValueV(lightShader, s_locShadowRect,   rects,  SHADER_UNIFORM_VEC4, kMaxShadowTiles);
        SetShaderValueV(lightShader, s_locShadowParams, params, SHADER_UNIFORM_VEC4, kMaxShadowTiles);
    }

    // PASS 02: Escena principal a screenTarget
    const int shadowSlot = 10;
    BeginTextureMode(screenTarget);
        ClearBackground(BLACK);
        if (s_cfg.nearClip > 0.001f && s_cfg.farClip > s_cfg.nearClip) {
            rlSetClipPlanes(s_cfg.nearClip, s_cfg.farClip);
        }
        BeginMode3D(camera);
            if (shadowAtlas.depth.id > 0 && s_locShadowMap >= 0 && lightShader.id > 0) {
                rlEnableShader(lightShader.id);
                rlActiveTextureSlot(shadowSlot);
                rlEnableTexture(shadowAtlas.depth.id);
                rlSetUniform(s_locShadowMap, &shadowSlot, SHADER_UNIFORM_INT, 1);
                rlActiveTextureSlot(0);
            }

            if (s_onRender3D) s_onRender3D(camera);
            DrawKit_Flush3D(lightShader);
        EndMode3D();

        if (shadowAtlas.depth.id > 0) {
            rlActiveTextureSlot(shadowSlot);
            rlDisableTexture();
            rlActiveTextureSlot(0);
        }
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
