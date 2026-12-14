#ifndef SCRIPTING_H
#define SCRIPTING_H

#include <raylib.h>

//----------------------------------------------------------------------------------
// Lua scripting: automatic reload when saving any .lua file in the main script's
// directory or when forcing a reload (e.g., with F9).
//----------------------------------------------------------------------------------

// Initializes the Lua scripting state and loads mainScript.
void Script_Init(const char *mainScript);
// Closes the Lua state and shuts down scripting.
void Script_Shutdown();

// Registers a float so scripts can read/write it as tune.NAME; values reset to original on reload.
void Script_Tunable(const char *name, float *ptr);

// Polls once per frame for .lua file changes and triggers automatic or forced reloads.
void Script_Poll(float delta, bool forceReload);

// Optional hooks into Lua
// Calls the Lua on_update(dt) hook if defined.
void Script_OnUpdate(float dt);
// Calls the Lua on_fire() hook if defined.
void Script_OnFire();
// Calls the Lua on_asteroid_destroyed(radius, x, y, z) hook if defined.
void Script_OnAsteroidDestroyed(float radius, Vector3 pos);
// Calls the Lua on_hit(amount) hook if defined.
void Script_OnHit(float amount);
// Calls the Lua on_draw_hud() hook if defined.
void Script_OnDrawHud();

#endif
