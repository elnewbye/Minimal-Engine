// Build:  make            
// Run:    make run        

#include "Game.h"
#include <raylib.h>

int main() {
    if (!Game_Init()) return 1;
    while (!WindowShouldClose()) Game_Frame();
    Game_Shutdown();
    return 0;
}
