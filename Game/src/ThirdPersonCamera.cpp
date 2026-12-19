#include "ThirdPersonCamera.hpp"

#include <cmath>

#include "Terrain.hpp"
#include "raymath.h"

namespace {

constexpr float kCameraDefaultDistance = 6.2f;
constexpr float kCameraMinDistance = 3.2f;
constexpr float kCameraMaxDistance = 18.0f;
constexpr float kCameraZoomStep = 1.0f;
constexpr float kCameraZoomSmoothness = 12.0f;
constexpr float kCameraHeight = 1.45f;
constexpr float kCameraTargetHeightOffset = 0.72f;
constexpr float kCameraShoulderOffset = 0.62f;
constexpr float kCameraFollowSmoothness = 10.0f;
constexpr float kCameraAutoAlignSpeed = 2.5f;
constexpr float kCameraAutoAlignDelay = 0.8f;
constexpr float kCameraMouseSensitivity = 0.0035f;
constexpr float kCameraDefaultPitch = 0.12f;
constexpr float kCameraMinPitch = -1.05f;
constexpr float kCameraMaxPitch = 1.15f;

float SmoothStep01(float edge0, float edge1, float x) {
  const float t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

} // namespace

ThirdPersonCameraState CreateThirdPersonCamera(const PlayerState &player,
                                               Camera3D &outCamera) {
  ThirdPersonCameraState camState = {
      {player.position.x, player.position.y + kCameraTargetHeightOffset,
       player.position.z},
      player.yaw,
      kCameraDefaultPitch,
      kCameraDefaultDistance,
      kCameraDefaultDistance,
      0.0f,
      1,
      0.0f,
      0.0f,
      0.0f,
  };

  outCamera = {0};
  outCamera.up = {0.0f, 1.0f, 0.0f};
  outCamera.fovy = 45.0f;
  outCamera.projection = CAMERA_PERSPECTIVE;
  UpdateThirdPersonCamera(camState, outCamera, player, 0.0f);
  return camState;
}

void TriggerCameraShake(ThirdPersonCameraState &camState, float intensity,
                        float duration) {
  camState.shakeIntensity = std::fmax(camState.shakeIntensity, intensity);
  camState.shakeTimer = std::fmax(camState.shakeTimer, duration);
}

void UpdateThirdPersonCamera(ThirdPersonCameraState &camState, Camera3D &camera,
                             const PlayerState &player, float dt) {
  const bool windowFocused = IsWindowFocused();
  const float wheelMove =
      (windowFocused && !player.isAiming) ? GetMouseWheelMove() : 0.0f;
  if (wheelMove != 0.0f) {
    camState.targetDistance =
        Clamp(camState.targetDistance - wheelMove * kCameraZoomStep,
              kCameraMinDistance, kCameraMaxDistance);
  }
  const float zoomFactor = 1.0f - std::exp(-kCameraZoomSmoothness * dt);
  camState.distance +=
      (camState.targetDistance - camState.distance) * zoomFactor;

  const float adsTarget = player.isAiming ? 1.0f : 0.0f;
  const float adsFactor =
      (dt > 0.0f) ? (1.0f - std::exp(-camState.adsTransitionSpeed * dt)) : 1.0f;
  camState.adsBlend += (adsTarget - camState.adsBlend) * adsFactor;

  Vector2 mouseDelta = {0.0f, 0.0f};
  if (dt > 0.0f && windowFocused && IsCursorHidden()) {
    mouseDelta = GetMouseDelta();
    if (camState.ignoreMouseDeltaFrames > 0) {
      --camState.ignoreMouseDeltaFrames;
      mouseDelta = {0.0f, 0.0f};
    } else if (!std::isfinite(mouseDelta.x) || !std::isfinite(mouseDelta.y)) {
      mouseDelta = {0.0f, 0.0f};
    }
  }

  const bool mouseMoved =
      (std::fabs(mouseDelta.x) > 0.0f) || (std::fabs(mouseDelta.y) > 0.0f);

  if (mouseMoved) {
    camState.yaw =
        WrapAnglePi(camState.yaw - mouseDelta.x * kCameraMouseSensitivity);
    camState.pitch =
        Clamp(camState.pitch + mouseDelta.y * kCameraMouseSensitivity,
              kCameraMinPitch, kCameraMaxPitch);
    camState.autoAlignCooldown = kCameraAutoAlignDelay;
  } else {
    camState.autoAlignCooldown =
        std::fmax(0.0f, camState.autoAlignCooldown - dt);
    const float speedSq = player.velocity.x * player.velocity.x +
                          player.velocity.z * player.velocity.z;
    if (camState.autoAlignCooldown <= 0.0f && speedSq > 0.05f) {
      const float targetYawDiff =
          std::fabs(WrapAnglePi(player.targetYaw - camState.yaw));
      if (targetYawDiff < PI * 0.45f) {
        const float yawDiff = WrapAnglePi(player.yaw - camState.yaw);
        const float alignFactor = 1.0f - std::exp(-kCameraAutoAlignSpeed * dt);
        camState.yaw = WrapAnglePi(camState.yaw + yawDiff * alignFactor);
      }
    }
  }

  const float camRightX = -std::cos(camState.yaw);
  const float camRightZ = std::sin(camState.yaw);
  const float slideDrop = player.isSliding ? -0.44f : 0.0f;
  const float shoulderOff =
      kCameraShoulderOffset +
      (camState.adsShoulderOffset - kCameraShoulderOffset) * camState.adsBlend;
  const float targetHOff =
      kCameraTargetHeightOffset +
      (0.86f - kCameraTargetHeightOffset) * camState.adsBlend;
  const Vector3 targetFollowPos = {
      player.position.x + camRightX * shoulderOff,
      player.position.y + targetHOff + slideDrop,
      player.position.z + camRightZ * shoulderOff,
  };
  const float followSpeed = kCameraFollowSmoothness + camState.adsBlend * 8.0f;
  const float followFactor =
      (dt > 0.0f) ? (1.0f - std::exp(-followSpeed * dt)) : 1.0f;
  camState.followPos =
      Vector3Lerp(camState.followPos, targetFollowPos, followFactor);

  const float effDist =
      camState.distance +
      (camState.adsDistance - camState.distance) * camState.adsBlend;
  const float effCamHeight =
      kCameraHeight + (0.38f - kCameraHeight) * camState.adsBlend;
  const float horizontalDist = effDist * std::cos(camState.pitch);
  const float heightBias =
      effCamHeight * SmoothStep01(-0.35f, 0.15f, camState.pitch);
  const float verticalOffset = heightBias + effDist * std::sin(camState.pitch);

  Vector3 desiredPos = {
      camState.followPos.x - std::sin(camState.yaw) * horizontalDist,
      camState.followPos.y + verticalOffset,
      camState.followPos.z - std::cos(camState.yaw) * horizontalDist,
  };

  camera.fovy = 45.0f + (camState.adsFov - 45.0f) * camState.adsBlend;

  // Prevent camera from clipping under terrain while still letting player look
  // up at the sky
  const float minCamY =
      GetValleyTerrainHeight(desiredPos.x, desiredPos.z) + 0.45f;
  const float terrainLift = std::fmax(0.0f, minCamY - desiredPos.y);
  desiredPos.y += terrainLift;

  camera.target = {
      camState.followPos.x,
      camState.followPos.y + terrainLift,
      camState.followPos.z,
  };
  camera.position = desiredPos;

  if (camState.shakeTimer > 0.0f && dt > 0.0f) {
    camState.shakeTimer = std::fmax(0.0f, camState.shakeTimer - dt);
    camState.shakePhase += dt * 52.0f;
    const float env = camState.shakeIntensity * (camState.shakeTimer / 0.09f);
    const Vector3 shakeOffset = {
        std::sin(camState.shakePhase * 1.3f) * env,
        std::cos(camState.shakePhase * 1.9f) * env * 0.8f,
        0.0f,
    };
    camera.position = Vector3Add(camera.position, shakeOffset);
    camera.target = Vector3Add(camera.target, Vector3Scale(shakeOffset, 0.55f));
    if (camState.shakeTimer <= 0.0f) {
      camState.shakeIntensity = 0.0f;
    }
  }
}
