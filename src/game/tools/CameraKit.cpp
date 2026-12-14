#include "CameraKit.h"
#include <cmath>
#include <algorithm>

namespace {

// Clamps a float value between lo and hi.
float ClampF(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

// Computes a frame-rate-independent smoothing factor from smoothSpeed and dt.
float LerpFactor(float smoothSpeed, float dt) {
    if (smoothSpeed <= 0.0f) return 1.0f;
    float t = 1.0f - std::exp(-smoothSpeed * dt);
    return ClampF(t, 0.0f, 1.0f);
}

// Linearly interpolates between two 3D camera vectors by factor t.
CamVec3 LerpVec(const CamVec3 &a, const CamVec3 &b, float t) {
    return {
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t
    };
}

// Converts yaw and pitch angles (in radians) into a unit direction vector.
CamVec3 DirFromYawPitch(float yaw, float pitch) {
    float cp = std::cos(pitch);
    return {
        std::sin(yaw) * cp,
        std::sin(pitch),
        -std::cos(yaw) * cp
    };
}

// Copies the smoothed camera state into the underlying Raylib Camera3D struct.
void SyncRaylibCamera(CameraKitState &state) {
    state.rlCam.position   = Vector3{ state.curPos.x, state.curPos.y, state.curPos.z };
    state.rlCam.target     = Vector3{ state.curTarget.x, state.curTarget.y, state.curTarget.z };
    state.rlCam.up         = Vector3{ 0.0f, 1.0f, 0.0f };
    state.rlCam.fovy       = state.desc.fov;
    state.rlCam.projection = CAMERA_PERSPECTIVE;
}

} // namespace

// Initializes camera state, clamps angles/distance, and sets initial position and target by mode.
void CameraKit_Init(CameraKitState &state, const CameraKitDesc &desc) {
    state.desc     = desc;
    state.yaw      = desc.yaw;
    state.pitch    = ClampF(desc.pitch, desc.minPitch, desc.maxPitch);
    state.distance = ClampF(desc.distance, desc.minDistance, desc.maxDistance);

    if (desc.mode == CameraKitMode::Fixed) {
        state.curPos    = desc.position;
        state.curTarget = desc.lookAt;
    } else if (desc.mode == CameraKitMode::FirstPerson) {
        state.curPos = { desc.targetPos.x, desc.targetPos.y + desc.eyeOffsetY, desc.targetPos.z };
        CamVec3 d = DirFromYawPitch(state.yaw, state.pitch);
        state.curTarget = { state.curPos.x + d.x, state.curPos.y + d.y, state.curPos.z + d.z };
    } else {
        state.curTarget = desc.targetPos;
        CamVec3 d = DirFromYawPitch(state.yaw, state.pitch);
        state.curPos = {
            state.curTarget.x - d.x * state.distance,
            state.curTarget.y - d.y * state.distance + desc.followOffset.y,
            state.curTarget.z - d.z * state.distance
        };
    }

    SyncRaylibCamera(state);
}

// Switches the active camera mode in the camera descriptor.
void CameraKit_SetMode(CameraKitState &state, CameraKitMode mode) {
    state.desc.mode = mode;
}

// Updates the world target position used by tracking and orbit camera modes.
void CameraKit_SetTarget(CameraKitState &state, float x, float y, float z) {
    state.desc.targetPos = { x, y, z };
}

// Applies yaw, pitch, and zoom deltas while clamping pitch and distance to configured bounds.
void CameraKit_AddOrbitInput(CameraKitState &state, float dYaw, float dPitch, float dZoom) {
    state.yaw      += dYaw;
    state.pitch     = ClampF(state.pitch + dPitch, state.desc.minPitch, state.desc.maxPitch);
    state.distance  = ClampF(state.distance + dZoom, state.desc.minDistance, state.desc.maxDistance);
}

// Translates the free-fly camera position along forward, right, and up axes over dt.
void CameraKit_AddFreeMove(CameraKitState &state, float forward, float right, float up, float dt) {
    if (dt <= 0.0f) return;
    CamVec3 fwd = DirFromYawPitch(state.yaw, state.pitch);
    float rx = std::cos(state.yaw);
    float rz = std::sin(state.yaw);

    float step = state.desc.moveSpeed * dt;
    state.desc.position.x += (fwd.x * forward + rx * right) * step;
    state.desc.position.y += (fwd.y * forward + up) * step;
    state.desc.position.z += (fwd.z * forward + rz * right) * step;
}

// Updates camera position and target according to the active mode and syncs the Raylib camera.
void CameraKit_Update(CameraKitState &state, float dt) {
    if (dt <= 0.0f) dt = 0.016f;
    float t = LerpFactor(state.desc.smoothSpeed, dt);

    CamVec3 desiredPos    = state.curPos;
    CamVec3 desiredTarget = state.curTarget;

    switch (state.desc.mode) {
        case CameraKitMode::FirstPerson: {
            desiredPos = {
                state.desc.targetPos.x,
                state.desc.targetPos.y + state.desc.eyeOffsetY,
                state.desc.targetPos.z
            };
            CamVec3 dir = DirFromYawPitch(state.yaw, state.pitch);
            desiredTarget = {
                desiredPos.x + dir.x,
                desiredPos.y + dir.y,
                desiredPos.z + dir.z
            };
            state.curPos    = desiredPos;
            state.curTarget = desiredTarget;
            break;
        }
        case CameraKitMode::Chase: {
            desiredTarget = state.desc.targetPos;
            CamVec3 back = DirFromYawPitch(state.yaw, state.pitch);
            desiredPos = {
                desiredTarget.x - back.x * state.distance + state.desc.followOffset.x,
                desiredTarget.y - back.y * state.distance + state.desc.followOffset.y,
                desiredTarget.z - back.z * state.distance + state.desc.followOffset.z
            };
            state.curPos    = LerpVec(state.curPos, desiredPos, t);
            state.curTarget = LerpVec(state.curTarget, desiredTarget, t);
            break;
        }
        case CameraKitMode::Orbit: {
            desiredTarget = state.desc.targetPos;
            CamVec3 dir = DirFromYawPitch(state.yaw, state.pitch);
            desiredPos = {
                desiredTarget.x - dir.x * state.distance,
                desiredTarget.y - dir.y * state.distance,
                desiredTarget.z - dir.z * state.distance
            };
            state.curPos    = LerpVec(state.curPos, desiredPos, t);
            state.curTarget = LerpVec(state.curTarget, desiredTarget, t);
            break;
        }
        case CameraKitMode::FreeFly: {
            desiredPos = state.desc.position;
            CamVec3 dir = DirFromYawPitch(state.yaw, state.pitch);
            desiredTarget = {
                desiredPos.x + dir.x,
                desiredPos.y + dir.y,
                desiredPos.z + dir.z
            };
            state.curPos    = LerpVec(state.curPos, desiredPos, t);
            state.curTarget = desiredTarget;
            break;
        }
        case CameraKitMode::Fixed: {
            desiredPos    = state.desc.position;
            desiredTarget = state.desc.lookAt;
            state.curPos    = LerpVec(state.curPos, desiredPos, t);
            state.curTarget = LerpVec(state.curTarget, desiredTarget, t);
            break;
        }
    }

    SyncRaylibCamera(state);
}
