#include "Collisions.h"
#include "LoadSettings.h"
#include <iostream>


// > Collisions ____________________

void ResolveCollisions(Body* player, float delta) { //collisions were vibe coding 100% lol
    float pRad = 0.45f;
    float pHeight = (GetBottomHeight()) + player->headLerp;
    float stepHeight = 0.45f;

    player->position.x += player->velocity.x * delta;
    player->position.z += player->velocity.z * delta;
    player->position.y += player->velocity.y * delta;

    float groundY = 0.0f;
    for (const auto& obj : level.GetWorldObjects()) {
        float maxY = obj.position.y + obj.size.y * 0.5f;
        if (player->position.x + pRad > obj.position.x - obj.size.x * 0.5f &&
            player->position.x - pRad < obj.position.x + obj.size.x * 0.5f &&
            player->position.z + pRad > obj.position.z - obj.size.z * 0.5f &&
            player->position.z - pRad < obj.position.z + obj.size.z * 0.5f &&
            player->position.y >= maxY - stepHeight - 0.2f) 
        {
            groundY = fmaxf(groundY, maxY);
        }
    }

    for (const auto& obj : level.GetWorldObjects()) {
        float minX = obj.position.x - obj.size.x * 0.5f;
        float maxX = obj.position.x + obj.size.x * 0.5f;
        float minY = obj.position.y - obj.size.y * 0.5f;
        float maxY = obj.position.y + obj.size.y * 0.5f;
        float minZ = obj.position.z - obj.size.z * 0.5f;
        float maxZ = obj.position.z + obj.size.z * 0.5f;

        if (player->position.x + pRad > minX && player->position.x - pRad < maxX &&
            player->position.z + pRad > minZ && player->position.z - pRad < maxZ &&
            player->position.y + pHeight > minY && player->position.y < maxY) 
        {
            if (maxY > player->position.y + stepHeight) {
                float pL = (player->position.x + pRad) - minX;
                float pR = maxX - (player->position.x - pRad);
                float pF = (player->position.z + pRad) - minZ;
                float pB = maxZ - (player->position.z - pRad);

                float minP = fminf(fminf(pL, pR), fminf(pF, pB));

                if (minP == pL)      player->position.x -= pL;
                else if (minP == pR) player->position.x += pR;
                else if (minP == pF) player->position.z -= pF;
                else if (minP == pB) player->position.z += pB;
            }
        }
    } // here finish the vibe coding 

    if (player->position.y < groundY) {
        player->position.y = Lerp(player->position.y, groundY, 15.0f * delta);
        if (fabs(player->position.y - groundY) < 0.001f) player->position.y = groundY;
        player->velocity.y = 0;
        player->isGrounded = true;
    } else if (player->position.y <= groundY + 0.1f) { 
        player->position.y = groundY;
        player->isGrounded = true;
        player->velocity.y = 0;
    } else {
        player->isGrounded = false;
    }

    if (player->position.y <= 0) {
        player->position.y = 0;
        player->velocity.y = 0;		
        player->isGrounded = true;
        player->isJumping = false; 
    }
}

