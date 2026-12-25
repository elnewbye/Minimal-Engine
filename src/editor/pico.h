// pico.h: pestana de codigo Lua, pestana de log y F5 (make run).
#pragma once

static std::vector<std::string> code = {""}, scripts;
static std::vector<std::vector<std::string>> codeUndo;
static std::string codePath;
static int script = 0, cy = 0, cx = 0, top = 0;
static bool codeDirty = false;

static void listScripts() {
    namespace fs = std::filesystem;
    scripts.clear();
    for (const char *dir : {"scripts", "Scripts", "../scripts"}) {
        std::error_code ec;
        for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            if (it->path().extension() == ".lua") scripts.push_back(it->path().string());
    }
    std::sort(scripts.begin(), scripts.end());
    if (scripts.empty()) scripts.push_back("scripts/nuevo.lua");
}
static void saveCode() {
    if (!codeDirty) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(codePath).parent_path(), ec);
    std::ofstream out(codePath);
    for (auto &l : code) out << l << "\n";
    out.flush();
    if (out) codeDirty = false;
}
static void openScript(int i) {
    saveCode();
    if (codeDirty) return;                       // no se pudo guardar: no perder el texto
    script = i;
    codePath = scripts[i];
    code.clear();
    std::ifstream in(codePath);
    for (std::string l; std::getline(in, l);) code.push_back(l);
    if (code.empty()) code.push_back("");
    codeUndo.clear();
    cx = cy = top = 0;
}
static void run() {                              // flock evita dos compilaciones a la vez
    saveCode();
    std::system("flock -n editor_run.lock make run > editor_run.log 2>&1 &");
}
static void change() {
    codeUndo.push_back(code);
    if (codeUndo.size() > 200) codeUndo.erase(codeUndo.begin());
    codeDirty = true;
}
static void insert(const std::string &s) {
    for (char c : s) {
        if (c == '\r') continue;
        if (c == '\n') {
            std::string rest = code[cy].substr(cx);
            code[cy].erase(cx);
            code.insert(code.begin() + ++cy, rest);
            cx = 0;
        } else code[cy].insert(code[cy].begin() + cx++, c);
    }
}
static int step(const std::string &l, int i, int dir) {      // salta bytes UTF-8 completos
    do i += dir; while (i > 0 && i < (int)l.size() && (l[i] & 0xC0) == 0x80);
    return std::max(0, std::min(i, (int)l.size()));
}
static void drawLua(const std::string &l, int y) {
    static const std::string kw = " and break do else elseif end false for function if in local nil not or repeat return then true until while ";
    Color col = {255, 241, 232, 255};
    size_t wordEnd = 0;
    char quote = 0;
    bool comment = false;
    for (size_t i = 0, x = 0; i < l.size(); x++) {
        int bytes = 1;
        int cp = GetCodepointNext(l.c_str() + i, &bytes);
        char c = l[i];
        if (!quote && l.compare(i, 2, "--") == 0) comment = true;
        if (comment) col = {131, 118, 156, 255};
        else if (quote) { col = {0, 228, 54, 255}; if (c == quote) quote = 0; }
        else if (c == '"' || c == '\'') { quote = c; col = {0, 228, 54, 255}; }
        else if (i >= wordEnd) {
            col = {255, 241, 232, 255};
            if (isalnum((unsigned char)c) || c == '_') {
                wordEnd = i;
                while (wordEnd < l.size() && (isalnum((unsigned char)l[wordEnd]) || l[wordEnd] == '_')) wordEnd++;
                if (isdigit((unsigned char)c)) col = {41, 173, 255, 255};
                else if (kw.find(" " + l.substr(i, wordEnd - i) + " ") != std::string::npos) col = {255, 119, 168, 255};
            }
        }
        DrawTextCodepoint(GetFontDefault(), cp, {60.0f + x * 12, (float)y}, 20, col);
        i += bytes;
    }
}
static void codeTab() {
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    int rows = std::max(1, (GetScreenHeight() - 90) / 22);
    if (ctrl && IsKeyPressed(KEY_O)) {
        std::string p = browse("ABRIR SCRIPT", ".lua", "scripts");
        if (!p.empty()) { scripts.push_back(p); openScript((int)scripts.size() - 1); }
        return;
    }
    if (ctrl && IsKeyPressed(KEY_N)) {
        int i = 1;
        while (std::filesystem::exists(TextFormat("scripts/nuevo_%d.lua", i))) i++;
        scripts.push_back(TextFormat("scripts/nuevo_%d.lua", i));
        openScript((int)scripts.size() - 1);
    }
    if (ctrl && IsKeyPressed(KEY_S)) saveCode();
    if (ctrl && IsKeyPressed(KEY_Z) && !codeUndo.empty()) { code = codeUndo.back(); codeUndo.pop_back(); codeDirty = true; }
    if (ctrl && IsKeyPressed(KEY_C)) SetClipboardText(code[cy].c_str());
    cy = std::min(cy, (int)code.size() - 1);
    cx = std::min(cx, (int)code[cy].size());
    if (ctrl && IsKeyPressed(KEY_V) && GetClipboardText()) { change(); insert(GetClipboardText()); }
    for (int c; (c = GetCharPressed());) {
        int len = 0;
        const char *u = CodepointToUTF8(c, &len);
        change();
        insert(std::string(u, len));
    }
    if (key(KEY_ENTER)) {
        change();
        insert("\n" + code[cy].substr(0, std::min<size_t>(code[cy].find_first_not_of(' '), cx)));
    }
    if (key(KEY_TAB)) { change(); insert("  "); }
    if (key(KEY_BACKSPACE)) {
        if (cx > 0) { change(); int p = step(code[cy], cx, -1); code[cy].erase(p, cx - p); cx = p; }
        else if (cy > 0) { change(); cx = (int)code[cy - 1].size(); code[cy - 1] += code[cy]; code.erase(code.begin() + cy--); }
    }
    if (key(KEY_DELETE)) {
        if (cx < (int)code[cy].size()) { change(); code[cy].erase(cx, step(code[cy], cx, 1) - cx); }
        else if (cy + 1 < (int)code.size()) { change(); code[cy] += code[cy + 1]; code.erase(code.begin() + cy + 1); }
    }
    if (key(KEY_LEFT)) cx = step(code[cy], cx, -1);
    if (key(KEY_RIGHT)) cx = step(code[cy], cx, 1);
    if (key(KEY_UP)) cy--;
    if (key(KEY_DOWN)) cy++;
    if (key(KEY_PAGE_UP)) cy -= rows;
    if (key(KEY_PAGE_DOWN)) cy += rows;
    cy = std::max(0, std::min(cy - (int)GetMouseWheelMove() * 3, (int)code.size() - 1));
    if (IsKeyPressed(KEY_HOME)) cx = 0;
    if (IsKeyPressed(KEY_END)) cx = (int)code[cy].size();
    cx = std::min(cx, (int)code[cy].size());
    while (cx > 0 && cx < (int)code[cy].size() && (code[cy][cx] & 0xC0) == 0x80) cx--;
    top = std::max(0, std::max(std::min(top, cy), cy - rows + 1));

    BeginDrawing();
    ClearBackground({29, 43, 83, 255});
    for (int i = top; i < (int)code.size() && i < top + rows; i++) {
        int y = 44 + (i - top) * 22;
        DrawText(TextFormat("%3d", i + 1), 10, y, 20, {95, 87, 79, 255});
        drawLua(code[i], y);
    }
    int col = 0;
    for (int i = 0; i < cx; i = step(code[cy], i, 1)) col++;
    DrawRectangle(60 + col * 12, 44 + (cy - top) * 22, 2, 20, {255, 236, 39, 255});
    DrawText(TextFormat("%s%s", codePath.c_str(), codeDirty ? " *" : ""), 10, 10, 20, {255, 163, 0, 255});
    drawTabs(1);
    DrawText("Ctrl+O abrir  Ctrl+N nuevo  Ctrl+S guardar  Ctrl+Z/C/V",
             10, GetScreenHeight() - 20, 10, GRAY);
    EndDrawing();
}
static void logTab() {
    std::vector<std::string> lines;
    std::ifstream in("editor_run.log");
    for (std::string l; std::getline(in, l);) {
        lines.push_back(l);
        if ((int)lines.size() > (GetScreenHeight() - 70) / 18) lines.erase(lines.begin());
    }
    BeginDrawing();
    ClearBackground(BLACK);
    DrawText("LOG (make run)", 10, 10, 20, {255, 163, 0, 255});
    drawTabs(2);
    for (size_t i = 0; i < lines.size(); i++)
        DrawText(lines[i].c_str(), 10, 44 + (int)i * 18, 10, lines[i].find("error") != std::string::npos ? RED : LIGHTGRAY);
    EndDrawing();
}
