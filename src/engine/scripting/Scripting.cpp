#include "Scripting.h"
#include "Audio.h"
#include "Input.h"
#include "hud.h"
#include <raymath.h>
#include <lua.hpp>
#include <initializer_list>
#include <map>
#include <string>
#include <unordered_map>
#include <cctype>
#include <cstdlib>
#include <cstring>

//----------------------------------------------------------------------------------
// State
//----------------------------------------------------------------------------------

struct Tunable { float *ptr; float def; };

static lua_State *L = nullptr;
static std::string scriptPath, scriptDir;
static std::map<std::string, Tunable> tunables;
static long long  lastSignature = 0;
static float      watchTimer = 0.0f;
static int        hookDepth = 0;

//----------------------------------------------------------------------------------
// world.* (generic for sandbox / testbed)
//----------------------------------------------------------------------------------

// Pushes the elapsed Raylib time in seconds onto the Lua stack.
static int l_world_time(lua_State *S) {
    lua_pushnumber(S, GetTime());
    return 1;
}

static const luaL_Reg worldFuncs[] = {
    { "time", l_world_time },
    { nullptr, nullptr }
};

//----------------------------------------------------------------------------------
// input.*
//----------------------------------------------------------------------------------

// Resolves a key name string into a Raylib keyboard key code or raises a Lua error.
static int KeyFromName(lua_State *S, const char *name) {
    std::string s = name;
    for (auto &c : s) c = (char)std::toupper((unsigned char)c);

    if (s.size() == 1 && std::isalnum((unsigned char)s[0])) return s[0];
    if (s.size() >= 2 && s[0] == 'F' && std::isdigit((unsigned char)s[1])) {
        int n = std::atoi(s.c_str() + 1);
        if (n >= 1 && n <= 12) return KEY_F1 + (n - 1);
    }
    static const std::unordered_map<std::string, int> keys = {
        {"SPACE", KEY_SPACE}, {"ENTER", KEY_ENTER}, {"TAB", KEY_TAB}, {"ESCAPE", KEY_ESCAPE}, {"BACKSPACE", KEY_BACKSPACE},
        {"UP", KEY_UP}, {"DOWN", KEY_DOWN}, {"LEFT", KEY_LEFT}, {"RIGHT", KEY_RIGHT},
        {"LEFT_SHIFT", KEY_LEFT_SHIFT}, {"RIGHT_SHIFT", KEY_RIGHT_SHIFT},
        {"LEFT_CONTROL", KEY_LEFT_CONTROL}, {"RIGHT_CONTROL", KEY_RIGHT_CONTROL},
        {"LEFT_ALT", KEY_LEFT_ALT}, {"RIGHT_ALT", KEY_RIGHT_ALT}
    };
    auto it = keys.find(s);
    if (it == keys.end()) luaL_error(S, "unknown key: '%s'", name);
    return it->second;
}

// Resolves a gamepad axis name string into a Raylib axis code or raises a Lua error.
static int PadAxisFromName(lua_State *S, const char *name) {
    if (strcmp(name, "LEFT_X") == 0)        return GAMEPAD_AXIS_LEFT_X;
    if (strcmp(name, "LEFT_Y") == 0)        return GAMEPAD_AXIS_LEFT_Y;
    if (strcmp(name, "RIGHT_X") == 0)       return GAMEPAD_AXIS_RIGHT_X;
    if (strcmp(name, "RIGHT_Y") == 0)       return GAMEPAD_AXIS_RIGHT_Y;
    if (strcmp(name, "LEFT_TRIGGER") == 0)  return GAMEPAD_AXIS_LEFT_TRIGGER;
    if (strcmp(name, "RIGHT_TRIGGER") == 0) return GAMEPAD_AXIS_RIGHT_TRIGGER;
    return luaL_error(S, "unknown axis: '%s'", name);
}

// Resolves a gamepad button name string into a Raylib button code or raises a Lua error.
static int PadBtnFromName(lua_State *S, const char *name) {
    if (strcmp(name, "LEFT_FACE_UP") == 0)     return GAMEPAD_BUTTON_LEFT_FACE_UP;
    if (strcmp(name, "LEFT_FACE_DOWN") == 0)   return GAMEPAD_BUTTON_LEFT_FACE_DOWN;
    if (strcmp(name, "LEFT_FACE_LEFT") == 0)   return GAMEPAD_BUTTON_LEFT_FACE_LEFT;
    if (strcmp(name, "LEFT_FACE_RIGHT") == 0)  return GAMEPAD_BUTTON_LEFT_FACE_RIGHT;
    if (strcmp(name, "RIGHT_FACE_UP") == 0)    return GAMEPAD_BUTTON_RIGHT_FACE_UP;
    if (strcmp(name, "RIGHT_FACE_DOWN") == 0)  return GAMEPAD_BUTTON_RIGHT_FACE_DOWN;
    if (strcmp(name, "RIGHT_FACE_LEFT") == 0)  return GAMEPAD_BUTTON_RIGHT_FACE_LEFT;
    if (strcmp(name, "RIGHT_FACE_RIGHT") == 0) return GAMEPAD_BUTTON_RIGHT_FACE_RIGHT;
    if (strcmp(name, "LEFT_TRIGGER_1") == 0)   return GAMEPAD_BUTTON_LEFT_TRIGGER_1;
    if (strcmp(name, "RIGHT_TRIGGER_1") == 0)  return GAMEPAD_BUTTON_RIGHT_TRIGGER_1;
    return luaL_error(S, "unknown gamepad button: '%s'", name);
}

// Clears all defined input actions and bindings.
static int l_input_clear(lua_State *) { Input_Clear(); return 0; }
// Sets a named parameter on the input system from Lua.
static int l_input_set_param(lua_State *S) { Input_SetParam(luaL_checkstring(S, 1), (float)luaL_checknumber(S, 2)); return 0; }

// Defines a new input action in Lua and returns its action ID.
static int l_input_define(lua_State *S) {
    const char *name = luaL_checkstring(S, 1);
    const char *kind = luaL_optstring(S, 2, "hold");
    InputKind k = (strcmp(kind, "press") == 0) ? INPUT_PRESS : (strcmp(kind, "axis") == 0) ? INPUT_AXIS : INPUT_HOLD;
    lua_pushinteger(S, Input_Define(name, k));
    return 1;
}

// Binds positive and optional negative keyboard keys to a named input action.
static int l_input_bind_key(lua_State *S) {
    int id  = Input_Find(luaL_checkstring(S, 1));
    int pos = KeyFromName(S, luaL_checkstring(S, 2));
    int neg = lua_isnoneornil(S, 3) ? 0 : KeyFromName(S, luaL_checkstring(S, 3));
    Input_BindKey(id, pos, neg);
    return 0;
}

// Binds positive and optional negative mouse buttons to a named input action.
static int l_input_bind_mouse(lua_State *S) {
    int id  = Input_Find(luaL_checkstring(S, 1));
    int pos = (int)luaL_checkinteger(S, 2);
    int neg = (int)luaL_optinteger(S, 3, -1);
    Input_BindMouse(id, pos, neg);
    return 0;
}

// Binds a gamepad axis with scale and trigger flag to a named input action.
static int l_input_bind_pad_axis(lua_State *S) {
    int id    = Input_Find(luaL_checkstring(S, 1));
    int axis  = PadAxisFromName(S, luaL_checkstring(S, 2));
    float sc  = (float)luaL_optnumber(S, 3, 1.0);
    bool trig = lua_toboolean(S, 4);
    Input_BindPadAxis(id, axis, sc, trig);
    return 0;
}

// Binds positive and optional negative gamepad buttons to a named input action.
static int l_input_bind_pad_btn(lua_State *S) {
    int id  = Input_Find(luaL_checkstring(S, 1));
    int pos = PadBtnFromName(S, luaL_checkstring(S, 2));
    int neg = lua_isnoneornil(S, 3) ? -1 : PadBtnFromName(S, luaL_checkstring(S, 3));
    Input_BindPadButton(id, pos, neg);
    return 0;
}

// Pushes the current axis value for a named input action onto the Lua stack.
static int l_input_axis(lua_State *S)        { lua_pushnumber(S, Input_Axis(luaL_checkstring(S, 1))); return 1; }
// Pushes whether a named input action is currently held down onto the Lua stack.
static int l_input_down(lua_State *S)        { lua_pushboolean(S, Input_Down(luaL_checkstring(S, 1))); return 1; }
// Pushes whether a named input action was pressed this frame onto the Lua stack.
static int l_input_pressed(lua_State *S)     { lua_pushboolean(S, Input_Pressed(luaL_checkstring(S, 1))); return 1; }
// Pushes the frame's mouse delta x and y onto the Lua stack.
static int l_input_mouse_delta(lua_State *S) { Vector2 d = Input_MouseDelta(); lua_pushnumber(S, d.x); lua_pushnumber(S, d.y); return 2; }

// Saves input bindings to a config file and pushes the result boolean.
static int l_input_save(lua_State *S) {
    const char *path = luaL_optstring(S, 1, "Configs/input.cfg");
    lua_pushboolean(S, Input_Save(path));
    return 1;
}

// Loads input bindings from a config file and pushes the result boolean.
static int l_input_load(lua_State *S) {
    const char *path = luaL_optstring(S, 1, "Configs/input.cfg");
    lua_pushboolean(S, Input_Load(path));
    return 1;
}

// Pushes whether a named keyboard key is currently held down.
static int l_input_key_down(lua_State *S)      { lua_pushboolean(S, IsKeyDown(KeyFromName(S, luaL_checkstring(S, 1)))); return 1; }
// Pushes whether a named keyboard key was pressed this frame.
static int l_input_key_pressed(lua_State *S)   { lua_pushboolean(S, IsKeyPressed(KeyFromName(S, luaL_checkstring(S, 1)))); return 1; }
// Pushes whether a mouse button index is currently held down.
static int l_input_mouse_down(lua_State *S)    { lua_pushboolean(S, IsMouseButtonDown((int)luaL_checkinteger(S, 1))); return 1; }
// Pushes whether a mouse button index was pressed this frame.
static int l_input_mouse_pressed(lua_State *S) { lua_pushboolean(S, IsMouseButtonPressed((int)luaL_checkinteger(S, 1))); return 1; }

static const luaL_Reg inputFuncs[] = {
    { "clear", l_input_clear }, { "set_param", l_input_set_param }, { "define", l_input_define },
    { "bind_key", l_input_bind_key }, { "bind_mouse", l_input_bind_mouse },
    { "bind_pad_axis", l_input_bind_pad_axis }, { "bind_pad_btn", l_input_bind_pad_btn },
    { "axis", l_input_axis }, { "down", l_input_down }, { "pressed", l_input_pressed },
    { "mouse_delta", l_input_mouse_delta },
    { "save", l_input_save }, { "load", l_input_load },
    { "key_down", l_input_key_down }, { "key_pressed", l_input_key_pressed },
    { "mouse_down", l_input_mouse_down }, { "mouse_pressed", l_input_mouse_pressed },
    { nullptr, nullptr }
};

//----------------------------------------------------------------------------------
// draw.*
//----------------------------------------------------------------------------------

// Draws text at (x, y) with font size and optional RGBA color components from Lua.
static int l_draw_text(lua_State *S) {
    const char *text = luaL_checkstring(S, 1);
    int x = (int)luaL_checknumber(S, 2), y = (int)luaL_checknumber(S, 3), size = (int)luaL_checknumber(S, 4);
    Color c = { (unsigned char)luaL_optinteger(S, 5, 255), (unsigned char)luaL_optinteger(S, 6, 255),
                (unsigned char)luaL_optinteger(S, 7, 255), (unsigned char)luaL_optinteger(S, 8, 255) };
    DrawText(text, x, y, size, c);
    return 0;
}

// Pushes the current screen width and height onto the Lua stack.
static int l_draw_screen_size(lua_State *S) {
    lua_pushinteger(S, GetScreenWidth()); lua_pushinteger(S, GetScreenHeight());
    return 2;
}

static const luaL_Reg drawFuncs[] = {
    { "text", l_draw_text }, { "screen_size", l_draw_screen_size },
    { nullptr, nullptr }
};

//----------------------------------------------------------------------------------
// hud.*
//----------------------------------------------------------------------------------

// Finds a HUD layer ID by name and pushes it onto the Lua stack.
static int l_hud_find(lua_State *S) {
    lua_pushinteger(S, Hud_FindLayer(luaL_checkstring(S, 1)));
    return 1;
}

// Sets a named float value in the HUD system from Lua.
static int l_hud_set_float(lua_State *S) {
    Hud_SetFloat(luaL_checkstring(S, 1), (float)luaL_checknumber(S, 2));
    return 0;
}

// Sets the (x, y) offset of a HUD layer by index from Lua.
static int l_hud_set_offset(lua_State *S) {
    Hud_SetLayerOffset((int)luaL_checkinteger(S, 1),
                       (float)luaL_checknumber(S, 2),
                       (float)luaL_checknumber(S, 3));
    return 0;
}

// Sets the visibility flag of a HUD layer by index from Lua.
static int l_hud_set_visible(lua_State *S) {
    Hud_SetLayerVisible((int)luaL_checkinteger(S, 1), lua_toboolean(S, 2));
    return 0;
}

// Draws the HUD layers from Lua.
static int l_hud_draw(lua_State *) {
    Hud_Draw();
    return 0;
}

static const luaL_Reg hudFuncs[] = {
    { "find", l_hud_find }, { "set_float", l_hud_set_float },
    { "set_offset", l_hud_set_offset }, { "set_visible", l_hud_set_visible },
    { "draw", l_hud_draw },
    { nullptr, nullptr }
};

//----------------------------------------------------------------------------------
// tune.NAME
//----------------------------------------------------------------------------------

// Reads a registered tunable float by name for the tune table metatable.
static int l_tune_index(lua_State *S) {
    const char *k = luaL_checkstring(S, 2);
    auto it = tunables.find(k);
    if (it == tunables.end()) return luaL_error(S, "tune.%s does not exist (use tune_list() to see available ones)", k);
    lua_pushnumber(S, *it->second.ptr);
    return 1;
}

// Writes a new float value into a registered tunable variable from Lua.
static int l_tune_newindex(lua_State *S) {
    const char *k = luaL_checkstring(S, 2);
    auto it = tunables.find(k);
    if (it == tunables.end()) return luaL_error(S, "tune.%s does not exist (use tune_list() to see available ones)", k);
    *it->second.ptr = (float)luaL_checknumber(S, 3);
    return 0;
}

// Logs all registered tunable variables and their default values to the Raylib log.
static int l_tune_list(lua_State *) {
    for (const auto &t : tunables) TraceLog(LOG_INFO, "[lua] tune.%s = %g (default %g)", t.first.c_str(), *t.second.ptr, t.second.def);
    return 0;
}

//----------------------------------------------------------------------------------
// print -> Raylib console
//----------------------------------------------------------------------------------

// Formats Lua print arguments and logs them through Raylib TraceLog.
static int l_print(lua_State *S) {
    std::string out;
    int n = lua_gettop(S);
    for (int i = 1; i <= n; i++) {
        size_t len; const char *s = luaL_tolstring(S, i, &len);
        if (i > 1) out += "\t";
        out.append(s, len);
        lua_pop(S, 1);
    }
    TraceLog(LOG_INFO, "[lua] %s", out.c_str());
    return 0;
}

//----------------------------------------------------------------------------------
// Lua state: create, register API, load
//----------------------------------------------------------------------------------

// Registers a C function table as a global table in the current Lua state.
static void RegisterTable(const char *name, const luaL_Reg *funcs) {
    lua_newtable(L);
    luaL_setfuncs(L, funcs, 0);
    lua_setglobal(L, name);
}

// Recreates the Lua VM, opens standard/engine libraries, registers tunables, and resets tunable values.
static void NewState() {
    if (L) lua_close(L);
    L = luaL_newstate();
    hookDepth = 0;

    static const luaL_Reg libs[] = {
        { "_G", luaopen_base }, { LUA_TABLIBNAME, luaopen_table }, { LUA_STRLIBNAME, luaopen_string },
        { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 }, { nullptr, nullptr }
    };
    for (const luaL_Reg *lib = libs; lib->func; lib++) { luaL_requiref(L, lib->name, lib->func, 1); lua_pop(L, 1); }

    lua_pushcfunction(L, l_print);     lua_setglobal(L, "print");
    lua_pushcfunction(L, l_tune_list); lua_setglobal(L, "tune_list");

    RegisterTable("world", worldFuncs);
    RegisterTable("input", inputFuncs);
    RegisterTable("draw",  drawFuncs);
    RegisterTable("hud",   hudFuncs);
    Script_RegisterAudio(L);

    lua_newtable(L);
    lua_newtable(L);
    lua_pushcfunction(L, l_tune_index);    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_tune_newindex); lua_setfield(L, -2, "__newindex");
    lua_setmetatable(L, -2);
    lua_setglobal(L, "tune");

    for (auto &t : tunables) *t.second.ptr = t.second.def;
}

// Invokes a global Lua hook function with numeric arguments if present and not re-entering.
static void CallHook(const char *name, std::initializer_list<double> args) {
    if (!L || hookDepth > 0) return;
    lua_getglobal(L, name);
    if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; }
    for (double a : args) lua_pushnumber(L, a);

    hookDepth++;
    if (lua_pcall(L, (int)args.size(), 0, 0) != LUA_OK) {
        TraceLog(LOG_ERROR, "[lua] error in %s: %s", name, lua_tostring(L, -1));
        lua_pop(L, 1);
        lua_pushnil(L); lua_setglobal(L, name);
    }
    hookDepth--;
}

// Computes a change-detection signature across all .lua files in scriptDir.
static long long ScriptSignature() {
    long long sig = 0;
    const char *dir = scriptDir.empty() ? "." : scriptDir.c_str();
    FilePathList files = LoadDirectoryFilesEx(dir, ".lua", true);
    for (unsigned i = 0; i < files.count; i++) sig += (long long)GetFileModTime(files.paths[i]) + (long long)std::strlen(files.paths[i]);
    UnloadDirectoryFiles(files);
    return sig;
}

// Resets the Lua state, loads the main script file, and triggers on_load.
static void Reload() {
    NewState();
    if (!FileExists(scriptPath.c_str())) {
        TraceLog(LOG_WARNING, "[lua] %s does not exist (game continues without script)", scriptPath.c_str());
        return;
    }
    if (luaL_loadfile(L, scriptPath.c_str()) != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
        TraceLog(LOG_ERROR, "[lua] %s", lua_tostring(L, -1));
        lua_pop(L, 1);
        return;
    }
    TraceLog(LOG_INFO, "[lua] loaded %s", scriptPath.c_str());
    CallHook("on_load", {});
}

//----------------------------------------------------------------------------------
// Public API
//----------------------------------------------------------------------------------

// Initializes the scripting system with mainScript and records the initial file signature.
void Script_Init(const char *mainScript) {
    scriptPath = mainScript ? mainScript : "";
    scriptDir = GetDirectoryPath(scriptPath.c_str());
    if (scriptDir.empty()) scriptDir = ".";
    Reload();
    lastSignature = ScriptSignature();
}

// Closes the Lua state and shuts down the scripting system.
void Script_Shutdown() {
    if (L) { lua_close(L); L = nullptr; }
}

// Registers a float pointer as a hot-reloadable tunable exposed under Lua's tune table.
void Script_Tunable(const char *name, float *ptr) {
    tunables[name] = { ptr, *ptr };
}

// Polls for script file changes every 0.5s (or immediately if forced) and reloads if changed.
void Script_Poll(float delta, bool forceReload) {
    watchTimer += delta;
    if (!forceReload && watchTimer < 0.5f) return;
    watchTimer = 0.0f;

    long long sig = ScriptSignature();
    if (forceReload || sig != lastSignature) {
        lastSignature = sig;
        TraceLog(LOG_INFO, "[lua] reloading scripts...");
        Reload();
    }
}

// Calls the Lua on_update(dt) hook.
void Script_OnUpdate(float dt)                              { CallHook("on_update", { dt }); }
// Calls the Lua on_fire() hook.
void Script_OnFire()                                        { CallHook("on_fire", {}); }
// Calls the Lua on_asteroid_destroyed(radius, x, y, z) hook.
void Script_OnAsteroidDestroyed(float radius, Vector3 pos)  { CallHook("on_asteroid_destroyed", { radius, pos.x, pos.y, pos.z }); }
// Calls the Lua on_hit(amount) hook.
void Script_OnHit(float amount)                             { CallHook("on_hit", { amount }); }
// Calls the Lua on_draw_hud() hook.
void Script_OnDrawHud()                                     { CallHook("on_draw_hud", {}); }
