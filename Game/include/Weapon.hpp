#pragma once

#include "Player.hpp"
#include "PlayerCharacter.hpp"
#include "raylib.h"

struct WeaponConfig {
  float fireCooldown = 0.14f;
  float projectileSpeed = 68.0f;
  float projectileLifetime = 1.8f;
  float projectileRadius = 0.08f;
  float recoilKick = 0.095f;
  float recoilPitchKick = 0.115f;
  float adsRecoilScale = 0.58f;
  float cameraShake = 0.018f;
  float adsDistance = 2.65f;
  float adsShoulderOffset = 0.58f;
  float adsFov = 31.0f;
  float adsTransitionSpeed = 12.0f;
  float targetRespawnTime = 4.5f;
};

WeaponConfig LoadWeaponConfig(const char *relativePath);

struct PrimaryWeapon {
  Model model{};
  Model swordModel{};
  int rightHandBone{-1};
  int leftHandBone{-1};
  float recoilOffset{0.0f};
  float recoilPitch{0.0f};
  float recoilRoll{0.0f};
  float recoilVelBack{0.0f};
  float recoilVelPitch{0.0f};
  float adsBlend{0.0f};
  int recoilPolarity{1};
  bool loaded{false};
  bool swordLoaded{false};

  bool Load(const char *glbPath, Shader defaultShader, const PlayerCharacter &character);
  bool LoadSword(const char *glbPath, Shader defaultShader);
  void Unload();

  void TriggerRecoil(float kickAmount, float pitchAmount, bool isAiming,
                     float adsScale);
  void UpdateFeedback(float dt, bool isAiming, float adsTransitionSpeed);

  Matrix ComputeWorldTransform(const PlayerCharacter &character, const PlayerState &player) const;
  Matrix ComputeSwordWorldTransform(const PlayerCharacter &character, const PlayerState &player) const;
  Vector3 GetMuzzleWorldPos(const PlayerCharacter &character, const PlayerState &player) const;
  Vector3 GetForegripWorldPos(const PlayerCharacter &character, const PlayerState &player) const;
  void Draw(const PlayerCharacter &character, const PlayerState &player, Shader shader,
            bool shadowPass) const;
};
