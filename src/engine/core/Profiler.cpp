#include "Profiler.h"
#include <raylib.h>

static bool   visible = false;
static double ms[PROF_COUNT]   = {};
static double mark[PROF_COUNT] = {};

void Profiler_Toggle()  { visible = !visible; }
bool Profiler_Visible() { return visible; }
void Profiler_Begin(ProfSection s) { mark[s] = GetTime(); }
void Profiler_End(ProfSection s)   { ms[s] = ms[s] * 0.9 + (GetTime() - mark[s]) * 1000.0 * 0.1; }

void Profiler_Draw(int budgetFps) {
    if (!visible) return;
    DrawText(TextFormat("FPS %d  (presupuesto %.1f ms)", GetFPS(), 1000.0f / (float)budgetFps), 20, 280, 20, YELLOW);
    DrawText(TextFormat("scripts  %.2f ms", ms[PROF_SCRIPT]),  20, 305, 20, YELLOW);
    DrawText(TextFormat("fisica   %.2f ms", ms[PROF_PHYSICS]), 20, 330, 20, YELLOW);
    DrawText(TextFormat("dibujo3D %.2f ms", ms[PROF_DRAW3D]),  20, 380, 20, YELLOW);
}
