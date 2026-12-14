#ifndef PROFILER_H
#define PROFILER_H

// (F3) Time in ms of every process
enum ProfSection { PROF_SCRIPT, PROF_PHYSICS, PROF_COMBAT, PROF_DRAW3D, PROF_COUNT };

// Toggles the visibility of the profiler overlay.
void Profiler_Toggle();
// Returns whether the profiler overlay is currently visible.
bool Profiler_Visible();
// Starts timing the specified profiling section.
void Profiler_Begin(ProfSection s);
// Stops timing the specified profiling section and records its elapsed time.
void Profiler_End(ProfSection s);
// Draws FPS and profiling metrics against the target FPS budget.
void Profiler_Draw(int budgetFps);   // Draws fps and some other stuff

#endif
