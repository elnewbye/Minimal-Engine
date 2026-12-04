#ifndef SANDBOX_DEBUG_H
#define SANDBOX_DEBUG_H

#include <raylib.h>

// Dibujo de depuracion de colisiones (hitboxes, centro de masa, ejes, pistola de gravedad).
void SbDebug_Toggle();
bool SbDebug_Enabled();
void SbDebug_Draw(Vector3 camPos, Vector3 forward);   // no hace nada si esta apagado

#endif
