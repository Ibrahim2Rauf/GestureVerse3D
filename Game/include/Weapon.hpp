#pragma once

#include "Player.hpp"
#include "PlayerCharacter.hpp"
#include "raylib.h"

struct WeaponConfig {
  float fireCooldown = 0.14f;
  float projectileSpeed = 68.0f;
  float projectileLifetime = 1.8f;
  float projectileRadius = 0.08f;
  float recoilKick = 0.045f;
  float cameraShake = 0.018f;
  float targetRespawnTime = 4.5f;
};

WeaponConfig LoadWeaponConfig(const char *relativePath);

struct PrimaryWeapon {
  Model model{};
  int rightHandBone{-1};
  int leftHandBone{-1};
  float recoilOffset{0.0f};
  float recoilPitch{0.0f};
  bool loaded{false};

  bool Load(const char *glbPath, Shader defaultShader, const PlayerCharacter &character);
  void Unload();

  void TriggerRecoil(float kickAmount);
  void UpdateFeedback(float dt);

  Matrix ComputeWorldTransform(const PlayerCharacter &character, const PlayerState &player) const;
  Vector3 GetMuzzleWorldPos(const PlayerCharacter &character, const PlayerState &player) const;
  Vector3 GetForegripWorldPos(const PlayerCharacter &character, const PlayerState &player) const;
  void Draw(const PlayerCharacter &character, const PlayerState &player, Shader shader,
            bool shadowPass) const;
};
