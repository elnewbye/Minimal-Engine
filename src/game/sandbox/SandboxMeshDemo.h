#ifndef SANDBOX_MESH_DEMO_H
#define SANDBOX_MESH_DEMO_H

// Demo de MeshKit: un modelo (church.obj / aaa.obj) con distintos presets de colision.
void SbMesh_Spawn();          // (re)crea el modelo activo con el preset actual
void SbMesh_ToggleModel();    // alterna church <-> aaa
void SbMesh_CyclePreset();    // siguiente preset de colision

#endif
