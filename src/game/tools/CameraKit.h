#ifndef CAMERA_KIT_H
#define CAMERA_KIT_H

#include "raylib.h"

enum class CameraKitMode {
    FirstPerson = 0,
    Chase,
    Orbit,
    FreeFly,
    Fixed
};

struct CamVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct CameraKitDesc {
    CameraKitMode mode        = CameraKitMode::Chase;
    float         fov         = 65.0f;
    float         smoothSpeed = 10.0f;   // 0 o muy alto = inmediato

    // Para FirstPerson y Fixed
    CamVec3       position    = { 0.0f, 3.0f, 8.0f };
    CamVec3       lookAt      = { 0.0f, 1.0f, 0.0f };
    float         eyeOffsetY  = 1.7f;

    // Para Chase y Orbit
    CamVec3       targetPos   = { 0.0f, 1.0f, 0.0f };
    CamVec3       followOffset= { 0.0f, 2.5f, 7.0f };
    float         distance    = 7.0f;
    float         minDistance = 1.5f;
    float         maxDistance = 60.0f;

    // Orientación angular (radianes) y límites
    float         yaw         = 0.0f;
    float         pitch       = 0.0f;
    float         minPitch    = -1.45f;
    float         maxPitch    = 1.45f;
    float         rotSpeed    = 2.2f;
    float         moveSpeed   = 14.0f;
};

struct CameraKitState {
    CameraKitDesc desc;
    CamVec3       curPos      = { 0.0f, 3.0f, 8.0f };
    CamVec3       curTarget   = { 0.0f, 1.0f, 0.0f };
    float         yaw         = 0.0f;
    float         pitch       = 0.0f;
    float         distance    = 7.0f;
    Camera3D      rlCam{};
};

void CameraKit_Init(CameraKitState &state, const CameraKitDesc &desc);
void CameraKit_SetMode(CameraKitState &state, CameraKitMode mode);
void CameraKit_SetTarget(CameraKitState &state, float x, float y, float z);
void CameraKit_AddOrbitInput(CameraKitState &state, float dYaw, float dPitch, float dZoom);
void CameraKit_AddFreeMove(CameraKitState &state, float forward, float right, float up, float dt);
void CameraKit_Update(CameraKitState &state, float dt);

#endif
