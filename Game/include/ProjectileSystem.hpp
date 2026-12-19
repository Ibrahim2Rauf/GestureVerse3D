#pragma once

#include <array>
#include <vector>

#include "AudioSystem.hpp"
#include "EnvironmentAssets.hpp"
#include "Player.hpp"
#include "PlayerCharacter.hpp"
#include "ThirdPersonCamera.hpp"
#include "Weapon.hpp"
#include "XenoraPredator.hpp"
#include "raylib.h"

struct EnergyBolt {
  bool active{false};
  Vector3 pos{};
  Vector3 prevPos{};
  Vector3 dir{0.0f, 0.0f, -1.0f};
  float speed{68.0f};
  float age{0.0f};
  float maxLifetime{1.8f};
  bool isEnemyBolt{false};
};

struct ImpactFlashFX {
  bool active{false};
  Vector3 pos{};
  Vector3 normal{0.0f, 1.0f, 0.0f};
  float age{0.0f};
  float maxLifetime{0.20f};
  bool targetHit{false};
};

struct SparkParticle {
  bool active{false};
  Vector3 pos{};
  Vector3 vel{};
  float age{0.0f};
  float maxLifetime{0.28f};
  float size{0.04f};
  bool hotCore{false};
};

struct FloatingDamageNumber {
  bool active{false};
  Vector3 worldPos{};
  Vector3 vel{};
  int amount{0};
  float age{0.0f};
  float maxLifetime{0.88f};
};

struct PracticeTarget {
  Vector3 basePos{};
  Vector3 corePos{};
  float radius{0.52f};
  int hitCount{0};
  int maxHits{2};
  bool active{true};
  float hitFlashTimer{0.0f};
  float recoilAngle{0.0f};
  float respawnTimer{0.0f};
};

class ProjectileSystem {
 public:
  static constexpr int kMaxProjectiles = 32;
  static constexpr int kMaxImpacts = 24;
  static constexpr int kMaxSparks = 160;
  static constexpr int kMaxDamageNumbers = 24;
  static constexpr int kNumTargets = 5;

  bool Init(const WeaponConfig &config);
  void Unload();

  // Handles fire cooldown, camera-to-muzzle aiming, projectile spawning, swept collisions & FX
  bool TryFire(const Camera3D &camera, const PlayerState &player,
               PlayerCharacter &character, PrimaryWeapon &weapon,
               const EnvironmentSystem &environment,
               ThirdPersonCameraState *camState = nullptr,
               const XenoraPredator *predator = nullptr);

  bool TryMeleeAttack(PlayerState &player, PlayerCharacter &character,
                      const PrimaryWeapon &weapon, const Camera3D &camera,
                      ThirdPersonCameraState *camState, AudioSystem *audio,
                      bool heavy);

  bool TryUltimateAttack(PlayerState &player, PlayerCharacter &character,
                         const PrimaryWeapon &weapon, const Camera3D &camera,
                         ThirdPersonCameraState *camState, AudioSystem *audio);

  bool TryMissileStrike(const Camera3D &camera, const PlayerState &player,
                        PlayerCharacter &character, PrimaryWeapon &weapon,
                        const EnvironmentSystem &environment,
                        ThirdPersonCameraState *camState, AudioSystem *audio);

  float GetMissileCooldown() const { return missileCooldown_; }
  float GetMissileMaxCooldown() const { return 10.0f; }

  void SpawnEnemyBolt(Vector3 origin, Vector3 dir);

  void UpdateMelee(float dt, PlayerState &player, const PrimaryWeapon &weapon,
                   XenoraPredator *predator, const Camera3D &camera,
                   ThirdPersonCameraState *camState, AudioSystem *audio,
                   std::vector<XenoraPredator> *enemies = nullptr);

  void Update(float dt, const PlayerCharacter &character,
              PlayerState &player, const PrimaryWeapon &weapon,
              const EnvironmentSystem &environment,
              XenoraPredator *predator = nullptr,
              const Camera3D *camera = nullptr,
              AudioSystem *audio = nullptr,
              std::vector<XenoraPredator> *enemies = nullptr);

  void ResetTargets();

  void DrawTargets(Shader sceneShader, bool shadowPass) const;
  void DrawVFX() const;
  void DrawDamageNumbers(const Camera3D &camera) const;
  void DrawCrosshair(int screenWidth, int screenHeight, float adsBlend = 0.0f) const;

  int GetActiveBoltCount() const;
  int GetActiveDamageNumberCount() const;
  int GetTotalHits() const { return totalHits_; }
  int GetActiveTargetCount() const;
  const std::array<PracticeTarget, kNumTargets> &GetTargets() const {
    return targets_;
  }
  Vector3 ComputeCameraAimPoint(const Camera3D &camera,
                                const PlayerState &player,
                                const EnvironmentSystem &environment,
                                const XenoraPredator *predator = nullptr) const;

 private:
  void SpawnImpact(Vector3 pos, Vector3 normal, bool targetHit);
  void SpawnDamageNumber(Vector3 worldPos, int amount);
  bool RaycastTargets(Vector3 start, Vector3 end, float radius, int &outIdx,
                      float &outT, Vector3 &outPos, Vector3 &outNormal) const;
  bool RaycastTerrain(Vector3 start, Vector3 end, float radius, float &outT,
                      Vector3 &outPos, Vector3 &outNormal) const;

  WeaponConfig config_{};
  float missileCooldown_{0.0f};
  bool missileActive_{false};
  Vector3 missilePos_{};
  Vector3 missileDir_{0.0f, 0.0f, -1.0f};
  float missileAge_{0.0f};
  float explosionFlashTimer_{0.0f};
  Vector3 explosionPos_{};
  std::array<EnergyBolt, kMaxProjectiles> bolts_{};
  std::array<ImpactFlashFX, kMaxImpacts> impacts_{};
  std::array<SparkParticle, kMaxSparks> sparks_{};
  std::array<FloatingDamageNumber, kMaxDamageNumbers> damageNumbers_{};
  std::array<PracticeTarget, kNumTargets> targets_{};

  float fireCooldownTimer_{0.0f};
  float muzzleFlashTimer_{0.0f};
  float muzzleFlashRoll_{0.0f};
  Vector3 muzzleFlashPos_{};
  Vector3 muzzleFlashDir_{0.0f, 0.0f, -1.0f};
  float crosshairBloom_{0.0f};
  float hitMarkerTimer_{0.0f};
  float swordSlashTimer_{0.0f};
  float swordSlashMax_{0.24f};
  bool swordSlashHeavy_{false};
  bool swordSlashUltimate_{false};
  float fireExplosionTimer_{0.0f};
  Vector3 fireExplosionPos_{};
  Vector3 swordSlashCenter_{};
  float swordSlashYaw_{0.0f};
  int totalHits_{0};
  unsigned int rngState_{0x9E3779B9u};

  // Pre-built reusable GPU meshes & materials (zero per-frame alloc)
  Mesh pylonBaseMesh_{};
  Mesh pylonRingMesh_{};
  Mesh targetCoreMesh_{};
  Mesh boltCoreMesh_{};
  Mesh boltShellMesh_{};
  Mesh impactRingMesh_{};
  Mesh sphereMesh_{};
  Material litPylonMat_{};
  Material litRingMat_{};
  Material litCoreMat_{};
  Material fxMat_{};
  bool initialized_{false};
};
