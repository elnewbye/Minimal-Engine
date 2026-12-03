#include "LoadSettings.h"
#include "Game.h"
#include <raylib.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>

static char* Trim(char* s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char* end = s + strlen(s);
    while (end > s && isspace((unsigned char)*(end - 1))) *(--end) = '\0';
    return s;
}

static inline bool IsCommentOrEmpty(const char* line) {
    return line[0] == '\0' || line[0] == '#' || (line[0] == '/' && line[1] == '/');
}

static const char* ArenaStrdup(const char* src) {
    size_t len = strlen(src) + 1;
    char* dst = g_PersistentArena.PushArray<char>(len);
    if (dst) memcpy(dst, src, len);
    return dst ? dst : "";
}

SettingsTable Settings_Load(const char* filePath) {
    SettingsTable tbl{};
    FILE* f = fopen(filePath, "r");
    if (!f) {
        TraceLog(LOG_WARNING, "Settings: No se pudo abrir %s", filePath);
        return tbl;
    }

    char line[512];

    // Pasada 1: Contar cuántos parámetros válidos tiene el archivo
    int count = 0;
    while (fgets(line, sizeof(line), f)) {
        if (!IsCommentOrEmpty(Trim(line))) count++;
    }
    if (count == 0) {
        fclose(f);
        return tbl;
    }

    // Reservar exactamente N espacios en g_PersistentArena
    tbl.count   = count;
    tbl.keys    = g_PersistentArena.PushArray<const char*>(count);
    tbl.floats  = g_PersistentArena.PushArray<float>(count);
    tbl.strings = g_PersistentArena.PushArray<const char*>(count);

    // Pasada 2: Parsear y asignar cada parámetro
    rewind(f);
    int i = 0;
    while (fgets(line, sizeof(line), f) && i < count) {
        char* p = Trim(line);
        if (IsCommentOrEmpty(p)) continue;

        char* eq = strchr(p, '=');
        if (eq) {
            *eq = '\0';
            tbl.keys[i] = ArenaStrdup(Trim(p));
            p = Trim(eq + 1);
        } else {
            tbl.keys[i] = "";
        }

        char* endNum = nullptr;
        float val = strtof(p, &endNum);
        tbl.floats[i]  = (endNum != p) ? val : 0.0f;
        tbl.strings[i] = ArenaStrdup(p);
        i++;
    }

    fclose(f);
    TraceLog(LOG_INFO, "Settings: Cargados %d parametros desde %s", tbl.count, filePath);
    return tbl;
}

float Settings_GetFloat(const SettingsTable& tbl, int index, float fallback) {
    return (index >= 0 && index < tbl.count) ? tbl.floats[index] : fallback;
}

float Settings_GetFloat(const SettingsTable& tbl, const char* key, float fallback) {
    for (int i = 0; i < tbl.count; i++) {
        if (tbl.keys[i][0] != '\0' && strcmp(tbl.keys[i], key) == 0) {
            return tbl.floats[i];
        }
    }
    return fallback;
}

const char* Settings_GetString(const SettingsTable& tbl, int index, const char* fallback) {
    return (index >= 0 && index < tbl.count) ? tbl.strings[index] : fallback;
}

const char* Settings_GetString(const SettingsTable& tbl, const char* key, const char* fallback) {
    for (int i = 0; i < tbl.count; i++) {
        if (tbl.keys[i][0] != '\0' && strcmp(tbl.keys[i], key) == 0) {
            return tbl.strings[i];
        }
    }
    return fallback;
}
