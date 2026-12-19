#pragma once

#include "Player.hpp"
#include "raylib.h"

struct ThirdPersonCameraState {
  Vector3 followPos;
  float yaw;
  float pitch;
  float distance;
  float targetDistance;
  float autoAlignCooldown;
  int ignoreMouseDeltaFrames;
  float shakeTimer{0.0f};
  float shakeIntensity{0.0f};
  float shakePhase{0.0f};
  float adsBlend{0.0f};
  float adsDistance{2.65f};
  float adsShoulderOffset{0.58f};
  float adsFov{31.0f};
  float adsTransitionSpeed{12.0f};
};

ThirdPersonCameraState CreateThirdPersonCamera(const PlayerState &player,
                                               Camera3D &outCamera);
void TriggerCameraShake(ThirdPersonCameraState &camState, float intensity,
                        float duration);
void UpdateThirdPersonCamera(ThirdPersonCameraState &camState, Camera3D &camera,
                             const PlayerState &player, float dt);
