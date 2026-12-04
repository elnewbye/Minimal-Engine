#include "Profiler.h"
#include <raylib.h>

// Overlay visibility toggle and per-section timing state (smoothed ms and start marks).
static bool   visible = false;
static double ms[PROF_COUNT]   = {};
static double mark[PROF_COUNT] = {};

// Toggles the on-screen profiler overlay.
void Profiler_Toggle() { visible = !visible; }

// Returns whether the profiler overlay is currently visible.
bool Profiler_Visible() { return visible; }

// Records the start timestamp for a profiling section in seconds.
void Profiler_Begin(ProfSection s) { mark[s] = GetTime(); }

// Updates smoothed frame time (in milliseconds) using an exponential moving average.
void Profiler_End(ProfSection s) {
    ms[s] = ms[s] * 0.9 + (GetTime() - mark[s]) * 1000.0 * 0.1;
}

// Draws FPS, frame budget, and section timings when the overlay is enabled.
void Profiler_Draw(int budgetFps) {
    if (!visible) return;
    float budgetMs = (budgetFps > 0) ? (1000.0f / (float)budgetFps) : 0.0f;

    DrawText(TextFormat("FPS %d  (budget %.1f ms)", GetFPS(), budgetMs), 20, 280, 20, YELLOW);
    DrawText(TextFormat("scripts  %.2f ms", ms[PROF_SCRIPT]),  20, 305, 20, YELLOW);
    DrawText(TextFormat("physics  %.2f ms", ms[PROF_PHYSICS]), 20, 330, 20, YELLOW);
    DrawText(TextFormat("draw3D   %.2f ms", ms[PROF_DRAW3D]),  20, 380, 20, YELLOW);
}
