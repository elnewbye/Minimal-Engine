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

// Initializes camera state and initial transform from a camera descriptor.
void CameraKit_Init(CameraKitState &state, const CameraKitDesc &desc);
// Sets the active camera mode in the camera descriptor.
void CameraKit_SetMode(CameraKitState &state, CameraKitMode mode);
// Sets the world target position for tracking and orbit camera modes.
void CameraKit_SetTarget(CameraKitState &state, float x, float y, float z);
// Applies yaw, pitch, and zoom deltas with angle and distance clamping.
void CameraKit_AddOrbitInput(CameraKitState &state, float dYaw, float dPitch, float dZoom);
// Moves the free-fly camera position along its local axes over dt.
void CameraKit_AddFreeMove(CameraKitState &state, float forward, float right, float up, float dt);
// Updates smoothed camera position and target for the current mode and syncs rlCam.
void CameraKit_Update(CameraKitState &state, float dt);

#endif
