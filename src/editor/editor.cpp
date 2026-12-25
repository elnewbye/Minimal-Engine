// Editor de mEngine: raylib + Dear ImGui. Se ejecuta desde la carpeta del motor.
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "rlImGui.h"
#include "ImGuizmo.h"
#include "TextEditor.h"
#include "languages/TextEditorC.h"
#include "languages/TextEditorCpp.h"
#include "languages/TextEditorGlsl.h"
#include "languages/TextEditorJson.h"
#include "languages/TextEditorLua.h"
#include "languages/TextEditorPython.h"
#ifndef _WIN32
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#if __has_include("ObjGuard.h")
#include "ObjGuard.h"
#define HAS_OBJGUARD
#endif
#include "core.h"
#include "pixelfont.h"
#include <ctime>
static ImFont *monoFont = nullptr;          // para codigo y terminal (columnas alineadas)

namespace fs = std::filesystem;

static fs::path motor, project, browseDir;
static std::string levelPath, status, command, newName = "mi_juego", newFile;
static std::vector<std::pair<std::string, std::string>> scenes;
static int sceneIdx = 0;
static bool wantFocus = false;

#include "extra.h"

static Doc code;
static bool codeDirty() { return code.isDirty() || globosDirty(); }
static std::string q(const fs::path &p) {          // comillas para la shell
    std::string out = "'";
    for (char c : p.string()) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}
static std::string slurp(const fs::path &p) {
    std::ifstream in(p);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

static void saveAll() {
    if (dirty && !levelPath.empty()) {
        if (save(levelPath)) dirty = false; else status = "No se pudo guardar el nivel";
    }
    if (!code.save()) status = "No se pudo guardar el codigo";
    for (auto &g : globos) if (!g->doc.save()) status = "No se pudo guardar " + g->doc.path;
}
static void openLevel(const std::string &p) {
    if (dirty) { status = "Guarda el nivel primero (Ctrl+S)"; return; }
    objs.clear(); extras.clear(); history.clear(); sel = -1;
    levelPath = p;
    load(p.c_str());
    ImGui::SetWindowFocus("Escena");
}
static void openCode(const std::string &p) {
    saveAll();
    if (codeDirty()) return;
    for (auto &g : globos)
        if (g->doc.path == p) { status = "Ya esta abierto en un globo"; return; }
    if (!code.open(p)) { status = "No se pudo abrir " + p; return; }
    ImGui::SetWindowFocus("Codigo");
}
static void shell(const std::string &cmd) {        // en segundo plano; la salida va a la consola
    const std::string log = q(motor / "editor_run.log");
    std::system(("( " + cmd + " ) >> " + log + " 2>&1 &").c_str());
    ImGui::SetWindowFocus("Consola");
}
static void run() {
    saveAll();
    std::string cmd = "make -C " + q(motor) + " run";
    if (!project.empty())
        cmd = "make -C " + q(motor) + " PROYECTO=" + q(project) + " && " + q(project / "mEngine") + " " + q(project);
    std::ofstream(motor / "editor_run.log");
    shell("flock -n " + q(motor / "editor_run.lock") + " sh -c " + q(cmd));
}

// ---------- proyectos (equivale a proyectos.rs) ----------
static void readScenes() {
    scenes.clear();
    std::error_code ec;
    fs::path base = !project.empty() && fs::is_directory(project / "src", ec) ? project / "src" : motor / "game";
    for (fs::recursive_directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".cpp") continue;
        std::ifstream in(it->path());
        for (std::string l; std::getline(in, l);) {
            l = trim(l);
            if (l.rfind("static SceneRegistrar ", 0) && l.rfind("SceneRegistrar ", 0)) continue;
            std::vector<std::string> part;
            std::stringstream ss(l);
            for (std::string f; std::getline(ss, f, '"');) part.push_back(f);
            if (part.size() >= 4) scenes.push_back({part[1], part[3]});
        }
    }
    sceneIdx = 0;
    std::ifstream cfg("Configs/engine.cfg");
    for (std::string l; std::getline(cfg, l);) {
        size_t eq = l.find('=');
        if (eq == std::string::npos || trim(l.substr(0, eq)) != "scene") continue;
        for (int i = 0; i < (int)scenes.size(); i++) if (scenes[i].first == trim(l.substr(eq + 1))) sceneIdx = i;
    }
}
static void setScene(const fs::path &dir, const std::string &id) {
    std::stringstream in(slurp(dir / "Configs/engine.cfg"));
    std::string out;
    for (std::string l; std::getline(in, l);)
        if (trim(l.substr(0, l.find('='))) != "scene") out += l + "\n";
    std::ofstream(dir / "Configs/engine.cfg") << out << "scene = " << id << "\n";
}
static void openProject(const fs::path &dir) {
    saveAll();
    if (dirty || codeDirty()) return;
    std::error_code ec;
    if (!dir.empty() && !fs::is_regular_file(dir / "Configs/engine.cfg", ec)) { status = "Ahi no hay Configs/engine.cfg"; return; }
    fs::current_path(dir.empty() ? motor : dir, ec);
    if (ec) { status = ec.message(); return; }
    project = dir;
    browseDir = fs::current_path();
    for (auto &t : texCache) UnloadTexture(t.second);
    for (auto &m : modelCache) UnloadModel(m.second);
    texCache.clear(); modelCache.clear();
    objs.clear(); extras.clear(); history.clear(); sel = -1;
    levelPath.clear(); code.close();
    globos.clear();
    loadTasks();
    readScenes();
}
static void newProject(const std::string &name, const std::string &scene) {
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) { status = "Nombre no valido"; return; }
    const fs::path dir = browseDir / name;
    std::error_code ec;
    if (!fs::create_directory(dir, ec)) { status = "Ya existe o no se pudo crear"; return; }
    auto copy = [&](const fs::path &from, const fs::path &to) {
        if (!fs::exists(from)) return;
        fs::create_directories(to.parent_path(), ec);
        fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) status = "Error al copiar " + from.string();
    };
    for (const char *c : {"Configs", "Levels", "scripts", "Textures", "Models", "resources/Sounds", "resources/shaders"})
        fs::create_directories(dir / c, ec);
    for (const char *c : {"Configs/engine.cfg", "Configs/display.cfg", "Configs/hud.cfg", "Configs/input.cfg",
                          "Levels/testbed.lvl", "scripts", "resources/shaders"})
        copy(motor / c, dir / c);
    std::ofstream(dir / "Configs/audio.txt") << "# tipo  nombre  ruta  volumen\n";
    if (scene == "sandbox") {
        for (const char *c : {"Levels", "Textures", "Models", "resources", "Configs/audio.txt"}) copy(motor / c, dir / c);
        copy(motor / "game/sandbox", dir / "src/sandbox");
    }
    if (scene == "plantilla") copy(motor / "game/projects/PlantillaScene.cpp", dir / "src/PlantillaScene.cpp");
    setScene(dir, scene);
    openProject(dir);
}
static void exportZip(bool withBinary) {
    saveAll();
    const std::string n = project.filename().string();
    std::string cmd = "cd " + q(project.parent_path()) + " && rm -f " + q(n + ".zip") + " && zip -r " + q(n + ".zip") + " " + q(n);
    for (const char *x : {"/src/*", "/build/*", "/.git/*", "/mEngine-debug"}) cmd += " -x " + q(n + x);
    if (!withBinary) cmd += " -x " + q(n + "/mEngine");
    shell(cmd);
}

// ---------- paneles ----------
static void duplicateSel() {
    if (sel < 0 || sel >= (int)objs.size()) return;
    push();
    Obj copy = objs[sel];
    setNum(copy, 1, num(copy, 1) + 1);
    setNum(copy, 3, num(copy, 3) + 1);
    copy[14] += "_copia";
    objs.push_back(copy);
    sel = (int)objs.size() - 1;
}
static void removeObj(int i) {
    if (i < 0 || i >= (int)objs.size()) return;
    push();
    objs.erase(objs.begin() + i);
    if (sel == i) sel = -1; else if (sel > i) sel--;
}
static std::vector<std::string> assets(const char *dir, const std::string &exts) {
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && exts.find(it->path().extension().string() + ";") != std::string::npos)
            out.push_back(it->path().string());
    std::sort(out.begin(), out.end());
    return out;
}
static void hierarchy() {
    ImGui::Begin("Jerarquia");
    static ImGuiTextFilter filter;
    static int type = 0;
    ImGui::Combo("##tipo", &type, TYPES, 6);
    ImGui::SameLine();
    if (ImGui::Button("+ Crear") && !levelPath.empty()) {
        push();
        objs.push_back({TYPES[type], "0", "0.5", "0", "1", "1", "1", "#C2C3C7", "default", "0", type == 5 ? "1" : "0", "",
                        "0,0,0", "-", TextFormat("%s_%02d", TYPES[type], (int)objs.size())});
        sel = (int)objs.size() - 1;
    }
    filter.Draw("Buscar");
    ImGui::SeparatorText(TextFormat("%s%s (%d)", levelPath.empty() ? "sin nivel" : fs::path(levelPath).filename().c_str(),
                                    dirty ? " *" : "", (int)objs.size()));
    int doomed = -1;
    for (int i = 0; i < (int)objs.size(); i++) {
        const std::string name = objs[i][14].empty() ? objs[i][0] : objs[i][14];
        if (!filter.PassFilter((name + " " + objs[i][0]).c_str())) continue;
        ImGui::PushID(i);
        if (ImGui::SmallButton("x")) doomed = i;
        ImGui::SameLine();
        if (ImGui::Selectable((name + "##obj").c_str(), sel == i, ImGuiSelectableFlags_AllowDoubleClick)) {
            sel = i;
            if (ImGui::IsMouseDoubleClicked(0)) wantFocus = true;
        }
        ImGui::PopID();
    }
    removeObj(doomed);
    ImGui::End();
}
static void inspector() {
    ImGui::Begin("Inspector");
    if (sel >= 0 && sel < (int)objs.size()) {
        Obj &o = objs[sel];
        auto mark = [] { if (ImGui::IsItemActivated()) push(); };
        auto text = [&](const char *label, int i) {
            ImGui::InputText(label, &o[i]);
            mark();
            o[i].erase(std::remove(o[i].begin(), o[i].end(), '|'), o[i].end());
        };
        auto vec3 = [&](const char *label, float *v) {
            bool changed = ImGui::DragFloat3(label, v, 0.1f);
            mark();
            return changed;
        };
        text("Nombre", 14);
        if (ImGui::BeginCombo("Tipo", o[0].c_str())) {
            for (const char *t : TYPES) if (ImGui::Selectable(t, o[0] == t)) { push(); o[0] = t; o[10] = o[0] == "sensor" ? "1" : "0"; }
            ImGui::EndCombo();
        }
        float p[3] = {num(o, 1), num(o, 2), num(o, 3)}, s[3] = {num(o, 4), num(o, 5), num(o, 6)}, r[3] = {0, 0, 0};
        std::sscanf(o[12].c_str(), "%f , %f , %f", &r[0], &r[1], &r[2]);
        if (vec3("Posicion", p)) for (int i = 0; i < 3; i++) setNum(o, 1 + i, p[i]);
        if (vec3("Rotacion", r)) o[12] = TextFormat("%g,%g,%g", r[0], r[1], r[2]);
        if (vec3("Tamano", s)) for (int i = 0; i < 3; i++) setNum(o, 4 + i, std::max(0.01f, s[i]));
        Color c = colorOf(o);
        float col[3] = {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f};
        if (ImGui::ColorEdit3("Color", col)) o[7] = TextFormat("#%02X%02X%02X", (int)(col[0] * 255), (int)(col[1] * 255), (int)(col[2] * 255));
        mark();
        if (ImGui::BeginCombo("Texturas", "elegir...")) {
            if (ImGui::Selectable("-", o[13] == "-")) { push(); o[13] = "-"; }
            for (const auto &t : assets("Textures", ".png;.jpg;.jpeg;"))
                if (ImGui::Selectable(t.c_str(), o[13] == t)) { push(); o[13] = t; }
            ImGui::EndCombo();
        }
        text("Textura", 13);
        text("Modelo", 11);
        text("Masa", 9);
        text("Tag", 8);
        bool sensor = o[10] == "1";
        if (ImGui::Checkbox("Sensor", &sensor)) { push(); o[10] = sensor ? "1" : "0"; }
        if (ImGui::Button("Enfocar (F)")) wantFocus = true;
        ImGui::SameLine();
        if (ImGui::Button("Duplicar")) duplicateSel();         // invalida 'o': nada lo usa despues
        ImGui::SameLine();
        if (ImGui::Button("Borrar")) removeObj(sel);
    } else ImGui::TextDisabled("Sin seleccion");
    ImGui::End();
}
// Mapa visto desde arriba. Clic: mover, clic derecho: crear, boton medio: desplazar, rueda: zoom.
static void map2D(float width, int newType, float snapSize) {
    static ImVec2 pan = {0, 0}, grab = {0, 0};
    static float zoom = 20;
    static bool dragging = false, moved = false;
    ImGui::BeginChild("mapa", {width, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 at = ImGui::GetCursorScreenPos(), av = ImGui::GetContentRegionAvail();
    const ImVec2 size = {std::max(32.0f, av.x), std::max(32.0f, av.y)}, mid = {at.x + size.x / 2, at.y + size.y / 2};
    ImGui::InvisibleButton("zona", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hover = ImGui::IsItemHovered();
    ImGuiIO &io = ImGui::GetIO();
    if (hover) zoom = Clamp(zoom * (1 + io.MouseWheel * 0.1f), 2, 200);
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Middle)) { pan.x -= io.MouseDelta.x / zoom; pan.y -= io.MouseDelta.y / zoom; }
    auto screen = [&](float x, float z) { return ImVec2(mid.x + (x - pan.x) * zoom, mid.y + (z - pan.y) * zoom); };
    const ImVec2 w = {(io.MousePos.x - mid.x) / zoom + pan.x, (io.MousePos.y - mid.y) / zoom + pan.y};
    auto snapped = [&](float v) { return io.KeyAlt ? v : roundf(v / snapSize) * snapSize; };

    if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        float best = 1e30f;
        sel = -1;
        for (int i = 0; i < (int)objs.size(); i++) {          // gana el mas pequeno: el piso no tapa
            const Obj &o = objs[i];
            float a = yawOf(o) * DEG2RAD, dx = w.x - num(o, 1), dz = w.y - num(o, 3), sx = num(o, 4), sz = num(o, 6);
            if (fabsf(dx * cosf(a) - dz * sinf(a)) <= sx / 2 && fabsf(dx * sinf(a) + dz * cosf(a)) <= sz / 2 && sx * sz < best) { best = sx * sz; sel = i; }
        }
        dragging = sel >= 0;
        moved = false;
        if (dragging) grab = {num(objs[sel], 1) - w.x, num(objs[sel], 3) - w.y};
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging = false;
    if (dragging && sel >= 0 && sel < (int)objs.size() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        if (!moved) { push(); moved = true; }
        setNum(objs[sel], 1, snapped(w.x + grab.x));
        setNum(objs[sel], 3, snapped(w.y + grab.y));
    }
    if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !levelPath.empty()) {
        push();
        objs.push_back({TYPES[newType], TextFormat("%g", snapped(w.x)), "0.5", TextFormat("%g", snapped(w.y)), "1", "1", "1",
                        "#C2C3C7", "default", "0", newType == 5 ? "1" : "0", "", "0,0,0", "-",
                        TextFormat("%s_%02d", TYPES[newType], (int)objs.size())});
        sel = (int)objs.size() - 1;
    }

    ImDrawList *d = ImGui::GetWindowDrawList();
    const ImVec2 end = {at.x + size.x, at.y + size.y};
    d->PushClipRect(at, end, true);
    d->AddRectFilled(at, end, IM_COL32(12, 11, 16, 255));
    for (int i = -40; i <= 40; i++) {
        const ImU32 c = i ? IM_COL32(34, 32, 42, 255) : IM_COL32(105, 106, 106, 255);
        d->AddLine(screen((float)i, -40), screen((float)i, 40), c);
        d->AddLine(screen(-40, (float)i), screen(40, (float)i), c);
    }
    for (int i = 0; i < (int)objs.size(); i++) {
        const Obj &o = objs[i];
        float a = yawOf(o) * DEG2RAD, hx = num(o, 4) / 2, hz = num(o, 6) / 2;
        auto corner = [&](float lx, float lz) { return screen(num(o, 1) + lx * cosf(a) + lz * sinf(a), num(o, 3) - lx * sinf(a) + lz * cosf(a)); };
        const ImVec2 p0 = corner(-hx, -hz), p1 = corner(hx, -hz), p2 = corner(hx, hz), p3 = corner(-hx, hz);
        const Color c = colorOf(o);
        d->AddQuadFilled(p0, p1, p2, p3, IM_COL32(c.r, c.g, c.b, o[0] == "sensor" ? 40 : 120));
        d->AddQuad(p0, p1, p2, p3, i == sel ? IM_COL32(255, 196, 64, 255) : IM_COL32(c.r, c.g, c.b, 255), i == sel ? 3.0f : 1.0f);
    }
    d->PopClipRect();
    ImGui::EndChild();
}
static void flow() {
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < ImGui::GetFontSize() * 9) ImGui::NewLine();
}
static void scene() {
    static Camera3D cam = {{12, 10, 14}, {0, 0, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
    static float yaw = -2.4f, pitch = -0.5f;
    static RenderTexture2D rt = {0};
    static ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE;
    static bool snapOn = true, wasUsing = false, wire = false, show2D = true, pixel = true;
    static int newType = 0;
    static float snapSize = 0.5f;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("Escena", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);
    if (ImGui::RadioButton("Mover (1)", op == ImGuizmo::TRANSLATE)) op = ImGuizmo::TRANSLATE;
    flow();
    if (ImGui::RadioButton("Girar (2)", op == ImGuizmo::ROTATE)) op = ImGuizmo::ROTATE;
    flow();
    if (ImGui::RadioButton("Tamano (3)", op == ImGuizmo::SCALE)) op = ImGuizmo::SCALE;
    flow();
    ImGui::Checkbox("Snap", &snapOn);
    flow();
    ImGui::SetNextItemWidth(60);
    if (ImGui::InputFloat("##snap", &snapSize, 0, 0, "%g")) snapSize = std::max(0.01f, snapSize);
    flow();
    ImGui::Checkbox("Alambre", &wire);
    flow();
    ImGui::SetNextItemWidth(140);
    if (ImGui::BeginCombo("##niveles", "Niveles")) {
        for (const auto &l : assets("Levels", ".lvl;.txt;"))
            if (ImGui::Selectable(l.c_str(), l == levelPath)) openLevel(l);
        ImGui::EndCombo();
    }
    flow();
    ImGui::Checkbox("2D", &show2D);
    flow();
    ImGui::Checkbox("Pixel", &pixel);
    flow();
    ImGui::SetNextItemWidth(90);
    ImGui::Combo("##nuevo2d", &newType, TYPES, 6);
    flow();
    ImGui::TextDisabled("%s%s", levelPath.empty() ? "abre un nivel en Archivos" : levelPath.c_str(), dirty ? " *" : "");

    if (show2D) {
        map2D(ImGui::GetContentRegionAvail().x * 0.45f, newType, snapSize);
        ImGui::SameLine(0, 2);
    }
    ImGui::BeginChild("vista3d", {0, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImVec2 at = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    int w = std::max(32, (int)size.x), h = std::max(32, (int)size.y);
    const int div = pixel ? 3 : 1, tw = std::max(16, w / div), th = std::max(16, h / div);
    if (rt.texture.width != tw || rt.texture.height != th) {
        if (rt.id) UnloadRenderTexture(rt);
        rt = LoadRenderTexture(tw, th);
    }
    ImGuiIO &io = ImGui::GetIO();
    static bool flying = false;
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { flying = true; ImGui::SetWindowFocus(); }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) flying = false;
    if (flying) { yaw -= io.MouseDelta.x * 0.004f; pitch = Clamp(pitch - io.MouseDelta.y * 0.004f, -1.5f, 1.5f); }
    Vector3 fwd = {cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw)};
    Vector3 side = Vector3Normalize(Vector3CrossProduct(fwd, {0, 1, 0}));
    const float step = io.DeltaTime * (io.KeyShift ? 30 : 10);
    auto go = [&](ImGuiKey k, Vector3 dir, float a) { if (ImGui::IsKeyDown(k)) cam.position = Vector3Add(cam.position, Vector3Scale(dir, a)); };
    if (flying) {
        go(ImGuiKey_W, fwd, step); go(ImGuiKey_S, fwd, -step); go(ImGuiKey_D, side, step); go(ImGuiKey_A, side, -step);
        go(ImGuiKey_E, {0, 1, 0}, step); go(ImGuiKey_Q, {0, 1, 0}, -step);
    } else if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_1)) op = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_2)) op = ImGuizmo::ROTATE;
        if (ImGui::IsKeyPressed(ImGuiKey_3)) op = ImGuizmo::SCALE;
        if (ImGui::IsKeyPressed(ImGuiKey_F)) wantFocus = true;
        if (ImGui::IsKeyPressed(ImGuiKey_Delete)) removeObj(sel);
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D)) duplicateSel();
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z) && !history.empty()) { objs = history.back(); history.pop_back(); sel = -1; dirty = true; }
    }
    if (ImGui::IsWindowHovered()) cam.position = Vector3Add(cam.position, Vector3Scale(fwd, io.MouseWheel));
    static bool panning = false;
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) panning = true;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) panning = false;
    if (panning) {
        const Vector3 up = Vector3CrossProduct(side, fwd);
        cam.position = Vector3Add(cam.position, Vector3Add(Vector3Scale(side, -io.MouseDelta.x * 0.03f), Vector3Scale(up, io.MouseDelta.y * 0.03f)));
    }
    if (wantFocus && sel >= 0 && sel < (int)objs.size()) cam.position = Vector3Subtract(vec(objs[sel], 1), Vector3Scale(fwd, 8));
    wantFocus = false;
    cam.target = Vector3Add(cam.position, fwd);

    BeginTextureMode(rt);
    ClearBackground({29, 43, 83, 255});
    BeginMode3D(cam);
    DrawGrid(60, 1);
    if (wire) { rlDrawRenderBatchActive(); rlEnableWireMode(); }
    for (int i = 0; i < (int)objs.size(); i++) draw3D(objs[i], i == sel);
    if (wire) { rlDrawRenderBatchActive(); rlDisableWireMode(); }
    EndMode3D();
    EndTextureMode();
    rlImGuiImageRect(&rt.texture, w, h, {0, 0, (float)tw, -(float)th});
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);

    bool over = false;
    if (sel >= 0 && sel < (int)objs.size()) {
        Obj &o = objs[sel];
        float t[3] = {num(o, 1), num(o, 2), num(o, 3)}, s[3] = {num(o, 4), num(o, 5), num(o, 6)}, r[3] = {0, 0, 0}, m[16];
        std::sscanf(o[12].c_str(), "%f , %f , %f", &r[0], &r[1], &r[2]);
        float16 view = MatrixToFloatV(GetCameraMatrix(cam));
        float16 proj = MatrixToFloatV(MatrixPerspective(cam.fovy * DEG2RAD, (double)w / h, 0.05, 1000));
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(at.x, at.y, (float)w, (float)h);
        ImGuizmo::RecomposeMatrixFromComponents(t, r, s, m);
        float snap3[3] = {snapSize, snapSize, snapSize};
        if (op == ImGuizmo::ROTATE) snap3[0] = 15;
        if (ImGuizmo::Manipulate(view.v, proj.v, op, ImGuizmo::LOCAL, m, nullptr, snapOn ? snap3 : nullptr)) {
            if (!wasUsing) { push(); wasUsing = true; }
            ImGuizmo::DecomposeMatrixToComponents(m, t, r, s);
            if (op == ImGuizmo::TRANSLATE) for (int i = 0; i < 3; i++) setNum(o, 1 + i, t[i]);
            if (op == ImGuizmo::ROTATE) o[12] = TextFormat("%g,%g,%g", r[0], r[1], r[2]);
            if (op == ImGuizmo::SCALE) for (int i = 0; i < 3; i++) setNum(o, 4 + i, std::max(0.1f, s[i]));
        }
        if (!ImGuizmo::IsUsing()) wasUsing = false;
        over = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    }
    if (clicked && !over) {
        Ray ray = GetScreenToWorldRayEx({io.MousePos.x - at.x, io.MousePos.y - at.y}, cam, w, h);
        float best = 1e30f;
        sel = -1;
        for (int i = 0; i < (int)objs.size(); i++) {
            Vector3 c = vec(objs[i], 1), s = vec(objs[i], 4);
            Matrix inv = MatrixRotateY(-yawOf(objs[i]) * DEG2RAD);
            Ray local = {Vector3Transform(Vector3Subtract(ray.position, c), inv), Vector3Transform(ray.direction, inv)};
            RayCollision hit = GetRayCollisionBox(local, {Vector3Scale(s, -0.5f), Vector3Scale(s, 0.5f)});
            if (hit.hit && hit.distance > 0 && hit.distance < best) { best = hit.distance; sel = i; }
        }
    }
    ImGui::EndChild();
    ImGui::End();
    ImGui::PopStyleVar();
}
static void files() {
    ImGui::Begin("Archivos");
    ImGui::TextDisabled("%s", browseDir.c_str());
    if (ImGui::Button("Subir")) browseDir = browseDir.parent_path();
    ImGui::SameLine();
    if (ImGui::Button("Proyecto")) browseDir = fs::current_path();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160);
    ImGui::InputTextWithHint("##nuevo", "nombre nuevo", &newFile);
    ImGui::SameLine();
    std::error_code ec;
    const fs::path target = browseDir / newFile;
    const bool free = !newFile.empty() && !fs::exists(target, ec);
    if (ImGui::Button("+ Archivo") && free) { std::ofstream{target}; newFile.clear(); }
    ImGui::SameLine();
    if (ImGui::Button("+ Carpeta") && free) { fs::create_directory(target, ec); newFile.clear(); }

    std::vector<fs::directory_entry> items;
    for (fs::directory_iterator it(browseDir, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename().string()[0] != '.') items.push_back(*it);
    std::sort(items.begin(), items.end(), [](const auto &a, const auto &b) {
        std::error_code e;
        bool x = a.is_directory(e), y = b.is_directory(e);
        return x != y ? x : a.path() < b.path();
    });
    static fs::path doomed;
    bool ask = false;
    for (const auto &it : items) {
        const fs::path p = it.path();
        const bool dir = it.is_directory(ec);
        const std::string label = p.filename().string() + (dir ? "/" : ""), ext = p.extension().string();
        if (ImGui::Selectable(label.c_str())) {
            const std::string rel = fs::relative(p, fs::current_path(), ec).string();
            const bool image = ext == ".png" || ext == ".jpg", model = ext == ".obj" || ext == ".glb" || ext == ".gltf";
            if (dir) browseDir = p;
            else if (ext == ".lvl" || (ext == ".txt" && p.parent_path().filename() == "Levels")) openLevel(rel);
            else if (image || model) {
                if (sel >= 0) { push(); objs[sel][image ? 13 : 11] = rel; } else status = "Selecciona un objeto primero";
            } else openCode(rel);
        }
        if (ImGui::BeginPopupContextItem()) {
            if (dir && ImGui::MenuItem("Abrir como proyecto")) openProject(p);
            const char *runner = ext == ".py" ? "python3 " : ext == ".sh" ? "bash " : ext == ".lua" ? "lua " : nullptr;
            if (!dir && runner && ImGui::MenuItem("Ejecutar")) { saveAll(); shell("cd " + q(fs::current_path()) + " && " + runner + q(p)); }
            if (ImGui::MenuItem("Borrar...")) { doomed = p; ask = true; }
            ImGui::EndPopup();
        }
    }
    if (ask) ImGui::OpenPopup("Borrar");
    if (ImGui::BeginPopupModal("Borrar", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Borrar %s y todo su contenido?", doomed.filename().c_str());
        if (ImGui::Button("Si, borrar")) {
            fs::remove_all(doomed, ec);
            // lo que se borro no debe volver a aparecer al guardar
            auto gone = [&](const std::string &f) { std::error_code e; return !f.empty() && !fs::exists(f, e); };
            if (gone(code.path)) code.close();
            for (auto &g : globos) if (gone(g->doc.path)) g->doc.close();
            if (gone(levelPath)) { levelPath.clear(); objs.clear(); extras.clear(); history.clear(); sel = -1; dirty = false; }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
}
static void panels() {
    ImGui::Begin("Codigo");
    codeToolbar();
    ImGui::TextDisabled("%s%s   (Ctrl+F buscar, Ctrl+S guardar)", code.path.empty() ? "abre un archivo" : code.path.c_str(), code.isDirty() ? " *" : "");
    if (!code.path.empty()) code.render("##code");
    ImGui::End();

    ImGui::Begin("Consola");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##cmd", "comando y Enter (no es una terminal interactiva)", &command, ImGuiInputTextFlags_EnterReturnsTrue) && !command.empty()) {
        shell("cd " + q(fs::current_path()) + " && " + command);
        command.clear();
    }
    ImGui::BeginChild("log", {0, 0}, 0, ImGuiWindowFlags_HorizontalScrollbar);
    std::string log = slurp(motor / "editor_run.log");
    if (log.size() > 20000) log.erase(0, log.size() - 20000);
    ImGui::TextUnformatted(log.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20) ImGui::SetScrollHereY(1);
    ImGui::EndChild();
    ImGui::End();
}
#include "retro.h"
#include "screen.h"
static void menu() {
    static bool binary = false;
    if (!ImGui::BeginMainMenuBar()) return;
    ImGui::TextColored({1, 0.77f, 0.25f, 1}, "[ mENGINE ]");
    if (ImGui::BeginMenu("Proyecto")) {
        ImGui::TextDisabled("Activo: %s", project.empty() ? "(motor)" : project.c_str());
        ImGui::InputText("Nombre", &newName);
        for (const auto &s : scenes)
            if (ImGui::MenuItem(("Crear en Archivos: " + s.second).c_str())) newProject(newName, s.first);
        ImGui::Separator();
        if (ImGui::MenuItem("Volver al motor")) openProject({});
        ImGui::Checkbox("Zip con ejecutable", &binary);
        if (ImGui::MenuItem("Exportar ZIP", nullptr, false, !project.empty())) exportZip(binary);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("+ Globo")) {
        if (ImGui::MenuItem("Codigo")) addGlobo(0);
        if (ImGui::MenuItem("Canvas")) addGlobo(1);
        if (ImGui::MenuItem("Nota")) addGlobo(2);
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Guardar")) saveAll();
    if (ImGui::MenuItem("F4 PROYECTOS")) screen::open = true;
    if (ImGui::MenuItem("F1 Escena")) ImGui::SetWindowFocus("Escena");
    if (ImGui::MenuItem("F2 Codigo")) ImGui::SetWindowFocus("Codigo");
    if (ImGui::MenuItem("F3 Consola")) ImGui::SetWindowFocus("Consola");
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 228, 54, 255));
    if (ImGui::MenuItem("F5 CORRER")) run();
    ImGui::PopStyleColor();
    if (ImGui::MenuItem("F9 Hot-Reload")) status = runtime::send("{\"cmd\":\"hot_reload\"}") ? "Hot-reload enviado" : "Motor desconectado";
    ImGui::SetNextItemWidth(180);
    if (ImGui::BeginCombo("Escena del juego", scenes.empty() ? "-" : scenes[sceneIdx].second.c_str())) {
        for (int i = 0; i < (int)scenes.size(); i++)
            if (ImGui::Selectable(scenes[i].second.c_str(), i == sceneIdx)) { sceneIdx = i; setScene(fs::current_path(), scenes[i].first); }
        ImGui::EndCombo();
    }
    ImGui::Checkbox("CRT", &retro::scanlines);
    ImGui::TextColored({1, 0.64f, 0, 1}, "%s", status.c_str());
    char clock[8];
    std::time_t now = std::time(nullptr);
    std::strftime(clock, sizeof(clock), "%H:%M", std::localtime(&now));
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(clock).x - 16);
    ImGui::TextUnformatted(clock);
    ImGui::EndMainMenuBar();
}
static void theme() {
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = s.FrameRounding = s.TabRounding = 0;
    s.FrameBorderSize = 1;
    auto set = [&](ImGuiCol i, int hex) { s.Colors[i] = ImGui::ColorConvertU32ToFloat4(IM_COL32(hex >> 16, (hex >> 8) & 255, hex & 255, 255)); };
    set(ImGuiCol_WindowBg, 0x22202A); set(ImGuiCol_PopupBg, 0x22202A); set(ImGuiCol_MenuBarBg, 0x22202A);
    set(ImGuiCol_TitleBg, 0x000000); set(ImGuiCol_TitleBgActive, 0x22202A); set(ImGuiCol_Border, 0x696A6A);
    set(ImGuiCol_Text, 0xECEAE0); set(ImGuiCol_TextDisabled, 0x928C98); set(ImGuiCol_FrameBg, 0x22202A);
    set(ImGuiCol_FrameBgHovered, 0x3A3646); set(ImGuiCol_Button, 0x000000); set(ImGuiCol_ButtonHovered, 0x6B5320);
    set(ImGuiCol_ButtonActive, 0x8A6A28); set(ImGuiCol_Header, 0x5A4620); set(ImGuiCol_HeaderHovered, 0x6B5320);
    set(ImGuiCol_CheckMark, 0xFFC440); set(ImGuiCol_Tab, 0x22202A); set(ImGuiCol_TabSelected, 0x8A6A28);
    set(ImGuiCol_TabHovered, 0x8A6A28); set(ImGuiCol_TabSelectedOverline, 0xFFC440);
    set(ImGuiCol_ChildBg, 0x000000); set(ImGuiCol_MenuBarBg, 0x000000); set(ImGuiCol_DockingEmptyBg, 0x000000);
    set(ImGuiCol_Separator, 0x696A6A); set(ImGuiCol_ScrollbarBg, 0x000000);
}
static void layout(ImGuiID root) {
    ImGui::DockBuilderRemoveNode(root);
    ImGui::DockBuilderAddNode(root, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(root, ImGui::GetMainViewport()->WorkSize);
    ImGuiID center = root;
    ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
    ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.26f, nullptr, &center);
    ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.3f, nullptr, &center);
    ImGui::DockBuilderDockWindow("Jerarquia", left);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Escena", center);
    ImGui::DockBuilderDockWindow("Codigo", center);
    ImGui::DockBuilderDockWindow("Canvas", center);
    ImGui::DockBuilderDockWindow("Motor", right);
    ImGui::DockBuilderDockWindow("Archivos", bottom);
    ImGui::DockBuilderDockWindow("Consola", bottom);
    ImGui::DockBuilderDockWindow("Terminal", bottom);
    ImGui::DockBuilderFinish(root);
}

int main() {
    motor = browseDir = fs::current_path();
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1400, 850, "mEngine Editor");
    SetExitKey(0);
    SetTargetFPS(60);
#ifdef HAS_OBJGUARD
    ObjGuard::Install();
#endif
    ToggleBorderlessWindowed();
    rlImGuiSetup(true);

        ImGui::GetIO().Fonts->Clear();
        monoFont = ImGui::GetIO().Fonts->AddFontDefaultBitmap();

        ImFontConfig pixelCfg;
        pixelCfg.FontDataOwnedByAtlas = false;
        pixelCfg.PixelSnapH = true;
        pixelCfg.OversampleH = pixelCfg.OversampleV = 1;
        ImGui::GetIO().FontDefault = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(kPixelFont, sizeof(kPixelFont), 20.0f, &pixelCfg);
        //ImGui::GetStyle().FontSizeBase = 20.0f;

        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        static const std::string ini = (motor / "editor_layout_v4.ini").string();
    ImGui::GetIO().IniFilename = ini.c_str();
    theme();
    retro::style();
    loadTasks();
    readScenes();
    static Board board;
    int focusStart = 2;

    bool quit = false, first = !FileExists(ini.c_str()), askQuit = false;
    while (!quit) {
        if (WindowShouldClose()) { if (dirty || codeDirty()) askQuit = true; else quit = true; }
        if (screen::open) { screen::frame(); continue; }
        BeginDrawing();
        ClearBackground(BLACK);
        rlImGuiBegin();
        ImGuizmo::BeginFrame();
        ImGuiID root = ImGui::GetID("root");
        if (first) { layout(root); first = false; }
        menu();
        if (ImGui::BeginViewportSideBar("##ayuda", ImGui::GetMainViewport(), ImGuiDir_Down, ImGui::GetFrameHeight(),
                                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking)) {
            ImGui::TextDisabled("F1: escena  F2: codigo  F3: consola  F4: proyectos  F5: correr  F11: pantalla  Ctrl+S: guardar");
        }
        ImGui::End();
        ImGui::DockSpaceOverViewport(root);
        if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) ToggleBorderlessWindowed();
        if (ImGui::IsKeyPressed(ImGuiKey_F1)) ImGui::SetWindowFocus("Escena");
        if (ImGui::IsKeyPressed(ImGuiKey_F2)) ImGui::SetWindowFocus("Codigo");
        if (ImGui::IsKeyPressed(ImGuiKey_F3)) ImGui::SetWindowFocus("Consola");
        if (ImGui::IsKeyPressed(ImGuiKey_F4, false)) screen::open = true;
        if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) run();
        runtime::poll();
        if (ImGui::IsKeyPressed(ImGuiKey_F9, false))
            status = runtime::send("{\"cmd\":\"hot_reload\"}") ? "Hot-reload enviado" : "Motor desconectado";
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) saveAll();
        hierarchy();
        inspector();
        enginePanel(status);
        files();
        panels();
        ImGui::Begin("Canvas");
        board.draw();
        ImGui::End();
        scene();
        retro::terminal();
        drawGlobos(code, status);
        if (focusStart && !--focusStart) { ImGui::SetWindowFocus("Inspector"); ImGui::SetWindowFocus("Archivos"); ImGui::SetWindowFocus("Escena"); }
        if (askQuit) ImGui::OpenPopup("Salir");
        if (ImGui::BeginPopupModal("Salir", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Hay cambios sin guardar.");
            if (ImGui::Button("Guardar y salir")) { saveAll(); quit = !dirty && !codeDirty(); askQuit = false; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Salir sin guardar")) quit = true;
            ImGui::SameLine();
            if (ImGui::Button("Cancelar")) { askQuit = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        retro::overlay();
        rlImGuiEnd();
        EndDrawing();
    }
    retro::stop();
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
