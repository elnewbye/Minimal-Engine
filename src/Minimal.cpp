// Build:  make
// Run:    make run
// Debug:  make DEBUG=1    (SAN=1 for sanitizers)
// Compat: make ISA=baseline
// Info:   make info       (clean / distclean / jolt)

#include "Game.h"
#include <raylib.h>

// Initializes the game, runs the main window loop, and shuts down cleanly.
int main() {
    if (!Game_Init()) return 1;
    while (!WindowShouldClose()) Game_Frame();
    Game_Shutdown();
    return 0;
}
