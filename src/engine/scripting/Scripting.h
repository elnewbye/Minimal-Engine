#ifndef SCRIPTING_H
#define SCRIPTING_H

#include <raylib.h>

//----------------------------------------------------------------------------------
// Scripting con Lua: recarga automática al guardar cualquier .lua de la carpeta
// del script principal o al forzar recarga (p. ej. con F9).
//----------------------------------------------------------------------------------

void Script_Init(const char *mainScript);
void Script_Shutdown();

// Registra un float para que el script lo lea/modifique como tune.NOMBRE.
// Al recargar, todos vuelven a su valor original antes de ejecutar el script.
void Script_Tunable(const char *name, float *ptr);

// Una vez por frame: detecta cambios en los .lua (recarga automática).
void Script_Poll(float delta, bool forceReload);

// Ganchos opcionales hacia Lua
void Script_OnUpdate(float dt);
void Script_OnFire();
void Script_OnAsteroidDestroyed(float radius, Vector3 pos);
void Script_OnHit(float amount);
void Script_OnDrawHud();

#endif
