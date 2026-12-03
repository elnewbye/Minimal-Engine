#ifndef PROFILER_H
#define PROFILER_H

// Medidor de tiempos por sección (F3). Valores suavizados en milisegundos.
enum ProfSection { PROF_SCRIPT, PROF_PHYSICS, PROF_COMBAT, PROF_DRAW3D, PROF_COUNT };

void Profiler_Toggle();
bool Profiler_Visible();
void Profiler_Begin(ProfSection s);
void Profiler_End(ProfSection s);
void Profiler_Draw(int budgetFps);   // dibuja FPS + secciones (si está visible)

#endif
