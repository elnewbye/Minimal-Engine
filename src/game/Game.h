#ifndef GAME_H
#define GAME_H

#include "FastCore.h"

extern fc::MemoryArena g_PersistentArena;
extern fc::MemoryArena g_FrameArena;

// Orquestador: crea los módulos en orden, corre un frame (input -> nave -> físicas ->
// combate -> cámara -> pantalla) y los apaga. Minimal.cpp solo llama a estas tres.
bool Game_Init();
void Game_Frame();
void Game_Shutdown();

#endif
