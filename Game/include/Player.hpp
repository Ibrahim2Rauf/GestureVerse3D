#pragma once

#include "raylib.h"

struct PlayerState {
  Vector3 position;
  Vector3 velocity;
  float yaw;
  float targetYaw;
  bool isGrounded;
  bool isSprinting;
  bool isSliding{false};
  float slideTimer{0.0f};
  float slideCooldown{0.0f};
  Vector3 slideDir{0.0f, 0.0f, -1.0f};
};

struct PlayerInput {
  float forward = 0.0f;
  float right = 0.0f;
  bool sprint = false;
  bool jumpPressed = false;
  bool slidePressed = false;
  bool slideHeld = false;
};

PlayerState CreateDefaultPlayer();
float WrapAnglePi(float angle);
void UpdatePlayerMovement(PlayerState &player, float cameraYaw, float dt);
void UpdatePlayerMovementWithInput(PlayerState &player, float cameraYaw,
                                   const PlayerInput &input, float dt);
void DrawPlayerSolid(const PlayerState &player, Color color);
void DrawPlayerWireframe(const PlayerState &player, Color color);
