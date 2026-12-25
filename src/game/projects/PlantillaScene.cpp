// Plantilla: copia este archivo, cambia el id/titulo y ya sale en el menu.
#include "../SceneRegistry.h"

namespace {

Camera s_cam;

bool OnStart() {
    s_cam = { { 6, 4, 6 }, { 0, 1, 0 }, { 0, 1, 0 }, 70.0f, CAMERA_PERSPECTIVE };
    DisableCursor();
    return true;
}

void OnFrame(float) { UpdateCamera(&s_cam, CAMERA_FREE); }

void OnRender3D(const Camera &) {
    DrawGrid(20, 1.0f);
    DrawCube({ 0, 0.5f, 0 }, 1, 1, 1, ORANGE);
}

const Camera &GetCam() { return s_cam; }

const Scene *Get() {
    static Scene scene;
    scene.name       = "plantilla";
    scene.onStart    = OnStart;
    scene.onFrame    = OnFrame;
    scene.onRender3D = OnRender3D;
    scene.getCamera  = GetCam;
    return &scene;
}

SceneRegistrar s_register("plantilla", "Plantilla vacia", Get);

} // namespace
