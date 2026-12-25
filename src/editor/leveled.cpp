// leveled: editor de niveles 2D (vista desde arriba) con vista 3D. Solo raylib.
// Compilar: g++ -std=c++17 leveled.cpp -o leveled -lraylib -lGL -lm -lpthread -ldl
// Usar:     ./leveled              (elige el nivel dentro)
//           ./leveled Levels/x.txt
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#if __has_include("ObjGuard.h")
#include "ObjGuard.h"      // evita que un .obj con n-gons tumbe el editor
#define HAS_OBJGUARD
#endif
#include <sstream>
#include <string>
#include <vector>

// Campos: type|x|y|z|sx|sy|sz|color|tag|mass|sensor|model|rx,ry,rz|texture|name
// Se guardan como texto: lo que el editor no toca queda igual.
using Obj = std::vector<std::string>;

static std::vector<Obj> objs;
static std::vector<std::string> extras;              // @luces, @gravity, comentarios
static std::vector<std::vector<Obj>> history;
static int sel = -1;
static bool dirty = false;

static const char *TYPES[] = {"box", "sphere", "capsule", "cylinder", "mesh", "sensor"};
static const char *PAL[] = {"#000000", "#1D2B53", "#7E2553", "#008751", "#AB5236", "#5F574F", "#C2C3C7", "#FFF1E8",
                            "#FF004D", "#FFA300", "#FFEC27", "#00E436", "#29ADFF", "#83769C", "#FF77A8", "#FFCCAA"};

static std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static float num(const Obj &o, int i) { return std::strtof(o[i].c_str(), nullptr); }
static void setNum(Obj &o, int i, float v) { o[i] = TextFormat("%g", v); }
static float snap(float v) { return roundf(v * 2) / 2; }
static float yawOf(const Obj &o) {
    float x = 0, y = 0;
    std::sscanf(o[12].c_str(), "%f , %f", &x, &y);
    return y;
}
static void setYaw(Obj &o, float yaw) {
    float x = 0, y = 0, z = 0;
    std::sscanf(o[12].c_str(), "%f , %f , %f", &x, &y, &z);
    o[12] = TextFormat("%g,%g,%g", x, yaw, z);
}
static Color colorOf(const Obj &o) {
    unsigned v = 0x8DA2B5;
    if (o[7].size() >= 7) std::sscanf(o[7].c_str() + 1, "%6x", &v);
    return GetColor((v << 8) | 0xFF);
}
static void push() {                                 // llamar ANTES de cambiar algo
    history.push_back(objs);
    if (history.size() > 100) history.erase(history.begin());
    dirty = true;
}

static void load(const char *path) {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::string t = trim(line);
        if (t.empty()) continue;
        Obj o;
        std::stringstream ss(t);
        for (std::string f; std::getline(ss, f, '|');) o.push_back(trim(f));
        if (t[0] == '#' || t[0] == '@' || o.size() < 8) { extras.push_back(t); continue; }
        const char *def[] = {"box", "0", "0", "0", "1", "1", "1", "#8DA2B5", "default", "0", "0", "", "0,0,0", "-", ""};
        while (o.size() < 15) o.push_back(def[o.size()]);
        objs.push_back(o);
    }
}

static bool save(const std::string &path) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp);
        for (auto &e : extras) out << e << "\n";
        for (auto &o : objs) {
            for (size_t i = 0; i < o.size(); i++) out << (i ? "|" : "") << o[i];
            out << "\n";
        }
        out.flush();
        if (!out) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

// Devuelve el objeto mas pequeno bajo el punto, para que el piso no tape lo demas.
static int pick(Vector2 w) {
    int best = -1;
    float area = 1e30f;
    for (int i = 0; i < (int)objs.size(); i++) {
        const Obj &o = objs[i];
        float a = yawOf(o) * DEG2RAD, dx = w.x - num(o, 1), dz = w.y - num(o, 3);
        float lx = dx * cosf(a) - dz * sinf(a), lz = dx * sinf(a) + dz * cosf(a);
        float sx = num(o, 4), sz = num(o, 6);
        if (fabsf(lx) <= sx / 2 && fabsf(lz) <= sz / 2 && sx * sz < area) { best = i; area = sx * sz; }
    }
    return best;
}

static bool key(int k) { return IsKeyPressed(k) || IsKeyPressedRepeat(k); }
#include "browse.h"
#include "view3d.h"

#include "pico.h"

int main(int argc, char **argv) {
    std::string path = argc > 1 ? argv[1] : "";
    bool menu = path.empty();
    if (!menu) load(path.c_str());
    double warn = -10;

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1200, 700, "leveled");
    SetExitKey(0);
#ifdef HAS_OBJGUARD
    ObjGuard::Install();
#endif
    SetTargetFPS(60);

    Camera2D cam2 = {{0, 0}, {0, 0}, 0, 20};
    float orbit = 0.8f, pitch = 0.7f, dist = 30;
    int type = 0;
    bool dragging = false, moved = false, askQuit = false, quit = false;
    Vector2 grab = {0, 0};
    RenderTexture2D view = {0};

    int tab = 0, field = -1;                     // field: propiedad que se esta escribiendo
    const float panel = 220;
    listScripts();
    openScript(0);

    while (!quit) {
        if (WindowShouldClose()) {
            if ((!dirty && !codeDirty) || askQuit) quit = true;
            askQuit = true;
        }
        if (menu) {
            std::string p = browse("ABRIR NIVEL", ".txt", "Levels");
            menu = false;
            if (!p.empty()) {
                path = p;
                objs.clear();
                extras.clear();
                history.clear();
                sel = field = -1;
                dirty = askQuit = dragging = false;
                cam2.target = {0, 0};
                load(path.c_str());
            } else if (path.empty()) break;
            continue;
        }
        int click = wantTab;
        wantTab = -1;
        bool openKey = tab != 1 && (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_O);
        if (openKey) {
            if (dirty) warn = GetTime(); else menu = true;
        }
        if (IsKeyPressed(KEY_F1) || click == 0) tab = 0;
        if (IsKeyPressed(KEY_F2) || click == 1) { tab = 1; field = -1; }
        if (IsKeyPressed(KEY_F3) || click == 2) { tab = 2; field = -1; }
        if (IsKeyPressed(KEY_F4) || click == 3) { tab = 3; field = -1; }
        if (IsKeyPressed(KEY_F5) || click == 4) {
            if (dirty && save(path)) dirty = false;
            run();
            tab = 2;
        }
        if (tab == 1) { codeTab(); continue; }
        if (tab == 2) { logTab(); continue; }
        if (tab == 3) { view3DTab(path); continue; }
        if (IsKeyPressed(KEY_ESCAPE) && !dirty && field < 0) {
            menu = true;
        }
        int half = GetScreenWidth() / 2, h = GetScreenHeight();
        if (view.texture.width != GetScreenWidth() - half || view.texture.height != h) {
            if (view.id) UnloadRenderTexture(view);
            view = LoadRenderTexture(GetScreenWidth() - half, h);
        }
        cam2.offset = {(half + panel) / 2.0f, h / 2.0f};
        Vector2 m = GetMousePosition(), w = GetScreenToWorld2D(m, cam2), d = GetMouseDelta();
        bool left = m.x < half;
        bool onPanel = m.x < panel || overTabs(m);
        bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        float wheel = GetMouseWheelMove();

        // Lista de objetos (arriba) y propiedades (abajo)
        const int idx[] = {14, 0, 7, 9, 13, 11, 8};
        const char *label[] = {"nombre", "tipo", "color", "masa", "textura", "modelo", "tag"};
        int listRows = std::max(1, (h - 330) / 18), first = std::max(0, sel - listRows + 1);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            field = -1;
            if (onPanel) {
                int row = (int)(m.y - 66) / 18, prop = (int)(m.y - (h - 230)) / 22;
                if (m.y >= 66 && row < listRows && first + row < (int)objs.size()) sel = first + row;
                else if (sel >= 0 && m.y >= h - 230 && (prop == 4 || prop == 5)) {
                    std::string p = prop == 4 ? browse("TEXTURA", ".png;.jpg", "Textures")
                                              : browse("MODELO", ".obj;.glb;.gltf", "Models");
                    if (!p.empty()) { push(); objs[sel][idx[prop]] = p; }
                }
                else if (sel >= 0 && m.y >= h - 230 && prop < 7) { field = prop; push(); }
            }
        }
        bool typing = field >= 0 && sel >= 0;
        if (typing) {
            std::string &v = objs[sel][idx[field]];
            for (int c; (c = GetCharPressed());) {
                int len = 0;
                const char *u = CodepointToUTF8(c, &len);
                if (c != '|') v.append(u, len);
            }
            if (key(KEY_BACKSPACE) && !v.empty()) {
                do {
                    bool lead = (v.back() & 0xC0) != 0x80;
                    v.pop_back();
                    if (lead) break;
                } while (!v.empty());
            }
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE)) field = -1;
        }

        if (onPanel) {
        } else if (left) {
            cam2.zoom = Clamp(cam2.zoom + wheel * cam2.zoom * 0.1f, 2, 200);
            if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
                cam2.target = Vector2Subtract(cam2.target, Vector2Scale(d, 1 / cam2.zoom));
            }
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                sel = pick(w);
                dragging = sel >= 0;
                moved = false;
                if (dragging) grab = {num(objs[sel], 1) - w.x, num(objs[sel], 3) - w.y};
            }
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                push();
                bool sensor = type == 5;
                objs.push_back({TYPES[type], TextFormat("%g", snap(w.x)), "0.5", TextFormat("%g", snap(w.y)),
                                "1", "1", "1", PAL[6], "default", "0", sensor ? "1" : "0", "", "0,0,0", "-",
                                TextFormat("%s_%02d", TYPES[type], (int)objs.size())});
                sel = (int)objs.size() - 1;
            }
        } else {
            dist = Clamp(dist - wheel * dist * 0.1f, 3, 300);
            if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
                orbit += d.x * 0.01f;
                pitch = Clamp(pitch + d.y * 0.01f, -1.4f, 1.4f);
            }
        }

        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragging = false;
        if (dragging && sel >= 0 && (d.x != 0 || d.y != 0)) {
            if (!moved) { push(); moved = true; }
            setNum(objs[sel], 1, snap(w.x + grab.x));
            setNum(objs[sel], 3, snap(w.y + grab.y));
        }

        for (int i = 0; i < 6 && !typing; i++) if (IsKeyPressed(KEY_ONE + i)) type = i;
        if (ctrl && IsKeyPressed(KEY_S)) {
            saveCode();
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
            if (save(path)) { dirty = false; askQuit = false; }
        }
        if (!typing && ctrl && IsKeyPressed(KEY_Z) && !history.empty()) {
            objs = history.back();
            history.pop_back();
            sel = -1;
            dirty = true;
        }
        if (sel >= 0 && !typing) {
            // Flechas: ancho y fondo. RePag/AvPag: altura. R/F: alto. Q/E: girar. C: color.
            auto grow = [&](int key, int field, float delta) {
                if (!IsKeyPressed(key)) return;
                push();
                float v = num(objs[sel], field) + delta;
                setNum(objs[sel], field, field >= 4 ? std::max(0.5f, v) : v);
            };
            grow(KEY_RIGHT, 4, 0.5f);  grow(KEY_LEFT, 4, -0.5f);
            grow(KEY_UP, 6, 0.5f);     grow(KEY_DOWN, 6, -0.5f);
            grow(KEY_R, 5, 0.5f);      grow(KEY_F, 5, -0.5f);
            grow(KEY_PAGE_UP, 2, 0.5f); grow(KEY_PAGE_DOWN, 2, -0.5f);
            if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_E)) {
                push();
                setYaw(objs[sel], yawOf(objs[sel]) + (IsKeyPressed(KEY_Q) ? 15 : -15));
            }
            if (IsKeyPressed(KEY_C)) {
                push();
                int next = 0;
                for (int i = 0; i < 16; i++) if (objs[sel][7] == PAL[i]) next = (i + 1) % 16;
                objs[sel][7] = PAL[next];
            }
            if (ctrl && IsKeyPressed(KEY_D)) {
                push();
                Obj copy = objs[sel];
                setNum(copy, 1, num(copy, 1) + 1);
                copy[14] += "_copia";
                objs.push_back(copy);
                sel = (int)objs.size() - 1;
            }
            if (IsKeyPressed(KEY_DELETE)) {
                push();
                objs.erase(objs.begin() + sel);
                sel = -1;
                dragging = false;
            }
        }

        Vector3 target = {cam2.target.x, 0, cam2.target.y};
        Camera3D cam3 = {Vector3Add(target, {dist * cosf(pitch) * sinf(orbit), dist * sinf(pitch),
                                             dist * cosf(pitch) * cosf(orbit)}),
                         target, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
        BeginTextureMode(view);
        ClearBackground({20, 23, 28, 255});
        BeginMode3D(cam3);
        DrawGrid(40, 1);
        for (int i = 0; i < (int)objs.size(); i++) draw3D(objs[i], i == sel);
        EndMode3D();
        EndTextureMode();

        BeginDrawing();
        ClearBackground({11, 12, 14, 255});
        BeginScissorMode(0, 0, half, h);
        BeginMode2D(cam2);
        for (int i = -40; i <= 40; i++) {
            DrawLineV({(float)i, -40}, {(float)i, 40}, {35, 37, 41, 255});
            DrawLineV({-40, (float)i}, {40, (float)i}, {35, 37, 41, 255});
        }
        for (int i = 0; i < (int)objs.size(); i++) {
            const Obj &o = objs[i];
            float sx = num(o, 4), sz = num(o, 6);
            Rectangle r = {num(o, 1), num(o, 3), sx, sz};
            Color edge = i == sel ? YELLOW : colorOf(o);
            DrawRectanglePro(r, {sx / 2, sz / 2}, -yawOf(o), Fade(colorOf(o), o[0] == "sensor" ? 0.15f : 0.5f));
            rlPushMatrix();
            rlTranslatef(r.x, r.y, 0);
            rlRotatef(-yawOf(o), 0, 0, 1);
            DrawRectangleLinesEx({-sx / 2, -sz / 2, sx, sz}, (i == sel ? 3 : 1) / cam2.zoom, edge);
            rlPopMatrix();
        }
        EndMode2D();
        EndScissorMode();
        DrawTextureRec(view.texture, {0, 0, (float)view.texture.width, -(float)h}, {(float)half, 0}, WHITE);
        DrawLine(half, 0, half, h, GRAY);

        DrawRectangle(0, 60, (int)panel, h - 60, {34, 32, 42, 255});
        for (int i = first; i < (int)objs.size() && i < first + listRows; i++)
            DrawText(objs[i][14].empty() ? objs[i][0].c_str() : objs[i][14].c_str(), 10, 70 + (i - first) * 18, 10,
                     i == sel ? YELLOW : RAYWHITE);
        for (int i = 0; sel >= 0 && i < 7; i++) {
            DrawText(label[i], 8, h - 224 + i * 22, 10, GRAY);
            DrawText(TextFormat("%s%s", objs[sel][idx[i]].c_str(), field == i ? "_" : ""), 70, h - 224 + i * 22, 10,
                     field == i ? YELLOW : RAYWHITE);
        }
        DrawText(TextFormat("%s%s  |  nuevo: %s (1-6)", path.c_str(), dirty ? " *" : "", TYPES[type]), 10, 10, 20, RAYWHITE);
        if (sel >= 0) DrawText(TextFormat("%s  y=%s  alto=%s", objs[sel][14].c_str(), objs[sel][2].c_str(),
                                          objs[sel][5].c_str()), 10, 36, 20, YELLOW);
        DrawText("Clic: mover  Clic der: crear  Flechas: tamano  R/F: alto  RePag/AvPag: altura", (int)panel + 10, h - 40, 10, GRAY);
        DrawText("Q/E: girar  C: color  Ctrl+D: copiar  Supr: borrar  Ctrl+Z: deshacer  Ctrl+S: guardar  Ctrl+O/Esc: abrir nivel", (int)panel + 10, h - 22, 10, GRAY);
        if (GetTime() - warn < 3) DrawText("Guarda primero (Ctrl+S)", (int)panel + 10, 88, 20, RED);
        drawTabs(0);
        if (askQuit && (dirty || codeDirty)) DrawText("Sin guardar: cierra otra vez para salir", 10, 62, 20, RED);
        EndDrawing();
    }
    UnloadRenderTexture(view);
    CloseWindow();
    return 0;
}
