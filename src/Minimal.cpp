// Build:  make
// Run:    make run
//         ./mEngine /ruta/al/proyecto   (abre ese proyecto)
// Debug:  make DEBUG=1    (SAN=1 for sanitizers)
// Compat: make ISA=baseline
// Info:   make info       (clean / distclean / jolt)

#include "Game.h"
#include <raylib.h>

// Initializes the game, runs the main window loop, and shuts down cleanly.
int main(int argc, char **argv) {
    // Con un argumento, el motor trabaja dentro de esa carpeta (Configs/, Levels/, etc.)
    if (argc > 1) {
        if (!DirectoryExists(argv[1])) {
            TraceLog(LOG_ERROR, "No existe la carpeta del proyecto: %s", argv[1]);
            return 1;
        }
        ChangeDirectory(argv[1]);
    } else if (!FileExists("Configs/engine.cfg")) {
        // Abierto desde otra carpeta (doble clic, zip): usar la del ejecutable.
        ChangeDirectory(GetApplicationDirectory());
    }

    if (!Game_Init()) return 1;
    while (!WindowShouldClose()) Game_Frame();
    Game_Shutdown();
    return 0;
}
