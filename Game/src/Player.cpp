#include "Player.hpp"

#include <cmath>

#include "Terrain.hpp"
#include "raymath.h"
#include "rlgl.h"

namespace {

constexpr float kPlayerMoveSpeed = 2.45f;
constexpr float kPlayerAimMoveSpeed = 1.85f;
constexpr float kPlayerSprintSpeed = 7.60f;
constexpr float kPlayerAcceleration = 16.0f;
constexpr float kPlayerDeceleration = 14.0f;
constexpr float kPlayerTurnSpeed = 10.0f;
constexpr float kPlayerAimTurnSpeed = 18.0f;
constexpr float kPlayerGroundY = 1.0f;
constexpr float kPlayerJumpSpeed = 7.5f;
constexpr float kGravity = 20.0f;
constexpr float kSlideStartSpeed = 10.8f;
constexpr float kSlideEndSpeed = 4.2f;
constexpr float kSlideMinTriggerSpeed = 4.2f;
constexpr float kSlideDuration = 0.78f;
constexpr float kSlideCooldown = 0.25f;
constexpr float kSlideSteerRate = 1.6f;

}  // namespace

PlayerState CreateDefaultPlayer() {
  return PlayerState{
      {0.0f, kPlayerGroundY, 0.0f},
      {0.0f, 0.0f, 0.0f},
      PI,
      PI,
      true,
      false,
      false,
      false,
      0.0f,
      0.0f,
      {0.0f, 0.0f, -1.0f},
  };
}

float WrapAnglePi(float angle) {
  if (!std::isfinite(angle)) return 0.0f;
  angle = std::fmod(angle + PI, 2.0f * PI);
  if (angle < 0.0f) angle += 2.0f * PI;
  return angle - PI;
}

void UpdatePlayerMovementWithInput(PlayerState &player, float cameraYaw,
                                   const PlayerInput &input, float dt) {
  const float forwardInput = input.forward;
  const float rightInput = input.right;

  // Map WASD to horizontal forward/right axes relative to camera orientation
  const Vector3 forward = {std::sin(cameraYaw), 0.0f, std::cos(cameraYaw)};
  const Vector3 right = {-std::cos(cameraYaw), 0.0f, std::sin(cameraYaw)};

  Vector3 inputDir = {
      forward.x * forwardInput + right.x * rightInput,
      0.0f,
      forward.z * forwardInput + right.z * rightInput,
  };

  Vector3 targetVelocity = {0.0f, 0.0f, 0.0f};
  const float inputLenSq = inputDir.x * inputDir.x + inputDir.z * inputDir.z;
  const bool hasInput = inputLenSq > 0.0f;
  if (hasInput) {
    const float invLen = 1.0f / std::sqrt(inputLenSq);
    inputDir.x *= invLen;
    inputDir.z *= invLen;
  }

  player.slideCooldown = std::max(0.0f, player.slideCooldown - dt);
  const float curHorizSpeed =
      std::sqrt(player.velocity.x * player.velocity.x + player.velocity.z * player.velocity.z);

  // Trigger Fortnite-style sprint slide when pressing Left Ctrl while sprinting on ground
  if (player.isGrounded && !player.isSliding && player.slideCooldown <= 0.0f &&
      (input.slidePressed || input.slideHeld) && input.sprint && hasInput &&
      curHorizSpeed >= kSlideMinTriggerSpeed) {
    player.isSliding = true;
    player.slideTimer = kSlideDuration;
    player.slideDir = {player.velocity.x / curHorizSpeed, 0.0f,
                       player.velocity.z / curHorizSpeed};
    player.velocity.x = player.slideDir.x * kSlideStartSpeed;
    player.velocity.z = player.slideDir.z * kSlideStartSpeed;
  }

  if (player.isSliding) {
    player.isSprinting = false;
    player.isAiming = false;
    player.slideTimer = std::max(0.0f, player.slideTimer - dt);

    // Subtle directional curve control with A/D during the slide
    if (hasInput) {
      const float steerAlpha = Clamp(kSlideSteerRate * dt, 0.0f, 1.0f);
      player.slideDir.x += (inputDir.x - player.slideDir.x) * steerAlpha * 0.45f;
      player.slideDir.z += (inputDir.z - player.slideDir.z) * steerAlpha * 0.45f;
      const float sLen = std::sqrt(player.slideDir.x * player.slideDir.x +
                                   player.slideDir.z * player.slideDir.z);
      if (sLen > 0.001f) {
        player.slideDir.x /= sLen;
        player.slideDir.z /= sLen;
      }
    }

    // Slope awareness: downhill sustains speed/duration slightly like Fortnite slope slides
    const float hCenter = GetValleyTerrainHeight(player.position.x, player.position.z);
    const float hAhead = GetValleyTerrainHeight(player.position.x + player.slideDir.x * 0.6f,
                                                player.position.z + player.slideDir.z * 0.6f);
    const float slope = (hAhead - hCenter) / 0.6f;
    if (slope < -0.06f && input.slideHeld && curHorizSpeed > 4.8f) {
      player.slideTimer = std::max(player.slideTimer, 0.14f);
    }

    const float tNorm = 1.0f - Clamp(player.slideTimer / kSlideDuration, 0.0f, 1.0f);
    const float easeOut = tNorm * (2.0f - tNorm);
    float slideSpeed = kSlideStartSpeed + (kSlideEndSpeed - kSlideStartSpeed) * easeOut;
    if (slope < -0.06f) {
      slideSpeed = std::min(kSlideStartSpeed + 1.2f, slideSpeed + (-slope) * 4.5f);
    }

    player.velocity.x = player.slideDir.x * slideSpeed;
    player.velocity.z = player.slideDir.z * slideSpeed;
    player.targetYaw = std::atan2(player.slideDir.x, player.slideDir.z);

    if (player.slideTimer <= 0.0f || input.forward < -0.25f) {
      player.isSliding = false;
      player.slideCooldown = kSlideCooldown;
      player.isSprinting = hasInput && input.sprint;
    }
  } else {
    player.isSprinting = hasInput && input.sprint && !player.isMeleeAttacking;
    // Right-click hold enters ADS only when Energy Rifle is equipped and not sprinting
    player.isAiming = (player.equippedWeapon == EquippedWeapon::Rifle) &&
                      input.aimHeld && !player.isSprinting;
    const float moveSpeed =
        player.isSprinting ? kPlayerSprintSpeed
                           : (player.isAiming ? kPlayerAimMoveSpeed : kPlayerMoveSpeed);

    if (hasInput) {
      targetVelocity.x = inputDir.x * moveSpeed;
      targetVelocity.z = inputDir.z * moveSpeed;
      player.targetYaw = player.isAiming ? cameraYaw : std::atan2(inputDir.x, inputDir.z);
    } else if (player.isAiming) {
      player.targetYaw = cameraYaw;
    }

    // Smooth acceleration and deceleration on the XZ plane
    const float accelRate =
        hasInput ? kPlayerAcceleration : kPlayerDeceleration;
    const float dvx = targetVelocity.x - player.velocity.x;
    const float dvz = targetVelocity.z - player.velocity.z;
    const float dvLenSq = dvx * dvx + dvz * dvz;
    const float maxDelta = accelRate * dt;

    if (dvLenSq <= maxDelta * maxDelta) {
      player.velocity.x = targetVelocity.x;
      player.velocity.z = targetVelocity.z;
    } else {
      const float dvInvLen = 1.0f / std::sqrt(dvLenSq);
      player.velocity.x += dvx * dvInvLen * maxDelta;
      player.velocity.z += dvz * dvInvLen * maxDelta;
    }
  }

  player.position.x = Clamp(player.position.x + player.velocity.x * dt,
                            TerrainConfig::kPlayerMinX,
                            TerrainConfig::kPlayerMaxX);
  player.position.z = Clamp(player.position.z + player.velocity.z * dt,
                            TerrainConfig::kPlayerMinZ,
                            TerrainConfig::kPlayerMaxZ);

  // Jump on initial Space press when grounded (slide-jump carries forward burst cleanly)
  if (player.isGrounded && input.jumpPressed) {
    const float jumpBoost = player.isSliding ? 1.06f : 1.0f;
    player.velocity.y = kPlayerJumpSpeed * jumpBoost;
    player.isGrounded = false;
    if (player.isSliding) {
      player.isSliding = false;
      player.slideCooldown = kSlideCooldown;
    }
  }

  // Apply gravity and resolve terrain ground landing
  const bool wasGrounded = player.isGrounded;
  player.velocity.y -= kGravity * dt;
  player.position.y += player.velocity.y * dt;

  const float groundY =
      GetValleyTerrainHeight(player.position.x, player.position.z) +
      kPlayerGroundY;
  const float slopeSnap = (wasGrounded && player.velocity.y <= 0.0f) ? 0.12f : 0.0f;
  if (player.position.y <= groundY + slopeSnap) {
    player.position.y = groundY;
    player.velocity.y = 0.0f;
    player.isGrounded = true;
  } else {
    player.isGrounded = false;
    if (player.isSliding) {
      player.isSliding = false;
      player.slideCooldown = kSlideCooldown;
    }
  }

  // Smooth rotation toward movement or aiming direction
  const float activeTurnSpeed = player.isAiming ? kPlayerAimTurnSpeed : kPlayerTurnSpeed;
  const float angleDiff = WrapAnglePi(player.targetYaw - player.yaw);
  if (std::fabs(angleDiff) < 0.001f) {
    player.yaw = player.targetYaw;
  } else {
    const float turnFactor = 1.0f - std::exp(-activeTurnSpeed * dt);
    player.yaw = WrapAnglePi(player.yaw + angleDiff * turnFactor);
  }
}

void UpdatePlayerMovement(PlayerState &player, float cameraYaw, float dt) {
  PlayerInput input;
  if (IsKeyDown(KEY_W)) input.forward += 1.0f;
  if (IsKeyDown(KEY_S)) input.forward -= 1.0f;
  if (IsKeyDown(KEY_D)) input.right += 1.0f;
  if (IsKeyDown(KEY_A)) input.right -= 1.0f;
  input.sprint = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
  input.aimHeld = IsWindowFocused() && IsCursorHidden() && IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
  input.jumpPressed = IsKeyPressed(KEY_SPACE);
  input.slidePressed = IsKeyPressed(KEY_LEFT_CONTROL);
  input.slideHeld = IsKeyDown(KEY_LEFT_CONTROL);
  UpdatePlayerMovementWithInput(player, cameraYaw, input, dt);
}

void DrawPlayerSolid(const PlayerState &player, Color color) {
  const bool shadowPass =
      (color.r == 255 && color.g == 255 && color.b == 255 && color.a == 255);
  const Color darkSuit = shadowPass ? WHITE : Color{36, 40, 52, 255};
  const Color armorPlate = shadowPass ? WHITE : Color{78, 86, 104, 255};
  const Color trimMetal = shadowPass ? WHITE : Color{52, 58, 72, 255};
  const Color energyAccent = shadowPass ? WHITE : Color{40, 215, 248, 255};

  rlPushMatrix();
  rlTranslatef(player.position.x, player.position.y, player.position.z);
  rlRotatef(player.yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);

  // Legs & boots (-1.0 to -0.10 in Y, total height stays exact 2.0m)
  DrawCube({-0.16f, -0.55f, 0.0f}, 0.24f, 0.90f, 0.26f, darkSuit);
  DrawCube({ 0.16f, -0.55f, 0.0f}, 0.24f, 0.90f, 0.26f, darkSuit);
  DrawCube({-0.16f, -0.88f, 0.03f}, 0.26f, 0.24f, 0.32f, trimMetal);
  DrawCube({ 0.16f, -0.88f, 0.03f}, 0.26f, 0.24f, 0.32f, trimMetal);

  // Armored torso & chestplate (-0.10 to +0.58)
  DrawCube({0.0f, 0.24f, 0.0f}, 0.56f, 0.68f, 0.34f, darkSuit);
  DrawCube({0.0f, 0.32f, 0.02f}, 0.62f, 0.44f, 0.38f, armorPlate);

  // Arms & shoulder pauldrons
  DrawCube({-0.40f, 0.46f, 0.0f}, 0.22f, 0.20f, 0.26f, armorPlate);
  DrawCube({ 0.40f, 0.46f, 0.0f}, 0.22f, 0.20f, 0.26f, armorPlate);
  DrawCube({-0.40f, 0.12f, 0.0f}, 0.18f, 0.50f, 0.20f, darkSuit);
  DrawCube({ 0.40f, 0.12f, 0.0f}, 0.18f, 0.50f, 0.20f, darkSuit);

  // Backpack power unit & subtle cyan energy spine (visible from behind third-person camera)
  DrawCube({0.0f, 0.30f, -0.24f}, 0.34f, 0.44f, 0.16f, trimMetal);
  DrawCube({0.0f, 0.34f, -0.325f}, 0.10f, 0.24f, 0.03f, energyAccent);

  // Helmet & visor (+0.60 to +1.00)
  DrawCube({0.0f, 0.80f, 0.0f}, 0.34f, 0.36f, 0.36f, armorPlate);
  DrawCube({0.0f, 0.82f, 0.165f}, 0.26f, 0.11f, 0.05f, energyAccent);

  rlPopMatrix();
}

void DrawPlayerWireframe(const PlayerState &player, Color color) {
  rlPushMatrix();
  rlTranslatef(player.position.x, player.position.y, player.position.z);
  rlRotatef(player.yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
  DrawCubeWires({0.0f, 0.0f, 0.0f}, 1.004f, 2.004f, 1.004f, color);
  rlPopMatrix();
}
