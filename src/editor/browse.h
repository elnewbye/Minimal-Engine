// browse.h: explorador de archivos (teclado y mouse) y barra de pestanas.
#pragma once
static const Color C_BG = {12, 11, 16, 255}, C_PANEL = {34, 32, 42, 255}, C_TEXT = {236, 234, 224, 255},
                   C_DIM = {146, 140, 152, 255}, C_ACC = {255, 196, 64, 255};
static int wantTab = -1;                                   // pestana pedida con el mouse

static Rectangle tabRect(int i) { return {GetScreenWidth() - 570.0f + i * 112, 4, 108, 28}; }
static bool overTabs(Vector2 m) { return m.y < 36 && m.x >= tabRect(0).x; }
static void drawTabs(int tab) {
    const char *names[] = {"F1 NIVEL", "F2 CODIGO", "F3 LOG", "F4 3D", "F5 CORRER"};
    for (int i = 0; i < 5; i++) {
        Rectangle r = tabRect(i);
        bool hover = CheckCollisionPointRec(GetMousePosition(), r);
        DrawRectangleRec(r, i == tab ? C_ACC : hover ? C_DIM : C_PANEL);
        DrawText(names[i], (int)r.x + 8, (int)r.y + 9, 10, i == tab ? C_BG : C_TEXT);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) wantTab = i;
    }
}

// Bloquea hasta elegir un archivo. Devuelve "" si se cancela.
static std::string browse(const char *title, const char *exts, const char *startDir) {
    namespace fs = std::filesystem;
    static std::map<std::string, fs::path> last;
    std::error_code ec;
    const fs::path root = fs::current_path();
    fs::path dir = last.count(exts) ? last[exts] : fs::is_directory(startDir, ec) ? root / startDir : root;
    std::vector<fs::path> items;
    int sel = 0, top = 0, lastClick = -1;
    double clickTime = 0;
    bool reload = true, hidden = false;
    Texture2D preview = {0};
    std::string previewPath, result;
    for (bool done = false; !done;) {
        if (reload) {
            items = {dir.parent_path()};
            std::vector<fs::path> dirs, files;
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                if (!hidden && it->path().filename().string()[0] == '.') continue;
                std::error_code e2;
                if (it->is_directory(e2)) dirs.push_back(it->path());
                else if (IsFileExtension(it->path().string().c_str(), exts)) files.push_back(it->path());
            }
            std::sort(dirs.begin(), dirs.end());
            std::sort(files.begin(), files.end());
            items.insert(items.end(), dirs.begin(), dirs.end());
            items.insert(items.end(), files.begin(), files.end());
            sel = top = 0;
            reload = false;
        }
        int n = (int)items.size(), W = GetScreenWidth(), H = GetScreenHeight(), rows = std::max(1, (H - 130) / 26);
        if (key(KEY_DOWN)) sel++;
        if (key(KEY_UP)) sel--;
        if (key(KEY_PAGE_DOWN)) sel += rows;
        if (key(KEY_PAGE_UP)) sel -= rows;
        sel = std::max(0, std::min(sel - (int)GetMouseWheelMove() * 3, n - 1));
        top = std::max(0, std::max(std::min(top, sel), sel - rows + 1));
        bool open = IsKeyPressed(KEY_ENTER);
        Vector2 m = GetMousePosition();
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && m.x > 180 && m.x < W - 260 && m.y >= 76) {
            int i = top + (int)(m.y - 76) / 26;
            if (i < n && i < top + rows) {
                open = i == lastClick && GetTime() - clickTime < 0.4;      // doble clic
                sel = lastClick = i;
                clickTime = GetTime();
            }
        }
        const char *home = std::getenv("HOME");
        const char *labels[] = {"Proyecto", "Levels", "Textures", "Models", "scripts", "Inicio"};
        const fs::path places[] = {root, root / "Levels", root / "Textures", root / "Models", root / "scripts",
                                   fs::path(home ? home : "/")};
        for (int i = 0; i < 6; i++) {
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, {10, 76.0f + i * 30, 160, 26}) &&
                fs::is_directory(places[i], ec)) { dir = places[i]; reload = true; }
        }
        if (IsKeyPressed(KEY_BACKSPACE)) { dir = dir.parent_path(); reload = true; }
        if (IsKeyPressed(KEY_H)) { hidden = !hidden; reload = true; }
        if (IsKeyPressed(KEY_N) && (std::string(exts) == ".txt" || std::string(exts) == ".lua")) {
            int i = 1;
            while (fs::exists(dir / TextFormat("nuevo_%d%s", i, exts), ec)) i++;
            result = (dir / TextFormat("nuevo_%d%s", i, exts)).string();
            done = true;
        }
        if (open && !reload) {
            if (sel == 0 || fs::is_directory(items[sel], ec)) { dir = items[sel]; reload = true; }
            else { result = items[sel].string(); done = true; }
        }
        if (IsKeyPressed(KEY_ESCAPE) || WindowShouldClose()) done = true;

        std::string cur = !reload && sel > 0 ? items[sel].string() : "";
        if (cur != previewPath) {
            if (preview.id) UnloadTexture(preview);
            preview = {0};
            previewPath = cur;
            if (IsFileExtension(cur.c_str(), ".png;.jpg")) preview = LoadTexture(cur.c_str());
        }
        BeginDrawing();
        ClearBackground(C_BG);
        DrawText(title, 10, 10, 30, C_ACC);
        DrawText(dir.string().c_str(), 10, 50, 10, C_DIM);
        for (int i = 0; i < 6; i++) {
            DrawRectangle(10, 76 + i * 30, 160, 26, C_PANEL);
            DrawText(labels[i], 18, 84 + i * 30, 10, C_TEXT);
        }
        for (int i = top; !reload && i < n && i < top + rows; i++) {
            int y = 76 + (i - top) * 26;
            bool isDir = i == 0 || fs::is_directory(items[i], ec);
            if (i == sel) DrawRectangle(180, y, W - 440, 24, C_PANEL);
            DrawText(i == 0 ? ".. (subir)" : TextFormat("%s%s", items[i].filename().string().c_str(), isDir ? "/" : ""),
                     190, y + 2, 20, i == sel ? C_ACC : isDir ? C_DIM : C_TEXT);
        }
        if (preview.id) {
            float s = std::min(230.0f / preview.width, 230.0f / preview.height);
            DrawTextureEx(preview, {W - 245.0f, 76}, 0, s, WHITE);
        }
        DrawText("Flechas/clic: elegir  Enter/doble clic: abrir  Retroceso: subir  H: ocultos  N: nuevo  Esc: cancelar",
                 10, H - 20, 10, C_DIM);
        EndDrawing();
    }
    if (preview.id) UnloadTexture(preview);
    if (result.empty()) return "";
    last[exts] = dir;
    fs::path rel = fs::relative(result, root, ec);
    return ec || rel.empty() ? result : rel.string();
}
