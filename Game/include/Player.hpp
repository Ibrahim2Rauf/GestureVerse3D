#pragma once

#include "raylib.h"

enum class EquippedWeapon {
  Rifle = 0,
  Sword = 1,
};

struct PlayerState {
  Vector3 position;
  Vector3 velocity;
  float yaw;
  float targetYaw;
  bool isGrounded;
  bool isSprinting;
  bool isAiming{false};
  bool isSliding{false};
  float slideTimer{0.0f};
  float slideCooldown{0.0f};
  Vector3 slideDir{0.0f, 0.0f, -1.0f};
  float health{100.0f};
  float maxHealth{100.0f};
  float damageFlashTimer{0.0f};
  bool isDead{false};
  EquippedWeapon equippedWeapon{EquippedWeapon::Rifle};
  bool isMeleeAttacking{false};
  bool meleeIsHeavy{false};
  bool meleeIsUltimate{false};
  int meleeComboStep{0};
  float meleeTimer{0.0f};
  float meleeDuration{0.0f};
  float meleeCooldown{0.0f};
  float ultimateCooldown{0.0f};
  float ultimateMaxCooldown{8.0f};
  bool meleeHitDealt{false};
  bool isShieldActive{false};
  float shieldTimer{0.0f};
};

struct PlayerInput {
  float forward = 0.0f;
  float right = 0.0f;
  bool sprint = false;
  bool aimHeld = false;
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
