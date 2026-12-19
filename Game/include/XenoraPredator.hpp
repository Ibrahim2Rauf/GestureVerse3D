#pragma once

#include <array>

#include "AudioSystem.hpp"
#include "EnvironmentAssets.hpp"
#include "Player.hpp"
#include "raylib.h"

enum class EnemyType {
  Predator = 0,
  Crawler = 1,
  Sentinel = 2,
  Brute = 3,
  Boss = 4
};

enum class PredatorAIState {
  Idle = 0,
  Patrol,
  Alert,
  Chase,
  Investigate,
  Attack,
  HitReact,
  Death
};

enum class PredatorAnimState {
  Idle = 0,
  Walk,
  Run,
  Roar,
  Attack,
  Hit,
  Death,
  Count
};

class XenoraPredator {
 public:
  bool Load(const char *glbPath, Shader sceneShader);
  void Unload();

  void Spawn(Vector3 spawnPos, const EnvironmentSystem &environment,
             EnemyType type = EnemyType::Predator);
  void Update(float dt, PlayerState &player, const EnvironmentSystem &environment,
              const Camera3D &camera, AudioSystem *audio = nullptr);
  bool ConsumePendingRangedShot(Vector3 &outOrigin, Vector3 &outDir);

  bool RaycastHit(Vector3 start, Vector3 end, float boltRadius, float &outT,
                  Vector3 &outPos, Vector3 &outNormal) const;
  float ApplyDamage(float amount, Vector3 hitPos, Vector3 attackerPos,
                    const Camera3D &camera, AudioSystem *audio = nullptr);

  void Draw(Shader shader, bool shadowPass) const;

  bool IsLoaded() const { return loaded_; }
  bool IsAlive() const { return aiState_ != PredatorAIState::Death && health_ > 0.0f; }
  bool IsAlerted() const {
    return aiState_ == PredatorAIState::Alert || aiState_ == PredatorAIState::Chase ||
           aiState_ == PredatorAIState::Attack || aiState_ == PredatorAIState::Investigate ||
           aiState_ == PredatorAIState::HitReact;
  }
  PredatorAIState GetAIState() const { return aiState_; }
  EnemyType GetEnemyType() const { return enemyType_; }
  const char *GetEnemyTypeName() const;
  const char *GetAIStateName() const;
  const char *GetAnimStateName() const;
  float GetHealth() const { return health_; }
  float GetMaxHealth() const { return maxHealth_; }
  Vector3 GetPosition() const { return position_; }
  Vector3 GetCenterPosition() const {
    return {position_.x, position_.y + 1.05f, position_.z};
  }
  float GetYaw() const { return yaw_; }
  float GetHitFlashTimer() const { return hitFlashTimer_; }
  float GetDeathBannerTimer() const { return deathBannerTimer_; }
  int GetAttacksLanded() const { return attacksLanded_; }
  int GetHitsTaken() const { return hitsTaken_; }

 private:
  void SetAIState(PredatorAIState next);
  void SetAnimState(PredatorAnimState next, float blendDur = 0.16f, bool restart = false);
  bool HasLineOfSight(const PlayerState &player, const EnvironmentSystem &env) const;
  Vector3 ComputeSteeredDir(Vector3 desiredDir, const EnvironmentSystem &env) const;
  void MoveWithTerrainAndObstacles(Vector3 moveDir, float speed, float dt,
                                   const EnvironmentSystem &env);
  void UpdateAnimation(float dt);
  Matrix GetWorldTransform() const;

  Model model_{};
  ModelAnimation *animations_{nullptr};
  int animCount_{0};
  std::array<int, static_cast<size_t>(PredatorAnimState::Count)> clipIndex_{};

  bool loaded_{false};
  Vector3 homePos_{};
  Vector3 position_{};
  Vector3 velocity_{};
  float yaw_{0.0f};
  float targetYaw_{0.0f};

  PredatorAIState aiState_{PredatorAIState::Idle};
  PredatorAIState returnStateAfterHit_{PredatorAIState::Chase};
  PredatorAnimState animState_{PredatorAnimState::Idle};
  PredatorAnimState prevAnimState_{PredatorAnimState::Idle};

  float currentFrame_{0.0f};
  float prevFrame_{0.0f};
  float currentRate_{24.0f};
  float prevRate_{24.0f};
  bool currentLoop_{true};
  bool prevLoop_{true};
  float blendFactor_{1.0f};
  float blendDuration_{0.16f};

  EnemyType enemyType_{EnemyType::Predator};
  float modelScale_{1.0f};
  float chaseSpeed_{5.35f};
  float attackDamage_{22.0f};
  float attackRange_{2.40f};
  float rangedCooldown_{0.0f};
  bool hasPendingShot_{false};
  Vector3 pendingShotOrigin_{};
  Vector3 pendingShotDir_{};
  Color tintColor_{WHITE};

  float health_{300.0f};
  float maxHealth_{300.0f};
  float stateTimer_{0.0f};
  float losLostTimer_{0.0f};
  float attackCooldown_{0.0f};
  bool attackDamageDealt_{false};
  float hitStaggerCooldown_{0.0f};
  float hitFlashTimer_{0.0f};
  float deathBannerTimer_{0.0f};
  float idleSoundTimer_{2.5f};
  float stepSoundTimer_{0.0f};
  int patrolIdx_{0};
  Vector3 lastKnownPlayerPos_{};

  int attacksLanded_{0};
  int hitsTaken_{0};
};
