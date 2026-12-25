// retro.h: terminal PTY (equivale a terminal_start/write/resize de lib.rs) y estetica retro.
#pragma once
#include <pty.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>

namespace retro {

static bool scanlines = true;

// ---------- terminal ----------
static int fd = -1;
static pid_t pid = -1;
static std::vector<std::string> lines = {""};
static size_t col = 0;
static std::string pending, startedIn;

static void stop() {
    if (fd >= 0) close(fd);
    if (pid > 0) { kill(pid, SIGHUP); kill(pid, SIGKILL); waitpid(pid, nullptr, 0); }
    fd = -1;
    pid = -1;
}
static void start() {
    stop();
    lines = {""};
    col = 0;
    pending.clear();
    startedIn = std::filesystem::current_path().string();
    pid = forkpty(&fd, nullptr, nullptr, nullptr);
    if (pid == 0) {
        setenv("TERM", "dumb", 1);
        setenv("PS1", "\\W $ ", 1);
        execl("/bin/bash", "bash", "--norc", "-i", (char *)nullptr);
        _exit(127);
    }
    if (pid < 0) { fd = -1; lines = {"No se pudo abrir la terminal"}; return; }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
}
static void send(const std::string &s) {
    if (fd >= 0 && write(fd, s.data(), s.size()) < 0) {}
}
// Interpreta lo basico: \r, \n, \b, borrar linea y pantalla. El resto de secuencias se descarta.
static void feed() {
    size_t i = 0;
    while (i < pending.size()) {
        unsigned char c = pending[i];
        if (c == 27) {
            if (i + 1 >= pending.size()) break;
            size_t j = i + 2;
            if (pending[i + 1] == '[') {
                while (j < pending.size() && (pending[j] < '@' || pending[j] > '~')) j++;
                if (j >= pending.size()) break;
                if (pending[j] == 'K') lines.back().erase(std::min(col, lines.back().size()));
                if (pending[j] == 'J') { lines = {""}; col = 0; }
                if (pending[j] == 'C') col++;
                j++;
            } else if (pending[i + 1] == ']') {
                while (j < pending.size() && pending[j] != 7) j++;
                if (j >= pending.size()) break;
                j++;
            }
            i = j;
            continue;
        }
        if (c == '\n') { lines.push_back(""); col = 0; }
        else if (c == '\r') col = 0;
        else if (c == '\b') col = col ? col - 1 : 0;
        else if (c >= 32 || c == '\t') {
            std::string &l = lines.back();
            if (col >= l.size()) { l.resize(col, ' '); l += (char)c; } else l[col] = (char)c;
            col++;
        }
        i++;
    }
    pending.erase(0, i);
    if (lines.size() > 1000) lines.erase(lines.begin(), lines.end() - 1000);
}
static void terminal() {
    if (fd >= 0 && startedIn != std::filesystem::current_path().string()) start();   // cambio de proyecto
    char buf[4096];
    for (int k = 0; fd >= 0 && k < 16; k++) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n <= 0) break;
        pending.append(buf, n);
    }
    feed();
    if (ImGui::Begin("Terminal")) {
        if (fd < 0) start();
        if (ImGui::SmallButton("Reiniciar")) start();
        ImGui::SameLine();
        ImGui::TextDisabled("bash: clic dentro y escribe. Ctrl+C corta, Ctrl+Shift+V pega.");
        ImGui::PushFont(monoFont, 16.0f);
        ImGui::BeginChild("tty", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoNav);
        ImGuiIO &io = ImGui::GetIO();
        bool typed = false;
        if (ImGui::IsWindowFocused()) {
            if (io.KeyCtrl && io.KeyShift) {
                if (ImGui::IsKeyPressed(ImGuiKey_V) && ImGui::GetClipboardText()) { send(ImGui::GetClipboardText()); typed = true; }
            } else if (io.KeyCtrl) {
                for (ImGuiKey k : {ImGuiKey_C, ImGuiKey_D, ImGuiKey_L, ImGuiKey_U, ImGuiKey_A, ImGuiKey_E, ImGuiKey_R})
                    if (ImGui::IsKeyPressed(k)) { send(std::string(1, (char)(k - ImGuiKey_A + 1))); typed = true; }
            } else {
                for (ImWchar c : io.InputQueueCharacters) {
                    char u[5] = {0};
                    ImTextCharToUtf8(u, c);
                    send(u);
                    typed = true;
                }
            }
            const std::pair<ImGuiKey, const char *> keys[] = {
                {ImGuiKey_Enter, "\r"}, {ImGuiKey_KeypadEnter, "\r"}, {ImGuiKey_Backspace, "\x7f"}, {ImGuiKey_Tab, "\t"},
                {ImGuiKey_UpArrow, "\x1b[A"}, {ImGuiKey_DownArrow, "\x1b[B"}, {ImGuiKey_RightArrow, "\x1b[C"}, {ImGuiKey_LeftArrow, "\x1b[D"}};
            for (const auto &k : keys) if (ImGui::IsKeyPressed(k.first)) { send(k.second); typed = true; }
        }
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(110, 214, 120, 255));
        const bool bottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20;
        ImGuiListClipper clip;
        clip.Begin((int)lines.size());
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                ImGui::TextUnformatted(lines[i].c_str());
                if (i + 1 == (int)lines.size() && fmodf((float)ImGui::GetTime(), 1.0f) < 0.6f) {   // cursor
                    const float x = at.x + ImGui::CalcTextSize(lines[i].substr(0, col).c_str()).x;
                    ImGui::GetWindowDrawList()->AddRectFilled({x, at.y}, {x + 7, at.y + ImGui::GetFontSize()}, IM_COL32(255, 196, 64, 200));
                }
            }
        ImGui::PopStyleColor();
        if (typed || bottom) ImGui::SetScrollHereY(1);
        ImGui::EndChild();
        ImGui::PopFont();
    }
    ImGui::End();
}

// ---------- estetica ----------
static void style() {
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = s.FrameRounding = s.TabRounding = s.ScrollbarRounding = s.GrabRounding = s.PopupRounding = s.ChildRounding = 0;
    s.WindowBorderSize = s.FrameBorderSize = s.PopupBorderSize = 2;
    s.TabBarOverlineSize = 3;
    s.ScrollbarSize = 14;
    s.FramePadding = {8, 4};
    s.ItemSpacing = {8, 6};
    s.AntiAliasedLines = s.AntiAliasedFill = false;          // bordes duros
}
static void overlay() {
    if (!scanlines) return;
    ImDrawList *d = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    for (float y = 0; y < size.y; y += 3) d->AddRectFilled({0, y}, {size.x, y + 1}, IM_COL32(0, 0, 0, 55));
}

} // namespace retro
