#include "PropDevKit.h"
#include "PropKit.h"
#include "DrawKit.h"
#include "LightKit.h"
#include "../../engine/render/LevelLoader.h"
#include <raymath.h>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

static constexpr const char *kDefaultTexturePath = "Textures/a.png";
static constexpr const char *kTexturesFolder     = "Textures";

// Axis constraint for moving props. "Only" = move along that axis; "Fix" = keep that coordinate frozen.
enum class AxisLock { None = 0, OnlyX, OnlyY, OnlyZ, FixX, FixY, FixZ };

// Calcula la posición del panel a la derecha para no encimarse con los FPS / Profiler.
static Rectangle GetPanelRect() {
    const float w = 292.0f;
    const float h = 356.0f;
    return { (float)GetScreenWidth() - w - 16.0f, 16.0f, w, h };
}

struct DevState {
    bool                                 initialized     = false;
    bool                                 enabled         = true;
    PropDevKitConfig                     cfg{};
    uint32_t                             selectedPropId  = 0;
    int                                  shapeIndex      = 1; // 0: Box, 1: Cylinder, 2: Sphere, 3: Capsule
    int                                  texIndex        = 0;
    int                                  colorIndex      = 0;
    bool                                 draggingProp    = false;
    float                                dragDistance    = 5.0f;
    AxisLock                             axisLock        = AxisLock::None;
    Vector3                              dragStartPos    = { 0.0f, 0.0f, 0.0f };
    Vector3                              dragGrabOffset  = { 0.0f, 0.0f, 0.0f };
    bool                                 dragOffsetReady = false;
    char                                 statusMsg[128]  = "Ready";
    float                                statusTimer     = 0.0f;
    std::vector<std::string>             texturePresets;
    std::unordered_map<uint32_t, uint32_t> spotLights; // propId -> LightKit ID (Spot or Directional)
    std::unordered_map<uint32_t, int>      lightModes; // propId -> 0: OFF, 1: SPOT, 2: DIR, 3: POINT
};

static DevState s_dev;

static const PhysBodyKind kCycleShapes[] = {
    PhysBodyKind::Box,
    PhysBodyKind::Cylinder,
    PhysBodyKind::Sphere,
    PhysBodyKind::Capsule
};

static const Color kColorPresets[] = {
    ORANGE,
    GOLD,
    SKYBLUE,
    LIME,
    PINK,
    RAYWHITE
};
static constexpr int kColorPresetCount = sizeof(kColorPresets) / sizeof(kColorPresets[0]);

// Converts a C string to lowercase in a new std::string.
static std::string ToLowerStr(const char *s) {
    if (!s) return {};
    std::string out(s);
    for (char &c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// Returns true if path points to a regular file with a supported image extension.
static bool IsSupportedTextureFile(const char *path) {
    if (!path || !IsPathFile(path)) return false;
    std::string ext = ToLowerStr(GetFileExtension(path));
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
           ext == ".bmp" || ext == ".tga" || ext == ".qoi";
}

// Replaces backslashes with forward slashes in a path string.
static std::string NormalizeSlashPath(const std::string &p) {
    std::string out = p;
    for (char &c : out) {
        if (c == '\\') c = '/';
    }
    return out;
}

// Computes the forward target point for a directional or spotlight attached to a prop.
static Vector3 ComputePropSpotTarget(Vector3 pos, Vector3 rotDeg) {
    Quaternion q = QuaternionFromEuler(rotDeg.x * DEG2RAD, rotDeg.y * DEG2RAD, rotDeg.z * DEG2RAD);
    Vector3 fwd = Vector3RotateByQuaternion({ 0.0f, 0.0f, -1.0f }, q);
    return Vector3Add(pos, Vector3Scale(fwd, 10.0f));
}

// Destroys the LightKit light associated with a prop ID, if any.
static void DestroySpotForProp(uint32_t propId) {
    auto it = s_dev.spotLights.find(propId);
    if (it != s_dev.spotLights.end()) {
        LightKit_Destroy(it->second);
        s_dev.spotLights.erase(it);
    }
}

// Rebinds an existing LightKit handle and mode when a prop is recreated with a new ID.
static void RebindSpotPropId(uint32_t oldId, uint32_t newId) {
    auto it = s_dev.spotLights.find(oldId);
    if (it != s_dev.spotLights.end()) {
        uint32_t lightId = it->second;
        s_dev.spotLights.erase(it);
        s_dev.spotLights[newId] = lightId;
    }
    auto modeIt = s_dev.lightModes.find(oldId);
    if (modeIt != s_dev.lightModes.end()) {
        int mode = modeIt->second;
        s_dev.lightModes.erase(modeIt);
        s_dev.lightModes[newId] = mode;
    }
}

// Destroys all LightKit lights owned by PropDevKit.
static void ClearAllSpotLights() {
    for (const auto &kv : s_dev.spotLights) {
        LightKit_Destroy(kv.second);
    }
    s_dev.spotLights.clear();
    s_dev.lightModes.clear();
}

// Scans the textures folder and populates sorted texture presets starting with default/none.
static void ScanTexturePresets() {
    s_dev.texturePresets.clear();
    s_dev.texturePresets.push_back(""); // "None" option (uses default texture when drawing)

    std::vector<std::string> foundFiles;
    if (DirectoryExists(kTexturesFolder)) {
        FilePathList files = LoadDirectoryFiles(kTexturesFolder);
        for (unsigned int i = 0; i < files.count; ++i) {
            const char *fullPath = files.paths[i];
            if (IsSupportedTextureFile(fullPath)) {
                foundFiles.push_back(NormalizeSlashPath(fullPath));
            }
        }
        UnloadDirectoryFiles(files);
    }

    std::sort(foundFiles.begin(), foundFiles.end());
    foundFiles.erase(std::unique(foundFiles.begin(), foundFiles.end()), foundFiles.end());

    // Place the default texture first if present, followed by the remaining textures
    for (const auto &path : foundFiles) {
        if (path == kDefaultTexturePath) {
            s_dev.texturePresets.push_back(path);
        }
    }
    for (const auto &path : foundFiles) {
        if (path != kDefaultTexturePath) {
            s_dev.texturePresets.push_back(path);
        }
    }

    s_dev.texIndex = 0;
}

// Returns a short display label for the given physics body shape kind.
static const char *GetShapeLabel(PhysBodyKind kind) {
    switch (kind) {
        case PhysBodyKind::Box:      return "BOX";
        case PhysBodyKind::Cylinder: return "CYLINDER";
        case PhysBodyKind::Sphere:   return "SPHERE";
        case PhysBodyKind::Capsule:  return "CAPSULE";
        case PhysBodyKind::Mesh:     return "MESH";
        default:                     return "PROP";
    }
}

// Formats and displays a temporary status message in the dev overlay.
static void SetStatus(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(s_dev.statusMsg, sizeof(s_dev.statusMsg), fmt, args);
    va_end(args);
    s_dev.statusTimer = 3.0f;
}

// Returns 0/1/2 for the X/Y/Z axis a lock refers to, or -1 when unlocked.
static int LockAxisIndex(AxisLock l) {
    switch (l) {
        case AxisLock::OnlyX: case AxisLock::FixX: return 0;
        case AxisLock::OnlyY: case AxisLock::FixY: return 1;
        case AxisLock::OnlyZ: case AxisLock::FixZ: return 2;
        default:                                   return -1;
    }
}

static bool LockIsOnly(AxisLock l) {
    return l == AxisLock::OnlyX || l == AxisLock::OnlyY || l == AxisLock::OnlyZ;
}

static bool LockIsFixed(AxisLock l) {
    return l == AxisLock::FixX || l == AxisLock::FixY || l == AxisLock::FixZ;
}

static Vector3 AxisVector(int axis) {
    if (axis == 0) return { 1.0f, 0.0f, 0.0f };
    if (axis == 1) return { 0.0f, 1.0f, 0.0f };
    return { 0.0f, 0.0f, 1.0f };
}

static const char *GetLockLabel(AxisLock l) {
    switch (l) {
        case AxisLock::OnlyX: return "X only";
        case AxisLock::OnlyY: return "Y only";
        case AxisLock::OnlyZ: return "Z only";
        case AxisLock::FixX:  return "X fixed";
        case AxisLock::FixY:  return "Y fixed";
        case AxisLock::FixZ:  return "Z fixed";
        default:              return "free";
    }
}

// Toggles an axis lock (same key again = unlock) and re-anchors the drag to the selected prop.
static void ToggleAxisLock(int axis, bool fixed) {
    int base = static_cast<int>(fixed ? AxisLock::FixX : AxisLock::OnlyX);
    AxisLock target = static_cast<AxisLock>(base + axis);
    s_dev.axisLock = (s_dev.axisLock == target) ? AxisLock::None : target;
    s_dev.dragOffsetReady = false;

    const PropKitInstance *p = (s_dev.selectedPropId != 0) ? PropKit_GetById(s_dev.selectedPropId) : nullptr;
    if (p && p->active) s_dev.dragStartPos = p->pos;
    SetStatus("Axis lock: %s", GetLockLabel(s_dev.axisLock));
}

// Builds a world ray either forward from the camera or through the cursor position.
static Ray GetScreenOrCenterRay(const Camera &cam) {
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    if (IsCursorHidden()) {
        return Ray{ cam.position, fwd };
    }

    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam.up));
    Vector3 up    = Vector3CrossProduct(right, fwd);

    int w = GetScreenWidth();
    int h = GetScreenHeight();
    float aspect = (h > 0) ? (static_cast<float>(w) / static_cast<float>(h)) : (16.0f / 9.0f);
    float tanHalfV = tanf((cam.fovy * DEG2RAD) * 0.5f);
    float tanHalfH = tanHalfV * aspect;

    Vector2 mp = GetMousePosition();
    float ndcX = (w > 0) ? ((2.0f * mp.x) / static_cast<float>(w) - 1.0f) : 0.0f;
    float ndcY = (h > 0) ? (1.0f - (2.0f * mp.y) / static_cast<float>(h)) : 0.0f;

    Vector3 dir = Vector3Add(
        fwd,
        Vector3Add(
            Vector3Scale(right, ndcX * tanHalfH),
            Vector3Scale(up, ndcY * tanHalfV)
        )
    );
    return Ray{ cam.position, Vector3Normalize(dir) };
}

// Picks the closest active prop hit by the current selection ray, or returns 0.
static uint32_t PickNearestProp(const Camera &cam) {
    Ray ray = GetScreenOrCenterRay(cam);
    uint32_t bestId = 0;
    float bestDist = FLT_MAX;

    size_t count = PropKit_Count();
    for (size_t i = 0; i < count; ++i) {
        const PropKitInstance *p = PropKit_Get(i);
        if (!p || !p->active) continue;

        float r = std::max(0.35f, std::max(p->desc.halfExtents.x, p->desc.halfExtents.y));
        RayCollision hit = GetRayCollisionSphere(ray, p->pos, r);
        if (hit.hit && hit.distance < bestDist) {
            bestDist = hit.distance;
            bestId = p->id;
        }
    }
    return bestId;
}

// Computes where a dragged prop should go for the current mouse ray, honoring the axis lock.
static Vector3 ComputeDragTarget(const Ray &ray, const Vector3 &currentPos) {
    Vector3 freeTarget = Vector3Add(ray.position, Vector3Scale(ray.direction, s_dev.dragDistance));
    AxisLock lock = s_dev.axisLock;
    if (lock == AxisLock::None) return freeTarget;

    const Vector3 anchor = s_dev.dragStartPos;
    const Vector3 axis   = AxisVector(LockAxisIndex(lock));
    Vector3 result = currentPos;

    if (LockIsOnly(lock)) {
        Vector3 w0 = Vector3Subtract(anchor, ray.position);
        float b = Vector3DotProduct(axis, ray.direction);
        float d = Vector3DotProduct(axis, w0);
        float e = Vector3DotProduct(ray.direction, w0);
        float denom = 1.0f - b * b;
        if (denom < 1e-3f) return currentPos;
        float t = std::clamp((b * e - d) / denom, -200.0f, 200.0f);
        result = Vector3Add(anchor, Vector3Scale(axis, t));
    } else {
        float denom = Vector3DotProduct(ray.direction, axis);
        if (std::fabs(denom) < 1e-3f) return currentPos;
        float t = Vector3DotProduct(Vector3Subtract(anchor, ray.position), axis) / denom;
        if (t < 0.1f || t > 200.0f) return currentPos;
        result = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
    }

    if (!s_dev.dragOffsetReady) {
        s_dev.dragGrabOffset = Vector3Subtract(result, anchor);
        s_dev.dragOffsetReady = true;
    }
    return Vector3Subtract(result, s_dev.dragGrabOffset);
}

// Moves the selected prop along camera-relative directions using arrow or numpad keys.
static void MoveSelectedWithCamera(float dt, const Camera &cam) {
    if (s_dev.selectedPropId == 0) return;
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return;

    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam.up));
    Vector3 move{ 0.0f, 0.0f, 0.0f };

    float speed = (IsKeyDown(KEY_LEFT_SHIFT) ? 10.0f : 4.0f) * dt;
    if (IsKeyDown(KEY_KP_6) || IsKeyDown(KEY_RIGHT)) move = Vector3Add(move, Vector3Scale(right, speed));
    if (IsKeyDown(KEY_KP_4) || IsKeyDown(KEY_LEFT))  move = Vector3Subtract(move, Vector3Scale(right, speed));
    if (IsKeyDown(KEY_KP_8) || IsKeyDown(KEY_UP))    move = Vector3Add(move, Vector3Scale(fwd, speed));
    if (IsKeyDown(KEY_KP_2) || IsKeyDown(KEY_DOWN))  move = Vector3Subtract(move, Vector3Scale(fwd, speed));
    if (IsKeyDown(KEY_KP_9)) move.y += speed;
    if (IsKeyDown(KEY_KP_3)) move.y -= speed;

    AxisLock lock = s_dev.axisLock;
    if (lock == AxisLock::OnlyY) {
        float vertical = 0.0f;
        if (IsKeyDown(KEY_UP)   || IsKeyDown(KEY_KP_8) || IsKeyDown(KEY_KP_9)) vertical += speed;
        if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_KP_2) || IsKeyDown(KEY_KP_3)) vertical -= speed;
        move = { 0.0f, vertical, 0.0f };
    } else if (LockIsOnly(lock)) {
        Vector3 a = AxisVector(LockAxisIndex(lock));
        move = Vector3Scale(a, Vector3DotProduct(move, a));
    } else if (LockIsFixed(lock)) {
        Vector3 a = AxisVector(LockAxisIndex(lock));
        move = Vector3Subtract(move, Vector3Scale(a, Vector3DotProduct(move, a)));
    }

    if (Vector3LengthSqr(move) > 1e-8f) {
        Vector3 nextPos = Vector3Add(p->pos, move);
        PropKit_SetTransform(p->id, nextPos, p->rotDeg);
        if (p->bodyId != 0) {
            PhysicsKit_SetLinearVelocity(p->bodyId, { 0.0f, 0.0f, 0.0f });
        }
    }
}

// Draws an immediate-mode UI button and returns true on left-click press inside it.
static bool DrawButton(Rectangle rect, const char *label, Color bg, Color fg) {
    Vector2 mp = GetMousePosition();
    bool hover = CheckCollisionPointRec(mp, rect);
    bool clicked = hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

    DrawRectangleRec(rect, hover ? ColorBrightness(bg, 0.18f) : bg);
    DrawRectangleLinesEx(rect, 1.5f, hover ? WHITE : LIGHTGRAY);
    DrawText(label, (int)rect.x + 8, (int)rect.y + 6, 15, fg);
    return clicked;
}

// Converts a PropKitInstance into a serializable LevelEntity for level saving.
static LevelEntity BuildEntityFromProp(const PropKitInstance &p) {
    LevelEntity ent{};
    switch (p.desc.kind) {
        case PhysBodyKind::Sphere:   ent.type = "sphere";   break;
        case PhysBodyKind::Capsule:  ent.type = "capsule";  break;
        case PhysBodyKind::Cylinder: ent.type = "cylinder"; break;
        case PhysBodyKind::Mesh:     ent.type = "mesh";     break;
        case PhysBodyKind::Box:
        default:                     ent.type = "box";      break;
    }

    ent.position = p.pos;
    ent.rotation = p.rotDeg;
    ent.size = {
        std::max(0.1f, p.desc.halfExtents.x * 2.0f),
        std::max(0.1f, p.desc.halfExtents.y * 2.0f),
        std::max(0.1f, p.desc.halfExtents.z * 2.0f)
    };
    ent.color = p.desc.color;
    int mode = s_dev.lightModes[p.id];
    if (mode == 1) {
        ent.surfaceTag = "prop_spot";
    } else if (mode == 2) {
        ent.surfaceTag = "prop_dir";
    } else if (mode == 3 || (p.desc.emitsLight && p.desc.lightEnabled)) {
        ent.surfaceTag = "prop_light";
    } else {
        ent.surfaceTag = "prop";
    }
    ent.mass = (p.desc.motion == PhysMotionType::Dynamic) ? 10.0f : 0.0f;
    ent.isSensor = p.desc.isSensor;
    ent.modelPath = p.desc.modelPath ? p.desc.modelPath : "";
    ent.texturePath = (p.desc.textureFile && p.desc.textureFile[0] != '\0')
                        ? p.desc.textureFile
                        : kDefaultTexturePath;
    ent.hitboxSize = ent.size;
    ent.hitboxRadius = std::max({ ent.size.x, ent.size.y, ent.size.z }) * 0.5f;
    return ent;
}

} // namespace

// Initializes PropDevKit state, texture presets, and PropKit.
void PropDevKit_Init(const PropDevKitConfig &cfg) {
    s_dev.cfg = cfg;
    s_dev.enabled = cfg.enabled;
    s_dev.selectedPropId = 0;
    s_dev.draggingProp = false;
    s_dev.spotLights.clear();
    s_dev.lightModes.clear();
    s_dev.initialized = true;
    ScanTexturePresets();
    PropKit_Init();
    SetStatus("PropDevKit active (%zu tex)", s_dev.texturePresets.size() > 0 ? s_dev.texturePresets.size() - 1 : 0);
}

// Clears active props, cached presets, and shuts down PropDevKit.
void PropDevKit_Shutdown() {
    ClearAllSpotLights();
    s_dev.draggingProp = false;
    s_dev.selectedPropId = 0;
    s_dev.texturePresets.clear();
    PropKit_Clear();
    s_dev.initialized = false;
}

// Enables or disables PropDevKit updates and rendering.
void PropDevKit_SetEnabled(bool enabled) {
    s_dev.enabled = enabled;
    if (!enabled) {
        s_dev.draggingProp = false;
    }
}

// Returns true if PropDevKit is initialized and enabled.
bool PropDevKit_IsEnabled() {
    return s_dev.initialized && s_dev.enabled;
}

// Returns the currently selected prop ID, or 0 if none is selected.
uint32_t PropDevKit_GetSelectedPropId() {
    return s_dev.selectedPropId;
}

// Sets the currently selected prop ID.
void PropDevKit_SelectProp(uint32_t propId) {
    s_dev.selectedPropId = propId;
}

// Spawns a prop of the given shape at pos with optional light emission and selects it.
uint32_t PropDevKit_SpawnShape(PhysBodyKind kind, Vector3 pos, bool emitsLight, bool pinned) {
    PropKitDesc desc{};
    desc.name         = GetShapeLabel(kind);
    desc.kind         = kind;
    desc.motion       = pinned ? PhysMotionType::Static : PhysMotionType::Dynamic;
    desc.pos          = pos;
    desc.halfExtents  = { 0.5f, 0.6f, 0.5f };
    if (emitsLight) desc.halfExtents = { 0.25f, 0.25f, 0.25f };
    desc.color        = emitsLight ? GOLD : s_dev.cfg.defaultColor;
    desc.textureFile  = FileExists(kDefaultTexturePath) ? kDefaultTexturePath : nullptr;
    desc.interactable = true;
    desc.emitsLight   = emitsLight;
    desc.lightEnabled = emitsLight;
    desc.lightColor   = s_dev.cfg.lightColor;
    desc.lightOffset  = s_dev.cfg.lightOffset;

    uint32_t id = PropKit_Spawn(desc);
    if (id != 0) {
        s_dev.selectedPropId = id;
        s_dev.lightModes[id] = emitsLight ? 3 : 0;
        SetStatus("Spawn %s (#%u)%s%s", desc.name, id, emitsLight ? " [LIGHT]" : "", pinned ? " [PINNED]" : "");
    }
    return id;
}

// Toggles the selected prop between static (pinned in place) and dynamic, keeping rotation and light.
bool PropDevKit_TogglePinSelected() {
    if (s_dev.selectedPropId == 0) {
        SetStatus("Select a prop first");
        return false;
    }
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return false;

    uint32_t oldId = p->id;
    PropKitDesc nextDesc = p->desc;
    bool pin = (nextDesc.motion != PhysMotionType::Static);
    nextDesc.motion = pin ? PhysMotionType::Static : PhysMotionType::Dynamic;
    nextDesc.pos = p->pos;
    Vector3 keepRot = p->rotDeg;
    bool keepLight = PropKit_IsLightEnabled(oldId);

    PropKit_Destroy(oldId);
    uint32_t newId = PropKit_Spawn(nextDesc);
    if (newId != 0) {
        RebindSpotPropId(oldId, newId);
        s_dev.selectedPropId = newId;
        PropKit_SetTransform(newId, nextDesc.pos, keepRot);
        PropKit_SetLightEnabled(newId, keepLight);
        LightKit_SyncAll();
        SetStatus("Prop #%u %s", newId, pin ? "PINNED (static)" : "released (dynamic)");
        return true;
    }
    DestroySpotForProp(oldId);
    s_dev.lightModes.erase(oldId);
    return false;
}

// Toggles the point light state on the currently selected prop and syncs lights.
bool PropDevKit_ToggleSelectedLight() {
    if (s_dev.selectedPropId == 0) {
        SetStatus("Select a prop first");
        return false;
    }
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return false;

    bool nextState = !PropKit_IsLightEnabled(p->id);
    if (nextState) {
        DestroySpotForProp(p->id);
    }
    PropKit_SetLightEnabled(p->id, nextState);
    s_dev.lightModes[p->id] = nextState ? 3 : 0;
    LightKit_SyncAll();
    SetStatus("Prop #%u light: %s", p->id, nextState ? "POINT ON" : "OFF");
    return nextState;
}

// Cycles the selected prop's light mode with K: SPOT -> DIR -> POINT -> OFF.
bool PropDevKit_ToggleSelectedSpot() {
    if (s_dev.selectedPropId == 0) {
        SetStatus("Select a prop first");
        return false;
    }
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return false;

    int nextMode = (s_dev.lightModes[p->id] + 1) % 4;
    s_dev.lightModes[p->id] = nextMode;

    DestroySpotForProp(p->id);
    if (PropKit_IsLightEnabled(p->id)) {
        PropKit_SetLightEnabled(p->id, false);
    }

    if (nextMode == 1 || nextMode == 2) {
        LightKitDesc desc{};
        desc.type     = (nextMode == 1) ? LightKitType::Spot : LightKitType::Directional;
        desc.position = Vector3Add(p->pos, s_dev.cfg.lightOffset);
        desc.target   = ComputePropSpotTarget(desc.position, p->rotDeg);
        desc.color    = s_dev.cfg.lightColor;
        desc.enabled  = true;

        uint32_t lid = LightKit_Create(desc);
        if (lid != 0) {
            s_dev.spotLights[p->id] = lid;
            LightKit_SyncAll();
            SetStatus("Prop #%u: %s (Q/E aim)", p->id, (nextMode == 1) ? "SPOT" : "DIR");
            return true;
        }
        s_dev.lightModes[p->id] = 0;
        SetStatus("No free light slots");
        return false;
    }

    if (nextMode == 3) {
        PropKit_SetLightEnabled(p->id, true);
        LightKit_SyncAll();
        SetStatus("Prop #%u: POINT", p->id);
        return true;
    }

    LightKit_SyncAll();
    SetStatus("Prop #%u: LIGHT OFF", p->id);
    return false;
}

// Scales the selected prop's half-extents by factor while preserving transform and light state.
bool PropDevKit_ScaleSelected(float factor) {
    if (s_dev.selectedPropId == 0) {
        SetStatus("Select a prop first");
        return false;
    }
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return false;

    uint32_t oldId = p->id;
    PropKitDesc nextDesc = p->desc;
    nextDesc.halfExtents.x = std::clamp(nextDesc.halfExtents.x * factor, 0.15f, 6.0f);
    nextDesc.halfExtents.y = std::clamp(nextDesc.halfExtents.y * factor, 0.15f, 6.0f);
    nextDesc.halfExtents.z = std::clamp(nextDesc.halfExtents.z * factor, 0.15f, 6.0f);
    nextDesc.pos = p->pos;

    Vector3 keepRot = p->rotDeg;
    bool keepLight = PropKit_IsLightEnabled(oldId);

    PropKit_Destroy(oldId);
    uint32_t newId = PropKit_Spawn(nextDesc);
    if (newId != 0) {
        RebindSpotPropId(oldId, newId);
        s_dev.selectedPropId = newId;
        PropKit_SetTransform(newId, nextDesc.pos, keepRot);
        PropKit_SetLightEnabled(newId, keepLight);
        LightKit_SyncAll();
        SetStatus("Size #%u: %.1fx%.1fx%.1f",
                  newId,
                  nextDesc.halfExtents.x * 2.0f,
                  nextDesc.halfExtents.y * 2.0f,
                  nextDesc.halfExtents.z * 2.0f);
        return true;
    }
    DestroySpotForProp(oldId);
    s_dev.lightModes.erase(oldId);
    return false;
}

// Adds deltaDeg (in degrees) to the selected prop's rotation.
bool PropDevKit_RotateSelected(Vector3 deltaDeg) {
    if (s_dev.selectedPropId == 0) {
        SetStatus("Select a prop first");
        return false;
    }
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return false;

    Vector3 nextRot = Vector3Add(p->rotDeg, deltaDeg);
    PropKit_SetTransform(p->id, p->pos, nextRot);
    SetStatus("Rot #%u: (%.0f, %.0f, %.0f)", p->id, nextRot.x, nextRot.y, nextRot.z);
    return true;
}

// Cycles the selected prop to the next scanned texture preset.
bool PropDevKit_CycleSelectedTexture() {
    if (s_dev.selectedPropId == 0) {
        SetStatus("Select a prop first");
        return false;
    }
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return false;

    if (s_dev.texturePresets.empty()) {
        ScanTexturePresets();
    }
    if (s_dev.texturePresets.empty()) return false;

    s_dev.texIndex = (s_dev.texIndex + 1) % static_cast<int>(s_dev.texturePresets.size());
    const std::string &texStr = s_dev.texturePresets[s_dev.texIndex];

    uint32_t oldId = p->id;
    PropKitDesc nextDesc = p->desc;
    nextDesc.textureFile = !texStr.empty() ? texStr.c_str() : kDefaultTexturePath;
    nextDesc.pos = p->pos;
    Vector3 keepRot = p->rotDeg;
    bool keepLight = PropKit_IsLightEnabled(oldId);

    PropKit_Destroy(oldId);
    uint32_t newId = PropKit_Spawn(nextDesc);
    if (newId != 0) {
        RebindSpotPropId(oldId, newId);
        s_dev.selectedPropId = newId;
        PropKit_SetTransform(newId, nextDesc.pos, keepRot);
        PropKit_SetLightEnabled(newId, keepLight);
        LightKit_SyncAll();
        SetStatus("Tex #%u: %s", newId, !texStr.empty() ? texStr.c_str() : "default (a.png)");
        return true;
    }
    DestroySpotForProp(oldId);
    s_dev.lightModes.erase(oldId);
    return false;
}

// Cycles the selected prop to the next preset tint color.
bool PropDevKit_CycleSelectedColor() {
    if (s_dev.selectedPropId == 0) {
        SetStatus("Select a prop first");
        return false;
    }
    const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
    if (!p || !p->active) return false;

    s_dev.colorIndex = (s_dev.colorIndex + 1) % kColorPresetCount;
    Color nextCol = kColorPresets[s_dev.colorIndex];

    uint32_t oldId = p->id;
    PropKitDesc nextDesc = p->desc;
    nextDesc.color = nextCol;
    nextDesc.pos = p->pos;
    Vector3 keepRot = p->rotDeg;
    bool keepLight = PropKit_IsLightEnabled(oldId);

    PropKit_Destroy(oldId);
    uint32_t newId = PropKit_Spawn(nextDesc);
    if (newId != 0) {
        RebindSpotPropId(oldId, newId);
        s_dev.selectedPropId = newId;
        PropKit_SetTransform(newId, nextDesc.pos, keepRot);
        PropKit_SetLightEnabled(newId, keepLight);
        LightKit_SyncAll();
        SetStatus("Color #%u updated", newId);
        return true;
    }
    DestroySpotForProp(oldId);
    s_dev.lightModes.erase(oldId);
    return false;
}

// Appends active props to loader.dynamicObjects, saves the level file, and clears placed props.
bool PropDevKit_SaveToLevel(LevelLoader &loader, const char *overridePath) {
    const char *path = overridePath ? overridePath : s_dev.cfg.savePath;
    if (!path || path[0] == '\0') {
        SetStatus("No level path to save");
        return false;
    }

    size_t count = PropKit_Count();
    for (size_t i = 0; i < count; ++i) {
        const PropKitInstance *p = PropKit_Get(i);
        if (!p || !p->active) continue;
        loader.dynamicObjects.push_back(BuildEntityFromProp(*p));
    }

    bool ok = loader.Save(path);
    if (ok) {
        ClearAllSpotLights();
        PropKit_Clear();
        s_dev.selectedPropId = 0;
        s_dev.draggingProp = false;
        SetStatus("Saved to %s", path);
    } else {
        SetStatus("Failed to save %s", path);
    }
    return ok;
}

// Handles editor hotkeys, prop picking/dragging, keyboard movement, and PropKit stepping.
void PropDevKit_Update(float dt, const Camera &cam) {
    if (!PropDevKit_IsEnabled()) return;

    if (s_dev.statusTimer > 0.0f) {
        s_dev.statusTimer = std::max(0.0f, s_dev.statusTimer - dt);
    }

    if (IsKeyPressed(KEY_TAB)) {
        s_dev.shapeIndex = (s_dev.shapeIndex + 1) % 4;
        SetStatus("Shape: %s", GetShapeLabel(kCycleShapes[s_dev.shapeIndex]));
    }

    const bool shiftDown = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

    if (IsKeyPressed(KEY_G)) {
        Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
        Vector3 spawnPos = Vector3Add(cam.position, Vector3Scale(fwd, 3.5f));
        spawnPos.y = std::max(1.0f, spawnPos.y);
        if (shiftDown) {
            PropDevKit_SpawnShape(PhysBodyKind::Sphere, spawnPos, true, true);
        } else {
            PropDevKit_SpawnShape(kCycleShapes[s_dev.shapeIndex], spawnPos, false);
        }
    }

    if (IsKeyPressed(KEY_P)) {
        PropDevKit_TogglePinSelected();
    }

    if (IsKeyPressed(KEY_X)) ToggleAxisLock(0, shiftDown);
    if (IsKeyPressed(KEY_Y)) ToggleAxisLock(1, shiftDown);
    if (IsKeyPressed(KEY_Z)) ToggleAxisLock(2, shiftDown);

    if (IsKeyPressed(KEY_L)) {
        PropDevKit_ToggleSelectedLight();
    }

    if (IsKeyPressed(KEY_K)) {
        PropDevKit_ToggleSelectedSpot();
    }

    if (IsKeyPressed(KEY_T)) {
        PropDevKit_CycleSelectedTexture();
    }

    if (IsKeyPressed(KEY_C)) {
        PropDevKit_CycleSelectedColor();
    }

    if (IsKeyPressed(KEY_RIGHT_BRACKET)) {
        PropDevKit_ScaleSelected(1.2f);
    }
    if (IsKeyPressed(KEY_LEFT_BRACKET)) {
        PropDevKit_ScaleSelected(0.8f);
    }

    float wheel = GetMouseWheelMove();
    if (std::fabs(wheel) > 0.01f && s_dev.selectedPropId != 0) {
        PropDevKit_ScaleSelected(wheel > 0.0f ? 1.15f : 0.85f);
    }

    if (IsKeyDown(KEY_Q)) {
        PropDevKit_RotateSelected({ 0.0f, -90.0f * dt, 0.0f });
    }
    if (IsKeyDown(KEY_E)) {
        PropDevKit_RotateSelected({ 0.0f,  90.0f * dt, 0.0f });
    }
    if (IsKeyPressed(KEY_R) && s_dev.selectedPropId != 0) {
        const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
        if (p && p->active) {
            PropKit_SetTransform(p->id, p->pos, { 0.0f, 0.0f, 0.0f });
            SetStatus("Rotation #%u reset", p->id);
        }
    }

    if ((IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) && s_dev.selectedPropId != 0) {
        uint32_t delId = s_dev.selectedPropId;
        DestroySpotForProp(delId);
        s_dev.lightModes.erase(delId);
        PropKit_Destroy(delId);
        s_dev.selectedPropId = 0;
        s_dev.draggingProp = false;
        SetStatus("Deleted prop #%u", delId);
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 mp = GetMousePosition();
        if (!CheckCollisionPointRec(mp, GetPanelRect())) {
            uint32_t picked = PickNearestProp(cam);
            s_dev.selectedPropId = picked;
            if (picked != 0) {
                const PropKitInstance *p = PropKit_GetById(picked);
                if (p) {
                    s_dev.dragDistance = Vector3Distance(cam.position, p->pos);
                    s_dev.dragStartPos = p->pos;
                    s_dev.dragOffsetReady = false;
                    s_dev.draggingProp = true;
                    SetStatus("Selected prop #%u (%s)", p->id, GetShapeLabel(p->desc.kind));
                }
            }
        }
    }

    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        s_dev.draggingProp = false;
    }

    if (s_dev.draggingProp && s_dev.selectedPropId != 0) {
        const PropKitInstance *p = PropKit_GetById(s_dev.selectedPropId);
        if (p && p->active) {
            Ray ray = GetScreenOrCenterRay(cam);
            Vector3 targetPos = ComputeDragTarget(ray, p->pos);
            PropKit_SetTransform(p->id, targetPos, p->rotDeg);
            if (p->bodyId != 0) {
                PhysicsKit_SetLinearVelocity(p->bodyId, { 0.0f, 0.0f, 0.0f });
            }
        }
    }

    MoveSelectedWithCamera(dt, cam);

    // Sync active spot/directional lights with their prop transforms
    bool spotMoved = false;
    for (const auto &kv : s_dev.spotLights) {
        const PropKitInstance *p = PropKit_GetById(kv.first);
        if (!p || !p->active) continue;
        Vector3 lPos = Vector3Add(p->pos, s_dev.cfg.lightOffset);
        LightKit_SetPosition(kv.second, lPos);
        LightKit_SetTarget(kv.second, ComputePropSpotTarget(lPos, p->rotDeg));
        spotMoved = true;
    }
    if (spotMoved) {
        LightKit_SyncAll();
    }

    PropKit_Update(dt);
}

// Draws 3D props with selection highlight and debug outlines.
void PropDevKit_Draw3D() {
    if (!PropDevKit_IsEnabled()) return;
    PropKit_Draw(0, s_dev.selectedPropId, true);
}

// Draws the 2D Prop Dev Kit control panel, buttons, selection readout, and status text.
void PropDevKit_Draw2D() {
    if (!PropDevKit_IsEnabled()) return;

    const Rectangle panel = GetPanelRect();
    const float px = panel.x;
    const float py = panel.y;

    DrawRectangleRec(panel, Color{ 15, 18, 24, 215 });
    DrawRectangleLinesEx(panel, 1.5f, SKYBLUE);

    PhysBodyKind curKind = kCycleShapes[s_dev.shapeIndex];
    DrawText("PROP DEV KIT", (int)px + 10, (int)py + 6, 18, YELLOW);
    DrawText(TextFormat("Shape [TAB]: %s", GetShapeLabel(curKind)), (int)px + 10, (int)py + 28, 14, RAYWHITE);

    const PropKitInstance *sel = (s_dev.selectedPropId != 0) ? PropKit_GetById(s_dev.selectedPropId) : nullptr;
    if (sel) {
        int mode = s_dev.lightModes[sel->id];
        bool pinned = (sel->desc.motion == PhysMotionType::Static);
        const char *lStr = (mode == 1) ? "SPOT"
                         : (mode == 2) ? "DIR"
                         : (mode == 3 || PropKit_IsLightEnabled(sel->id)) ? "POINT"
                         : "OFF";
        DrawText(TextFormat("Sel: #%u | K: %s | %s", sel->id, lStr, pinned ? "PINNED" : "free"),
                 (int)px + 10, (int)py + 46, 14, (mode != 0 || PropKit_IsLightEnabled(sel->id)) ? GOLD : LIGHTGRAY);
    } else {
        DrawText("Sel: none (click prop)", (int)px + 10, (int)py + 46, 14, LIGHTGRAY);
    }

    if (DrawButton({ px + 10.0f, py + 68.0f, 272.0f, 28.0f }, "+ Spawn Shape [G]", DARKGREEN, WHITE)) {
        PropDevKit_SpawnShape(curKind, s_dev.cfg.spawnOffset, false);
    }

    if (DrawButton({ px + 10.0f, py + 100.0f, 132.0f, 28.0f }, "Point [L]", DARKBLUE, WHITE)) {
        PropDevKit_ToggleSelectedLight();
    }
    if (DrawButton({ px + 150.0f, py + 100.0f, 132.0f, 28.0f }, "Mode [K]", Color{ 120, 80, 10, 255 }, WHITE)) {
        PropDevKit_ToggleSelectedSpot();
    }

    if (DrawButton({ px + 10.0f, py + 132.0f, 132.0f, 28.0f }, "Size - [ [ ]", DARKGRAY, WHITE)) {
        PropDevKit_ScaleSelected(0.8f);
    }
    if (DrawButton({ px + 150.0f, py + 132.0f, 132.0f, 28.0f }, "Size + [ ] ]", DARKGRAY, WHITE)) {
        PropDevKit_ScaleSelected(1.2f);
    }

    if (DrawButton({ px + 10.0f, py + 164.0f, 132.0f, 28.0f }, "Tex [T]", DARKPURPLE, WHITE)) {
        PropDevKit_CycleSelectedTexture();
    }
    if (DrawButton({ px + 150.0f, py + 164.0f, 132.0f, 28.0f }, "Color [C]", DARKBROWN, WHITE)) {
        PropDevKit_CycleSelectedColor();
    }

    DrawText(s_dev.statusMsg, (int)px + 10, (int)py + 232, 13, s_dev.statusTimer > 0.0f ? GREEN : LIGHTGRAY);
    DrawText("Q/E rot | R reset | Wheel/[] size", (int)px + 10, (int)py + 250, 12, GRAY);
    DrawText("Drag left click / Arrows move", (int)px + 10, (int)py + 266, 12, GRAY);

    bool locked = (s_dev.axisLock != AxisLock::None);
    DrawText(TextFormat("Lock [X/Y/Z, Shift=fix]: %s", GetLockLabel(s_dev.axisLock)), (int)px + 10, (int)py + 286, 13, locked ? ORANGE : GRAY);
    DrawText("Shift+G lamp | K spot/dir/pt | P pin", (int)px + 10, (int)py + 304, 12, GRAY);
    DrawText("Same axis key again = unlock", (int)px + 10, (int)py + 320, 12, GRAY);
}
