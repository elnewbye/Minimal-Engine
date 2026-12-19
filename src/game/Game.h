#ifndef GAME_H
#define GAME_H

#include "FastCore.h"

extern fc::MemoryArena g_PersistentArena;
extern fc::MemoryArena g_FrameArena;

// Orchestrator: creates modules in order, runs one frame (input -> ship -> physics ->
// combat -> camera -> display) and shuts them down. Minimal.cpp only calls these three.
// Initializes all game subsystems in order and returns true on success.
bool Game_Init();
// Advances a single simulation and rendering frame across all subsystems.
void Game_Frame();
// Shuts down and cleans up all game subsystems in reverse order.
void Game_Shutdown();

#endif
