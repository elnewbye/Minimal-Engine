#ifndef SANDBOX_PLAYER_H
#define SANDBOX_PLAYER_H

#include <raylib.h>
#include <cstdint>

// Jugador en primera persona: camara, mirada, movimiento (via ActorKit) y cuerpo fisico.
void            SbPlayer_InitCamera();     // posicion/FOV iniciales
void            SbPlayer_Spawn();          // cuerpo capsula + actor del jugador
void            SbPlayer_SetPosition(Vector3 pos); // teletransporte (fisica + actor + camara)
void            SbPlayer_Update();         // input -> mirada/movimiento -> camara (1 vez por frame)
void            SbPlayer_ClearJump();      // consumir el salto encolado (tras ActorKit_UpdateAll)
void            SbPlayer_Reset();          // olvidar ids (al apagar)

void            SbPlayer_SetCanJump(bool canJump);
bool            SbPlayer_CanJump();

const Camera   &SbPlayer_Camera();
Vector3         SbPlayer_Forward();        // Yaw = 0 mira hacia -Z, +Yaw gira a la derecha (+X)
uint32_t        SbPlayer_BodyId();
bool            SbPlayer_IsInFrontAndNear(Vector3 p, float maxDist); // para recortar dibujo caro

bool     SbPlayer_IsRidingCylinder();
uint32_t SbPlayer_RidingBodyId();

#endif