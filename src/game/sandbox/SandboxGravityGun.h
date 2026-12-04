#ifndef SANDBOX_GRAVITY_GUN_H
#define SANDBOX_GRAVITY_GUN_H

#include <raylib.h>
#include <cstdint>

// "Pistola de gravedad": agarrar, lanzar y soltar props; crear props y cambiar su forma.
void     SbGun_Reset();                                       // suelta todo y borra el indicador
void     SbGun_Tick(float dt);                                // temporizador del indicador de fuerza
void     SbGun_Update(Vector3 camPos, Vector3 forward);       // input (por frame)
void     SbGun_FixedStep(Vector3 camPos, Vector3 forward);    // mantiene el objeto sujeto (paso fijo)
uint32_t SbGun_Held();                                        // id del cuerpo sujeto (0 = ninguno)
void     SbGun_DrawDebug(Vector3 camPos, Vector3 forward);    // lineas del agarre / ultimo impulso

#endif
