// screen.h: pantalla de proyectos al estilo MConsole (raylib puro, pixeles grandes).
#pragma once
namespace screen {

static bool open = true;                        // el editor arranca aqui
static const Color BG = {0, 0, 0, 255}, PANEL = {34, 32, 42, 255}, EDGE = {105, 106, 106, 255},
                   TXT = {236, 234, 224, 255}, DIM = {146, 140, 152, 255}, ACC = {255, 196, 64, 255}, OK = {110, 214, 120, 255};
static Vector2 mouse;
static bool clicked;

static bool hover(Rectangle r) { return CheckCollisionPointRec(mouse, r); }
static void box(Rectangle r, Color fill, Color edge) {      // borde de 2 px con esquinas recortadas
    DrawRectangle(r.x + 2, r.y, r.width - 4, r.height, edge);
    DrawRectangle(r.x, r.y + 2, r.width, r.height - 4, edge);
    DrawRectangle(r.x + 2, r.y + 2, r.width - 4, r.height - 4, fill);
}
static bool button(Rectangle r, const char *label, bool lit = false) {
    const bool h = hover(r);
    box(r, lit ? ACC : BG, h ? TXT : lit ? ACC : EDGE);
    DrawText(label, r.x + (r.width - MeasureText(label, 10)) / 2, r.y + (r.height - 10) / 2, 10, lit ? BG : TXT);
    return h && clicked;
}

static void frame() {
    namespace fs = std::filesystem;
    static fs::path dir = motor.parent_path();
    static std::string name;
    static int row = 0, top = 0, pick = 0;
    static bool typing = false, binary = false;
    static RenderTexture2D rt = {0};
    std::error_code ec;

    std::vector<fs::path> items = {dir.parent_path(), dir};     // subir, abrir esta carpeta
    std::vector<fs::path> dirs;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        if (it->is_directory(e) && it->path().filename().string()[0] != '.') dirs.push_back(it->path());
    }
    std::sort(dirs.begin(), dirs.end());
    items.insert(items.end(), dirs.begin(), dirs.end());
    auto isProject = [](const fs::path &p) { std::error_code e; return fs::is_regular_file(p / "Configs/engine.cfg", e); };

    const int scale = std::max(1, std::min(GetScreenWidth() / 640, GetScreenHeight() / 360));
    const int W = std::max(640, GetScreenWidth() / scale), H = std::max(360, GetScreenHeight() / scale);
    if (rt.texture.width != W || rt.texture.height != H) {
        if (rt.id) UnloadRenderTexture(rt);
        rt = LoadRenderTexture(W, H);
    }
    mouse = {GetMousePosition().x / scale, GetMousePosition().y / scale};
    clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const int rows = (H - 134) / 18, n = (int)items.size();

    if (typing) {
        for (int c; (c = GetCharPressed());) if (c > 32 && c < 127 && c != '/' && name.size() < 24) name += (char)c;
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !name.empty()) name.pop_back();
    } else {
        if (IsKeyPressed(KEY_N)) { typing = true; while (GetCharPressed()) {} }
        if (IsKeyPressed(KEY_BACKSPACE)) { dir = dir.parent_path(); row = top = 0; }
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN)) row++;
    if (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP)) row--;
    row = std::max(0, std::min(row - (int)GetMouseWheelMove(), n - 1));
    top = std::max(0, std::max(std::min(top, row), row - rows + 1));
    const int count = (int)scenes.size();
    if (count) {
        pick = (pick + count + (IsKeyPressed(KEY_RIGHT) ? 1 : 0) - (IsKeyPressed(KEY_LEFT) ? 1 : 0)) % count;
    }
    bool activate = !typing && IsKeyPressed(KEY_ENTER), create = typing && IsKeyPressed(KEY_ENTER);
    if (IsKeyPressed(KEY_ESCAPE)) { if (typing) typing = false; else open = false; }

    BeginTextureMode(rt);
    ClearBackground(BG);
    DrawText("MENGINE", 14, 10, 30, TXT);
    DrawText(TextFormat("activo: %s", project.empty() ? "carpeta del motor" : project.filename().c_str()), 16, 40, 10, DIM);
    DrawText("PROYECTOS", 14, 56, 10, ACC);
    const char *home = std::getenv("HOME");
    const fs::path h = home ? home : "/";
    const char *names[] = {"Casa", "Desc.", "Escr.", "Doc.", "Motor", "/"};
    const fs::path places[] = {h, h / "Downloads", h / "Desktop", h / "Documents", motor, "/"};
    for (int i = 0; i < 6; i++)
        if (button({14.0f + i * 52, 70, 48, 18}, names[i], dir == places[i]) && fs::is_directory(places[i], ec)) { dir = places[i]; row = top = 0; }
    box({14, 92, W - 28.0f, 18}, PANEL, EDGE);
    DrawText(dir.c_str(), 22, 96, 10, TXT);

    const float listW = W - 220.0f;
    box({14, 114, listW, H - 134.0f}, PANEL, EDGE);
    for (int i = top; i < n && i < top + rows - 1; i++) {
        const Rectangle r = {18, 118.0f + (i - top) * 18, listW - 8, 18};
        const bool is = isProject(items[i]);
        if (i == row) DrawRectangleRec(r, ACC);
        const Color c = i == row ? BG : i == 1 ? (is ? OK : DIM) : i == 0 ? TXT : ACC;
        const std::string label = i == 0 ? ".." : i == 1 ? "[ABRIR ESTA CARPETA]" : items[i].filename().string();
        DrawText(label.c_str(), 26, r.y + 4, 10, c);
        if (i > 1) DrawText(is ? "PROYECTO" : "DIR", 14 + listW - 62, r.y + 4, 10, i == row ? BG : is ? OK : DIM);
        if (hover(r) && clicked) { if (row == i) activate = true; row = i; typing = false; }
    }

    const float x = W - 200.0f;
    box({x, 114, 186, H - 134.0f}, PANEL, EDGE);
    DrawText("ESCENA", x + 10, 122, 10, DIM);
    if (button({x + 10, 134, 18, 18}, "<") && count) pick = (pick + count - 1) % count;
    if (button({x + 158, 134, 18, 18}, ">") && count) pick = (pick + 1) % count;
    DrawText(count ? scenes[pick].second.c_str() : "-", x + 34, 138, 10, TXT);
    DrawText("NOMBRE (N)", x + 10, 158, 10, DIM);
    const Rectangle field = {x + 10, 170, 166, 18};
    box(field, BG, typing ? ACC : EDGE);
    DrawText(TextFormat("%s%s", name.c_str(), typing ? "_" : ""), x + 16, 174, 10, TXT);
    if (clicked) typing = hover(field);
    if (button({x + 10, 194, 166, 20}, "CREAR AQUI", true)) create = true;
    if (button({x + 10, 218, 166, 18}, "APLICAR ESCENA") && count && !project.empty()) {
        setScene(project, scenes[pick].first);
        readScenes();
        status = "Escena guardada";
    }
    if (button({x + 10, 240, 166, 18}, binary ? "ZIP CON BINARIO: SI" : "ZIP CON BINARIO: NO")) binary = !binary;
    if (button({x + 10, 262, 166, 18}, "EXPORTAR ZIP") && !project.empty()) { exportZip(binary); status = "Exportando..."; }
    if (button({x + 10, 284, 166, 18}, "VOLVER AL MOTOR")) { openProject({}); if (project.empty()) open = false; }
    if (button({x + 10, 306, 166, 18}, "IR AL EDITOR")) open = false;

    DrawText(status.c_str(), 14, H - 16, 10, OK);
    DrawText("Flechas: nav  Enter: abrir  Retroceso: subir  </>: escena  N: nombre  Esc: editor", 14 + MeasureText(status.c_str(), 10) + 10, H - 16, 10, DIM);
    for (int y = 0; y < H; y += 2) DrawLine(0, y, W, y, {0, 0, 0, 40});
    EndTextureMode();

    BeginDrawing();
    ClearBackground(BG);
    DrawTexturePro(rt.texture, {0, 0, (float)W, -(float)H}, {0, 0, (float)W * scale, (float)H * scale}, {0, 0}, 0, WHITE);
    EndDrawing();

    if (create && count) {
        const fs::path before = project;
        browseDir = dir;
        newProject(name, scenes[pick].first);
        if (project != before) { open = false; typing = false; name.clear(); }
    } else if (activate) {
        if (row == 1) {
            openProject(dir);
            if (project == dir) open = false;
        } else if (row < n) { dir = items[row]; row = top = 0; }
    }
}

} // namespace screen
