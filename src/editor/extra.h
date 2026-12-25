// extra.h: lo que venia de la version web: codigo, runtime, director, tareas, canvas y globos.
#pragma once

// ---------- documentos de codigo (equivale a monaco.js) ----------
static float codeSize = 15;
static bool codeWrap = false, codeMap = false, codeLight = false;

static const TextEditor::Language *languageFor(const fs::path &p) {
    const std::string e = p.extension().string();
    if (e == ".lua") return TextEditorLua::getDefinition();
    if (e == ".c") return TextEditorC::getDefinition();
    if (e == ".cpp" || e == ".cc" || e == ".h" || e == ".hpp") return TextEditorCpp::getDefinition();
    if (e == ".glsl" || e == ".vs" || e == ".fs" || e == ".vert" || e == ".frag") return TextEditorGlsl::getDefinition();
    if (e == ".json") return TextEditorJson::getDefinition();
    if (e == ".py") return TextEditorPython::getDefinition();
    return nullptr;
}

struct Doc {
    std::string path;
    TextEditor ed;
    size_t saved = 0;

    bool isDirty() const { return !path.empty() && ed.GetUndoIndex() != saved; }
    void close() { path.clear(); ed.SetText(""); saved = ed.GetUndoIndex(); }
    bool save() {                                    // true si no queda nada pendiente
        if (!isDirty()) return true;
        std::ofstream out(path);
        out << ed.GetText();
        out.flush();
        if (!out) return false;
        saved = ed.GetUndoIndex();
        return true;
    }
    bool open(const std::string &p) {
        if (!save()) return false;
        std::ifstream in(p);
        if (!in) return false;                       // sin permiso o no existe: no abrir en blanco
        std::stringstream s;
        s << in.rdbuf();
        path = p;
        ed.SetText(s.str());
        ed.SetLanguage(languageFor(p));
        saved = ed.GetUndoIndex();
        return true;
    }
    void render(const char *id, ImVec2 size = {0, 0}) {
        ed.SetWordWrapEnabled(codeWrap);
        ed.SetShowMiniMapEnabled(codeMap);
        ed.SetPalette(codeLight ? TextEditor::GetLightPalette() : TextEditor::GetDarkPalette());
        ImGui::PushFont(monoFont, codeSize);
        ed.Render(id, size);
        ImGui::PopFont();
    }
};

static void codeToolbar() {
    ImGui::Checkbox("Wrap", &codeWrap);
    ImGui::SameLine();
    ImGui::Checkbox("Minimapa", &codeMap);
    ImGui::SameLine();
    ImGui::Checkbox("Claro", &codeLight);
    ImGui::SameLine();
    if (ImGui::Button("A-")) codeSize = std::max(9.0f, codeSize - 1);
    ImGui::SameLine();
    if (ImGui::Button("A+")) codeSize = std::min(28.0f, codeSize + 1);
}

// ---------- runtime C++ por WebSocket (equivale a bridge.js) ----------
namespace runtime {
static std::string phase = "BUILD_UP";
#ifndef _WIN32
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static int fd = -1;
static bool open = false;
static std::string buf;
static double retryAt = 0;

static void drop() {
    if (fd >= 0) ::close(fd);
    fd = -1;
    open = false;
    buf.clear();
}
static void frame(int opcode, const std::string &data) {     // cliente -> servidor: mascara obligatoria (aqui 0)
    std::string f(1, (char)(0x80 | opcode));
    if (data.size() < 126) f += (char)(0x80 | data.size());
    else { f += (char)(0x80 | 126); f += (char)(data.size() >> 8); f += (char)(data.size() & 255); }
    f.append(4, '\0');
    f += data;
    if (::send(fd, f.data(), f.size(), MSG_NOSIGNAL) != (ssize_t)f.size()) drop();
}
static bool send(const std::string &json) {
    if (!open || json.size() > 65535) return false;
    frame(1, json);
    return open;
}
static void connect() {
    fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return;
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(9001);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, (sockaddr *)&a, sizeof a) != 0) { drop(); return; }
    const std::string hello = "GET / HTTP/1.1\r\nHost: 127.0.0.1:9001\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                              "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (::send(fd, hello.data(), hello.size(), MSG_NOSIGNAL) != (ssize_t)hello.size()) { drop(); return; }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
}
static void poll() {                                          // una vez por cuadro
    if (fd < 0) {
        if (GetTime() < retryAt) return;
        retryAt = GetTime() + 3;
        connect();
        return;
    }
    char chunk[4096];
    ssize_t n;
    while ((n = ::recv(fd, chunk, sizeof chunk, 0)) > 0 && buf.size() < (1 << 20)) buf.append(chunk, n);
    const bool closed = n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK);
    if (!open) {
        const size_t end = buf.find("\r\n\r\n");
        if (end == std::string::npos) { if (closed) drop(); return; }
        if (buf.compare(0, 12, "HTTP/1.1 101") != 0) { drop(); return; }
        buf.erase(0, end + 4);
        open = true;
    }
    while (fd >= 0 && buf.size() >= 2) {
        const int opcode = buf[0] & 0x0F;
        size_t len = buf[1] & 0x7F, head = 2;
        if (len == 126) {
            if (buf.size() < 4) break;
            len = ((unsigned char)buf[2] << 8) | (unsigned char)buf[3];
            head = 4;
        } else if (len == 127 || (buf[1] & 0x80)) { drop(); break; }   // enorme o enmascarado: no esperado
        if (buf.size() < head + len) break;
        const std::string msg = buf.substr(head, len);
        buf.erase(0, head + len);
        if (opcode == 8) drop();
        else if (opcode == 9) frame(10, msg);
        else if (opcode == 1 && msg.find("director_phase") != std::string::npos) {
            size_t k = msg.find("\"phase\"");
            if (k == std::string::npos) continue;
            const size_t a = msg.find('"', msg.find(':', k)), b = msg.find('"', a + 1);
            if (a != std::string::npos && b != std::string::npos) phase = msg.substr(a + 1, b - a - 1);
        }
    }
    if (closed) drop();
}
static bool connected() { return open; }
#else
static void poll() {}
static bool send(const std::string &) { return false; }
static bool connected() { return false; }
#endif
}

// ---------- tareas (mismo archivo que la version web) ----------
struct Task { std::string text; bool done; };
static std::vector<Task> tasks;
static const char *TASKS_FILE = "Configs/dev_tasks.json";

static std::string jsonString(const std::string &s, size_t &i) {   // i apunta a la comilla inicial
    std::string out;
    for (i++; i < s.size() && s[i] != '"'; i++) {
        if (s[i] != '\\' || i + 1 >= s.size()) { out += s[i]; continue; }
        const char c = s[++i];
        if (c == 'n') out += '\n';
        else if (c == 't') out += '\t';
        else if (c == 'u' && i + 4 < s.size()) {
            int len = 0;
            const char *u = CodepointToUTF8((int)std::strtol(s.substr(i + 1, 4).c_str(), nullptr, 16), &len);
            out.append(u, len);
            i += 4;
        } else out += c;
    }
    return out;
}
static std::string jsonEscape(const std::string &s) {
    std::string out;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c < 32) out += TextFormat("\\u%04x", c);
        else out += c;
    }
    return out;
}
static void loadTasks() {
    tasks = {{"Conectar modelos .glb e instancing", false}, {"Integrar AI Director en C++ + Lua", false}};
    std::ifstream in(TASKS_FILE);
    if (!in) return;
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string s = ss.str();
    if (s.find('[') == std::string::npos) return;
    tasks.clear();
    Task t = {"", false};
    std::string key;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '"') {
            const std::string v = jsonString(s, i);
            const size_t next = s.find_first_not_of(" \t\r\n", i + 1);
            if (next != std::string::npos && s[next] == ':') key = v;
            else if (key == "text") t.text = v;
        } else if (key == "done" && s.compare(i, 4, "true") == 0) t.done = true;
        else if (s[i] == '{') t = {"", false};
        else if (s[i] == '}' && !t.text.empty()) { tasks.push_back(t); t = {"", false}; }
    }
}
static bool saveTasks() {
    std::error_code ec;
    fs::create_directories(fs::path(TASKS_FILE).parent_path(), ec);
    std::ofstream out(TASKS_FILE);
    out << "{\n  \"tasks\": [";
    for (size_t i = 0; i < tasks.size(); i++)
        out << (i ? "," : "") << "\n    { \"text\": \"" << jsonEscape(tasks[i].text) << "\", \"done\": " << (tasks[i].done ? "true" : "false") << " }";
    out << "\n  ]\n}\n";
    out.flush();
    return (bool)out;
}

// ---------- panel Motor: AI Director + tareas ----------
static void enginePanel(std::string &status) {
    static float peak = 0.85f;
    static int budget = 100, medium = 0;
    static std::string newTask;
    ImGui::Begin("Motor");
    ImGui::TextColored(runtime::connected() ? ImVec4(0, 0.9f, 0.2f, 1) : ImVec4(0.6f, 0.6f, 0.6f, 1),
                       runtime::connected() ? "Runtime C++ conectado" : "Runtime desconectado");
    ImGui::SeparatorText("AI Director");
    ImGui::Text("Fase: %s", runtime::phase.c_str());
    ImGui::SliderFloat("Pico", &peak, 0.1f, 1.0f, "%.2f");
    ImGui::SliderInt("Presupuesto", &budget, 20, 500);
    const char *media[] = {"vacuum", "atmosphere"};
    ImGui::Combo("Medio", &medium, media, 2);
    if (ImGui::Button("Enviar al motor"))
        status = runtime::send(TextFormat("{\"cmd\":\"configure_director\",\"peak_threshold\":%g,\"max_threat_budget\":%d,\"acoustic_medium\":\"%s\"}",
                                          peak, budget, media[medium]))
                     ? "Parametros enviados" : "Motor desconectado";
    ImGui::SeparatorText("Tareas");
    bool changed = false;
    ImGui::SetNextItemWidth(-50);
    bool enter = ImGui::InputTextWithHint("##tarea", "siguiente tarea...", &newTask, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("Add") || enter) && !newTask.empty()) { tasks.push_back({newTask, false}); newTask.clear(); changed = true; }
    for (int i = 0; i < (int)tasks.size(); i++) {
        ImGui::PushID(i);
        const bool erase = ImGui::SmallButton("x");
        ImGui::SameLine();
        changed |= ImGui::Checkbox("##hecha", &tasks[i].done);
        ImGui::SameLine();
        ImGui::TextWrapped("%s", tasks[i].text.c_str());
        ImGui::PopID();
        if (erase) { tasks.erase(tasks.begin() + i--); changed = true; }
    }
    if (changed && !saveTasks()) status = "No se pudieron guardar las tareas";
    ImGui::End();
}

// ---------- canvas de nodos (equivale a canvas.js) ----------
struct Board {
    struct Item {
        int kind;                                   // 0 nodo, 1 texto, 2 trazo
        ImVec2 pos;                                 // relativa al lienzo
        std::string text;
        ImU32 color;
        std::vector<ImVec2> points;
    };
    std::vector<Item> items;
    std::string name;
    float color[3] = {0.96f, 0.98f, 0.15f};
    int selected = -1;
    bool drawing = false, moving = false, focusName = false;

    static ImVec2 sizeOf(const Item &it) {
        const ImVec2 t = ImGui::CalcTextSize(it.text.c_str());
        return it.kind == 0 ? ImVec2(std::max(110.0f, t.x + 26), t.y + 20) : t;
    }
    void add(int kind, ImVec2 area) {
        const float off = (items.size() % 8) * 14.0f;
        items.push_back({kind, {area.x / 2 - 55 + off, area.y / 2 - 18 + off}, name.empty() ? (kind ? "Nota" : "Node") : name,
                         ImGui::ColorConvertFloat4ToU32({color[0], color[1], color[2], 1}), {}});
        selected = (int)items.size() - 1;
        name.clear();
        drawing = false;
    }
    void draw() {
        ImGui::SetNextItemWidth(140);
        if (focusName) { ImGui::SetKeyboardFocusHere(); focusName = false; }
        const bool enter = ImGui::InputTextWithHint("##nombre", "nombre", &name, ImGuiInputTextFlags_EnterReturnsTrue);
        const bool picked = selected >= 0 && selected < (int)items.size() && items[selected].kind != 2;
        ImGui::SameLine();
        const bool node = ImGui::Button("+ Nodo");
        ImGui::SameLine();
        const bool text = ImGui::Button("+ Texto");
        ImGui::SameLine();
        if ((ImGui::Button("Renombrar") || enter) && picked && !name.empty()) { items[selected].text = name; name.clear(); }
        else if (enter && !picked) add(0, {300, 200});
        ImGui::SameLine();
        ImGui::Checkbox("Dibujar", &drawing);
        ImGui::SameLine();
        ImGui::ColorEdit3("##color", color, ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        bool erase = ImGui::Button("Borrar");
        ImGui::SameLine();
        if (ImGui::Button("Limpiar")) { items.clear(); selected = -1; }

        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImVec2 area = ImGui::GetContentRegionAvail();
        area = {std::max(area.x, 80.0f), std::max(area.y, 60.0f)};
        if (node) add(0, area);
        if (text) add(1, area);
        ImGui::InvisibleButton("##lienzo", area);
        const bool hovered = ImGui::IsItemHovered(), pressed = ImGui::IsItemActivated(), held = ImGui::IsItemActive();
        const ImVec2 m = {ImGui::GetIO().MousePos.x - at.x, ImGui::GetIO().MousePos.y - at.y};
        if (pressed && drawing) {
            items.push_back({2, {0, 0}, "", ImGui::ColorConvertFloat4ToU32({color[0], color[1], color[2], 1}), {m}});
            selected = -1;
        } else if (pressed) {
            selected = -1;
            for (int i = (int)items.size() - 1; i >= 0 && selected < 0; i--) {
                const Item &it = items[i];
                if (it.kind == 2) {
                    for (const ImVec2 &p : it.points)
                        if (fabsf(p.x + it.pos.x - m.x) < 7 && fabsf(p.y + it.pos.y - m.y) < 7) selected = i;
                } else {
                    const ImVec2 s = sizeOf(it);
                    if (m.x >= it.pos.x && m.y >= it.pos.y && m.x <= it.pos.x + s.x && m.y <= it.pos.y + s.y) selected = i;
                }
            }
            moving = selected >= 0;
        }
        if (held && drawing && !items.empty() && items.back().kind == 2) {
            const ImVec2 last = items.back().points.back();
            if (last.x != m.x || last.y != m.y) items.back().points.push_back(m);
        } else if (held && moving && selected >= 0) {
            items[selected].pos.x += ImGui::GetIO().MouseDelta.x;
            items[selected].pos.y += ImGui::GetIO().MouseDelta.y;
        }
        if (!held) moving = false;
        if (hovered && ImGui::IsMouseDoubleClicked(0) && selected >= 0 && items[selected].kind != 2) {
            name = items[selected].text;
            focusName = true;
        }
        if (hovered && ImGui::IsKeyPressed(ImGuiKey_Delete) && !ImGui::GetIO().WantTextInput) erase = true;
        if (erase && selected >= 0 && selected < (int)items.size()) { items.erase(items.begin() + selected); selected = -1; }

        ImDrawList *d = ImGui::GetWindowDrawList();
        const ImVec2 end = {at.x + area.x, at.y + area.y};
        d->AddRectFilled(at, end, IM_COL32(12, 14, 18, 255));
        d->PushClipRect(at, end, true);
        for (int i = 0; i < (int)items.size(); i++) {
            const Item &it = items[i];
            const ImVec2 p = {at.x + it.pos.x, at.y + it.pos.y}, s = sizeOf(it);
            if (it.kind == 2) {
                for (size_t k = 1; k < it.points.size(); k++)
                    d->AddLine({p.x + it.points[k - 1].x, p.y + it.points[k - 1].y}, {p.x + it.points[k].x, p.y + it.points[k].y},
                               it.color, i == selected ? 4.0f : 2.0f);
                continue;
            }
            if (it.kind == 0) {
                d->AddRectFilled(p, {p.x + s.x, p.y + s.y}, it.color, 7);
                d->AddText({p.x + 13, p.y + 10}, IM_COL32(20, 21, 10, 255), it.text.c_str());
            } else d->AddText(p, it.color, it.text.c_str());
            if (i == selected) d->AddRect({p.x - 3, p.y - 3}, {p.x + s.x + 3, p.y + s.y + 3}, IM_COL32_WHITE, 7);
        }
        d->PopClipRect();
    }
};

// ---------- globos flotantes (codigo, canvas, nota) ----------
struct Globo {
    int id, kind;                                   // 0 codigo, 1 canvas, 2 nota
    std::string title, note;
    Doc doc;
    Board board;
    bool keep = true;
};
static std::vector<std::unique_ptr<Globo>> globos;

static void addGlobo(int kind) {
    static int count = 0;
    auto g = std::make_unique<Globo>();
    g->id = ++count;
    g->kind = kind;
    g->title = std::string(kind == 0 ? "Script #" : kind == 1 ? "Flow #" : "Nota #") + std::to_string(count);
    globos.push_back(std::move(g));
}
static bool globosDirty() {
    for (auto &g : globos) if (g->doc.isDirty()) return true;
    return false;
}
static std::vector<std::string> projectFiles() {   // archivos de texto, hasta 3 niveles (como list_project_files)
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(".", fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = it->path().filename().string();
        if (it->is_directory(ec)) {
            if (n == "target" || n == ".git" || n == "vendor" || n == "node_modules" || n == "src-tauri" || n == "build" || n == "third_party" || it.depth() >= 2)
                it.disable_recursion_pending();
        } else if (languageFor(it->path()) || it->path().extension() == ".cfg" || it->path().extension() == ".txt" || it->path().extension() == ".md")
            out.push_back(it->path().lexically_normal().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}
static void drawGlobos(const Doc &mainDoc, std::string &status) {
    for (auto &p : globos) {
        Globo &g = *p;
        bool stay = true;
        ImGui::SetNextWindowSize(g.kind == 2 ? ImVec2(300, 190) : g.kind == 1 ? ImVec2(620, 340) : ImVec2(520, 360), ImGuiCond_Appearing);
        ImGui::SetNextWindowPos({220.0f + (g.id % 6) * 30, 90.0f + (g.id % 6) * 26}, ImGuiCond_Appearing);
        const std::string label = g.title + (g.doc.isDirty() ? " *" : "") + "###globo" + std::to_string(g.id);
        if (ImGui::Begin(label.c_str(), &stay, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::SetNextItemWidth(160);
            ImGui::InputText("titulo", &g.title);
            if (g.kind == 0) {
                static std::vector<std::string> list;
                ImGui::SetNextItemWidth(220);
                if (ImGui::BeginCombo("##archivo", g.doc.path.empty() ? "-- archivo --" : g.doc.path.c_str())) {
                    if (ImGui::IsWindowAppearing()) list = projectFiles();
                    for (const auto &f : list)
                        if (ImGui::Selectable(f.c_str(), f == g.doc.path)) {
                            bool taken = f == mainDoc.path;          // dos copias editables se pisarian
                            for (auto &other : globos) taken |= other.get() != &g && other->doc.path == f;
                            if (taken) status = "Ese archivo ya esta abierto";
                            else if (g.doc.open(f)) g.title = fs::path(f).filename().string();
                            else status = "No se pudo abrir " + f;
                        }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                if (ImGui::Button("Copiar") && !g.doc.path.empty()) SetClipboardText(g.doc.ed.GetText().c_str());
                if (!g.doc.path.empty()) g.doc.render("##globocode");
            } else if (g.kind == 1) g.board.draw();
            else {
                ImGui::InputTextMultiline("##nota", &g.note, {-1, -ImGui::GetTextLineHeightWithSpacing()});
                ImGui::TextDisabled("%d lineas, %d bytes", (int)std::count(g.note.begin(), g.note.end(), '\n') + 1, (int)g.note.size());
            }
        }
        ImGui::End();
        if (!stay) {
            if (g.doc.save()) g.keep = false; else status = "No se pudo guardar " + g.doc.path;
        }
    }
    globos.erase(std::remove_if(globos.begin(), globos.end(), [](const auto &g) { return !g->keep; }), globos.end());
}
