#ifndef COLLISIONS_H
#define COLLISIONS_H
#include <raylib.h>
#include <cmath>       
#include <raymath.h>   
#include "LevelLoader.h"

typedef struct {
    Vector3 position;
    Vector3 velocity;
    Vector3 dir;
    bool isGrounded;
    bool isJumping; 		//this is the "Player"
    float stamina;
    Vector2 sensitivity;
    Vector2 lookRotation;
    float headTimer;
    float walkLerp;
    float headLerp;
    Vector2 lean;
    int FPS;
    int ammo;
    double cooldown;
} Body;

extern LevelLoader level;

void ResolveCollisions(Body* player, float delta);

#endif