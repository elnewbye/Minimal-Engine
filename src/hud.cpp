#include "hud.h"
#include <raylib.h>

    
void Hud(Body* player){
        DrawText(TextFormat("Ammo: %d", player->ammo), 15, 60, 20, BLACK);
        DrawText(TextFormat("FPS: %d", GetFPS()), 15, 20, 20, DARKGREEN);
        DrawText("+", 960, 490, 20, RED); 
}