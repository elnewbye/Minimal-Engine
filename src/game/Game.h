#ifndef GAME_H
#define GAME_H

#include "FastCore.h"

extern fc::MemoryArena g_PersistentArena;
extern fc::MemoryArena g_FrameArena;

// Orquestador: crea los módulos en orden, corre un frame (input -> nave -> físicas ->
// combate -> cámara -> pantalla) y los apaga. Minimal.cpp solo llama a estas tres.
// Initializes all game subsystems in order and returns true on success.
bool Game_Init();
// Advances a single simulation and rendering frame across all subsystems.
void Game_Frame();
// Shuts down and cleans up all game subsystems in reverse order.
void Game_Shutdown();

#endif
