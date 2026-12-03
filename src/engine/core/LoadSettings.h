#ifndef LOAD_SETTINGS_H
#define LOAD_SETTINGS_H

struct SettingsTable {
    int          count   = 0;
    const char** keys    = nullptr;
    float*       floats  = nullptr;
    const char** strings = nullptr;
};

// Carga cualquier archivo de configuración en g_PersistentArena (cuenta líneas válidas y reserva exactamente N)
SettingsTable Settings_Load(const char* filePath);

// Acceso O(1) por índice (para hot-paths) o búsqueda por clave (para init)
float       Settings_GetFloat(const SettingsTable& tbl, int index, float fallback = 0.0f);
float       Settings_GetFloat(const SettingsTable& tbl, const char* key, float fallback = 0.0f);
const char* Settings_GetString(const SettingsTable& tbl, int index, const char* fallback = "");
const char* Settings_GetString(const SettingsTable& tbl, const char* key, const char* fallback = "");

#endif
