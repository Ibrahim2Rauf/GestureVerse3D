#include "XenoraPredator.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "Player.hpp"
#include "Terrain.hpp"
#include "raymath.h"

namespace {

constexpr float kPredatorRadius = 0.62f;
constexpr float kPredatorHeight = 2.05f;
constexpr float kPatrolSpeed = 2.15f;
constexpr float kInvestigateSpeed = 2.75f;
constexpr float kChaseSpeed = 5.35f;
constexpr float kTurnSpeed = 8.5f;
constexpr float kDetectRange = 20.5f;
constexpr float kSprintDetectRange = 25.5f;
constexpr float kProximitySenseRange = 5.5f;
constexpr float kLoseTargetRange = 29.0f;
constexpr float kAttackEnterRange = 2.40f;
constexpr float kAttackReachRange = 2.75f;
constexpr float kAttackDamage = 22.0f;
constexpr float kAttackCooldownDuration = 1.60f;
constexpr float kWalkStride = 1.800f;
constexpr float kRunStride = 1.978f;

std::string ToLowerStr(const char *s) {
  std::string out = s ? s : "";
  for (char &c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

bool RaySphere(Vector3 start, Vector3 end, Vector3 center, float radius,
               float &outT, Vector3 &outPos, Vector3 &outNormal) {
  const Vector3 d = Vector3Subtract(end, start);
  const float a = Vector3DotProduct(d, d);
  if (a < 1e-8f) return false;
  const Vector3 m = Vector3Subtract(start, center);
  const float b = Vector3DotProduct(m, d);
  const float c = Vector3DotProduct(m, m) - radius * radius;
  if (c > 0.0f && b > 0.0f) return false;
  const float disc = b * b - a * c;
  if (disc < 0.0f) return false;
  float t = (-b - std::sqrt(disc)) / a;
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) return false;
  outT = t;
  outPos = Vector3Add(start, Vector3Scale(d, t));
  const Vector3 n = Vector3Subtract(outPos, center);
  const float nLen = Vector3Length(n);
  outNormal = (nLen > 1e-4f) ? Vector3Scale(n, 1.0f / nLen) : Vector3{0.0f, 1.0f, 0.0f};
  return true;
}

}  // namespace

bool XenoraPredator::Load(const char *glbPath, Shader sceneShader) {
  Unload();
  clipIndex_.fill(-1);

  model_ = LoadModel(glbPath);
  if (model_.meshCount <= 0) {
    TraceLog(LOG_WARNING, "XenoraPredator: failed to load model %s", glbPath);
    return false;
  }

  for (int i = 0; i < model_.meshCount; ++i) {
    if (model_.meshes[i].tangents == nullptr) {
      GenMeshTangents(&model_.meshes[i]);
    }
  }
  for (int i = 0; i < model_.materialCount; ++i) {
    model_.materials[i].shader = sceneShader;
  }

  animations_ = LoadModelAnimations(glbPath, &animCount_);
  for (int i = 0; i < animCount_; ++i) {
    const std::string name = ToLowerStr(animations_[i].name);
    if (name == "idle") clipIndex_[static_cast<size_t>(PredatorAnimState::Idle)] = i;
    else if (name == "walk") clipIndex_[static_cast<size_t>(PredatorAnimState::Walk)] = i;
    else if (name == "run") clipIndex_[static_cast<size_t>(PredatorAnimState::Run)] = i;
    else if (name == "roar") clipIndex_[static_cast<size_t>(PredatorAnimState::Roar)] = i;
    else if (name == "attack") clipIndex_[static_cast<size_t>(PredatorAnimState::Attack)] = i;
    else if (name == "hit") clipIndex_[static_cast<size_t>(PredatorAnimState::Hit)] = i;
    else if (name == "death") clipIndex_[static_cast<size_t>(PredatorAnimState::Death)] = i;

    TraceLog(LOG_INFO, "Predator clip '%s': frames=%d",
             animations_[i].name, animations_[i].keyframeCount);
  }

  loaded_ = (clipIndex_[static_cast<size_t>(PredatorAnimState::Idle)] >= 0);
  if (loaded_) {
    const int idleIdx = clipIndex_[static_cast<size_t>(PredatorAnimState::Idle)];
    UpdateModelAnimation(model_, animations_[idleIdx], 0.0f);
  }
  return loaded_;
}

void XenoraPredator::Unload() {
  if (animations_ != nullptr) {
    UnloadModelAnimations(animations_, animCount_);
    animations_ = nullptr;
    animCount_ = 0;
  }
  if (model_.meshCount > 0) {
    UnloadModel(model_);
  }
  model_ = {};
  clipIndex_.fill(-1);
  loaded_ = false;
}

void XenoraPredator::Spawn(Vector3 spawnPos, const EnvironmentSystem &environment,
                           EnemyType type) {
  enemyType_ = type;
  switch (type) {
    case EnemyType::Crawler:
      modelScale_ = 0.78f;
      maxHealth_ = 120.0f;
      chaseSpeed_ = 6.60f;
      attackDamage_ = 14.0f;
      attackRange_ = 2.15f;
      tintColor_ = Color{145, 255, 195, 255};
      break;
    case EnemyType::Sentinel:
      modelScale_ = 1.08f;
      maxHealth_ = 220.0f;
      chaseSpeed_ = 3.60f;
      attackDamage_ = 16.0f;
      attackRange_ = 14.0f;
      tintColor_ = Color{215, 130, 255, 255};
      break;
    case EnemyType::Brute:
      modelScale_ = 1.38f;
      maxHealth_ = 480.0f;
      chaseSpeed_ = 3.80f;
      attackDamage_ = 35.0f;
      attackRange_ = 2.95f;
      tintColor_ = Color{255, 170, 95, 255};
      break;
    case EnemyType::Boss:
      modelScale_ = 2.35f;
      maxHealth_ = 780.0f;
      chaseSpeed_ = 4.65f;
      attackDamage_ = 38.0f;
      attackRange_ = 3.90f;
      tintColor_ = Color{255, 85, 125, 255};
      break;
    case EnemyType::Predator:
    default:
      modelScale_ = 1.00f;
      maxHealth_ = 300.0f;
      chaseSpeed_ = 5.35f;
      attackDamage_ = 22.0f;
      attackRange_ = 2.40f;
      tintColor_ = WHITE;
      break;
  }

  Vector3 p = spawnPos;
  p.y = GetValleyTerrainHeight(p.x, p.z);
  environment.ResolveCylinderCollision(p, kPredatorRadius * modelScale_,
                                       kPredatorHeight * modelScale_);
  p.y = GetValleyTerrainHeight(p.x, p.z);

  homePos_ = p;
  position_ = p;
  velocity_ = {0.0f, 0.0f, 0.0f};
  yaw_ = 0.0f;  // Facing +Z toward player spawn
  targetYaw_ = 0.0f;

  health_ = maxHealth_;
  stateTimer_ = 1.4f;
  losLostTimer_ = 0.0f;
  attackCooldown_ = 0.0f;
  rangedCooldown_ = 1.0f;
  hasPendingShot_ = false;
  attackDamageDealt_ = false;
  hitStaggerCooldown_ = 0.0f;
  hitFlashTimer_ = 0.0f;
  deathBannerTimer_ = 0.0f;
  idleSoundTimer_ = 2.0f;
  stepSoundTimer_ = 0.0f;
  patrolIdx_ = 0;
  lastKnownPlayerPos_ = p;
  attacksLanded_ = 0;
  hitsTaken_ = 0;

  aiState_ = PredatorAIState::Idle;
  returnStateAfterHit_ = PredatorAIState::Chase;
  SetAnimState(PredatorAnimState::Idle, 0.0f, true);
  if (loaded_) {
    const int idx = clipIndex_[static_cast<size_t>(PredatorAnimState::Idle)];
    if (idx >= 0) UpdateModelAnimation(model_, animations_[idx], 0.0f);
  }
}

void XenoraPredator::SetAIState(PredatorAIState next) {
  if (aiState_ == next) return;
  aiState_ = next;
  stateTimer_ = 0.0f;
  switch (next) {
    case PredatorAIState::Idle:
      stateTimer_ = 2.0f;
      SetAnimState(PredatorAnimState::Idle, 0.20f);
      break;
    case PredatorAIState::Patrol:
      stateTimer_ = 6.5f;
      SetAnimState(PredatorAnimState::Walk, 0.22f);
      break;
    case PredatorAIState::Alert:
      stateTimer_ = 0.85f;
      SetAnimState(PredatorAnimState::Roar, 0.14f, true);
      break;
    case PredatorAIState::Chase:
      SetAnimState(PredatorAnimState::Run, 0.16f);
      break;
    case PredatorAIState::Investigate:
      stateTimer_ = 3.2f;
      SetAnimState(PredatorAnimState::Walk, 0.18f);
      break;
    case PredatorAIState::Attack:
      stateTimer_ = 1.05f;
      attackDamageDealt_ = false;
      SetAnimState(PredatorAnimState::Attack, 0.10f, true);
      break;
    case PredatorAIState::HitReact:
      stateTimer_ = 0.36f;
      SetAnimState(PredatorAnimState::Hit, 0.08f, true);
      break;
    case PredatorAIState::Death:
      stateTimer_ = 0.0f;
      deathBannerTimer_ = 3.5f;
      SetAnimState(PredatorAnimState::Death, 0.12f, true);
      break;
  }
}

void XenoraPredator::SetAnimState(PredatorAnimState next, float blendDur, bool restart) {
  if (animState_ == next && !restart) return;
  const int nextIdx = clipIndex_[static_cast<size_t>(next)];
  if (nextIdx < 0) return;
  prevAnimState_ = animState_;
  prevFrame_ = currentFrame_;
  prevRate_ = currentRate_;
  prevLoop_ = currentLoop_;
  animState_ = next;
  currentFrame_ = 0.0f;
  blendFactor_ = (blendDur <= 0.01f) ? 1.0f : 0.0f;
  blendDuration_ = std::max(0.04f, blendDur);
}

bool XenoraPredator::HasLineOfSight(const PlayerState &player,
                                    const EnvironmentSystem &env) const {
  const Vector3 eyePos = {position_.x, position_.y + 1.55f, position_.z};
  const Vector3 targetPos = {player.position.x, player.position.y + 0.35f, player.position.z};
  Vector3 hitPos{};
  Vector3 hitNormal{};
  return !env.Raycast(eyePos, targetPos, 0.12f, hitPos, hitNormal);
}

Vector3 XenoraPredator::ComputeSteeredDir(Vector3 desiredDir,
                                          const EnvironmentSystem &env) const {
  desiredDir.y = 0.0f;
  const float len = Vector3Length(desiredDir);
  if (len < 1e-4f) return {0.0f, 0.0f, 0.0f};
  desiredDir = Vector3Scale(desiredDir, 1.0f / len);

  // 3-ray obstacle avoidance feelers
  const Vector3 probeOrigin = {position_.x, position_.y + 0.85f, position_.z};
  const float probeDist = 2.6f;
  Vector3 hitP{}, hitN{};
  if (!env.Raycast(probeOrigin, Vector3Add(probeOrigin, Vector3Scale(desiredDir, probeDist)),
                   kPredatorRadius * 0.75f, hitP, hitN)) {
    return desiredDir;
  }

  // Test +-40 deg and +-75 deg alternatives and pick first clear direction
  const float angles[] = {0.70f, -0.70f, 1.30f, -1.30f};
  for (float a : angles) {
    const float c = std::cos(a);
    const float s = std::sin(a);
    const Vector3 cand = {desiredDir.x * c - desiredDir.z * s, 0.0f,
                          desiredDir.x * s + desiredDir.z * c};
    if (!env.Raycast(probeOrigin, Vector3Add(probeOrigin, Vector3Scale(cand, probeDist)),
                     kPredatorRadius * 0.65f, hitP, hitN)) {
      return cand;
    }
  }
  return desiredDir;
}

void XenoraPredator::MoveWithTerrainAndObstacles(Vector3 moveDir, float speed, float dt,
                                                 const EnvironmentSystem &env) {
  const float len = std::sqrt(moveDir.x * moveDir.x + moveDir.z * moveDir.z);
  if (len > 1e-4f && speed > 0.01f) {
    const Vector3 dir = {moveDir.x / len, 0.0f, moveDir.z / len};
    targetYaw_ = std::atan2(dir.x, dir.z);
    const float turnAlpha = 1.0f - std::exp(-kTurnSpeed * dt);
    yaw_ = WrapAnglePi(yaw_ + WrapAnglePi(targetYaw_ - yaw_) * turnAlpha);

    const float accel = 1.0f - std::exp(-12.0f * dt);
    velocity_.x += (dir.x * speed - velocity_.x) * accel;
    velocity_.z += (dir.z * speed - velocity_.z) * accel;
  } else {
    const float decel = std::exp(-14.0f * dt);
    velocity_.x *= decel;
    velocity_.z *= decel;
  }

  position_.x += velocity_.x * dt;
  position_.z += velocity_.z * dt;
  env.ResolveCylinderCollision(position_, kPredatorRadius, kPredatorHeight);
  position_.y = GetValleyTerrainHeight(position_.x, position_.z);
}

void XenoraPredator::Update(float dt, PlayerState &player, const EnvironmentSystem &env,
                            const Camera3D &camera, AudioSystem *audio) {
  if (!loaded_ || dt <= 0.0f) return;

  hitFlashTimer_ = std::max(0.0f, hitFlashTimer_ - dt);
  hitStaggerCooldown_ = std::max(0.0f, hitStaggerCooldown_ - dt);
  attackCooldown_ = std::max(0.0f, attackCooldown_ - dt);
  deathBannerTimer_ = std::max(0.0f, deathBannerTimer_ - dt);

  if (aiState_ == PredatorAIState::Death) {
    velocity_ = {0.0f, 0.0f, 0.0f};
    UpdateAnimation(dt);
    return;
  }

  const Vector3 toPlayer = {player.position.x - position_.x, 0.0f,
                            player.position.z - position_.z};
  const float distToPlayer = Vector3Length(toPlayer);
  const bool hasLOS = !player.isDead && HasLineOfSight(player, env);
  const float detectDist =
      (player.isSprinting || player.isSliding) ? kSprintDetectRange : kDetectRange;
  const bool playerDetected =
      !player.isDead &&
      ((distToPlayer <= detectDist && hasLOS) || distToPlayer <= kProximitySenseRange);

  switch (aiState_) {
    case PredatorAIState::Idle: {
      MoveWithTerrainAndObstacles({0.0f, 0.0f, 0.0f}, 0.0f, dt, env);
      idleSoundTimer_ -= dt;
      if (idleSoundTimer_ <= 0.0f) {
        idleSoundTimer_ = 4.2f;
        if (audio) audio->PlaySpatial(GameSoundId::PredatorIdle, position_, camera, 0.45f, 28.0f);
      }
      if (playerDetected) {
        lastKnownPlayerPos_ = player.position;
        SetAIState(PredatorAIState::Alert);
        if (audio) audio->PlaySpatial(GameSoundId::PredatorRoar, position_, camera, 0.80f, 38.0f);
        break;
      }
      stateTimer_ -= dt;
      if (stateTimer_ <= 0.0f) {
        patrolIdx_ = (patrolIdx_ + 1) % 4;
        SetAIState(PredatorAIState::Patrol);
      }
      break;
    }

    case PredatorAIState::Patrol: {
      static constexpr Vector3 kOffsets[4] = {
          {5.5f, 0.0f, 2.5f},
          {3.0f, 0.0f, -5.0f},
          {-5.5f, 0.0f, -2.5f},
          {-3.0f, 0.0f, 5.0f},
      };
      const Vector3 wp = Vector3Add(homePos_, kOffsets[patrolIdx_ % 4]);
      const Vector3 toWp = {wp.x - position_.x, 0.0f, wp.z - position_.z};
      const float wpDist = Vector3Length(toWp);
      if (playerDetected) {
        lastKnownPlayerPos_ = player.position;
        SetAIState(PredatorAIState::Alert);
        if (audio) audio->PlaySpatial(GameSoundId::PredatorRoar, position_, camera, 0.80f, 38.0f);
        break;
      }
      if (wpDist < 1.1f || stateTimer_ <= 0.0f) {
        SetAIState(PredatorAIState::Idle);
      } else {
        stateTimer_ -= dt;
        const Vector3 dir = ComputeSteeredDir(toWp, env);
        MoveWithTerrainAndObstacles(dir, kPatrolSpeed, dt, env);
      }
      break;
    }

    case PredatorAIState::Alert: {
      MoveWithTerrainAndObstacles({0.0f, 0.0f, 0.0f}, 0.0f, dt, env);
      if (distToPlayer > 0.05f) {
        targetYaw_ = std::atan2(toPlayer.x, toPlayer.z);
        yaw_ = WrapAnglePi(yaw_ + WrapAnglePi(targetYaw_ - yaw_) * (1.0f - std::exp(-10.0f * dt)));
      }
      stateTimer_ -= dt;
      if (stateTimer_ <= 0.0f) {
        SetAIState(PredatorAIState::Chase);
      }
      break;
    }

    case PredatorAIState::Chase: {
      if (player.isDead) {
        SetAIState(PredatorAIState::Idle);
        break;
      }
      if (hasLOS) {
        lastKnownPlayerPos_ = player.position;
        losLostTimer_ = 0.0f;
      } else {
        losLostTimer_ += dt;
      }

      if (distToPlayer > kLoseTargetRange || losLostTimer_ > 1.6f) {
        SetAIState(PredatorAIState::Investigate);
        break;
      }

      if (enemyType_ == EnemyType::Sentinel) {
        rangedCooldown_ = std::max(0.0f, rangedCooldown_ - dt);
        if (distToPlayer > 0.05f) {
          targetYaw_ = std::atan2(toPlayer.x, toPlayer.z);
          yaw_ = WrapAnglePi(yaw_ + WrapAnglePi(targetYaw_ - yaw_) * (1.0f - std::exp(-8.0f * dt)));
        }
        if (distToPlayer <= 19.0f && hasLOS && rangedCooldown_ <= 0.0f) {
          rangedCooldown_ = 2.20f;
          hasPendingShot_ = true;
          pendingShotOrigin_ = {position_.x, position_.y + 1.45f * modelScale_, position_.z};
          const Vector3 aimTarget = {player.position.x, player.position.y + 0.25f, player.position.z};
          pendingShotDir_ = Vector3Normalize(Vector3Subtract(aimTarget, pendingShotOrigin_));
        }
        if (distToPlayer > 14.5f) {
          const Vector3 dir = ComputeSteeredDir(toPlayer, env);
          MoveWithTerrainAndObstacles(dir, chaseSpeed_, dt, env);
        } else {
          MoveWithTerrainAndObstacles({0.0f, 0.0f, 0.0f}, 0.0f, dt, env);
        }
        break;
      }

      if (distToPlayer <= attackRange_ && attackCooldown_ <= 0.0f) {
        SetAIState(PredatorAIState::Attack);
        if (audio) audio->PlaySpatial(GameSoundId::PredatorAttack, position_, camera, 0.80f, 26.0f);
        break;
      }

      const Vector3 dir = ComputeSteeredDir(toPlayer, env);
      MoveWithTerrainAndObstacles(dir, chaseSpeed_, dt, env);
      stepSoundTimer_ -= dt;
      if (stepSoundTimer_ <= 0.0f) {
        stepSoundTimer_ = 0.34f;
        if (audio) audio->PlaySpatial(GameSoundId::PredatorStep, position_, camera, 0.48f, 26.0f);
      }
      break;
    }

    case PredatorAIState::Investigate: {
      if (playerDetected) {
        lastKnownPlayerPos_ = player.position;
        SetAIState(PredatorAIState::Chase);
        break;
      }
      const Vector3 toLast = {lastKnownPlayerPos_.x - position_.x, 0.0f,
                              lastKnownPlayerPos_.z - position_.z};
      const float dLast = Vector3Length(toLast);
      if (dLast > 1.3f) {
        const Vector3 dir = ComputeSteeredDir(toLast, env);
        MoveWithTerrainAndObstacles(dir, kInvestigateSpeed, dt, env);
      } else {
        MoveWithTerrainAndObstacles({0.0f, 0.0f, 0.0f}, 0.0f, dt, env);
        // Look around while searching
        yaw_ = WrapAnglePi(yaw_ + std::sin(stateTimer_ * 2.5f) * 1.4f * dt);
        stateTimer_ -= dt;
        if (stateTimer_ <= 0.0f) {
          SetAIState(PredatorAIState::Patrol);
        }
      }
      break;
    }

    case PredatorAIState::Attack: {
      MoveWithTerrainAndObstacles({0.0f, 0.0f, 0.0f}, 0.0f, dt, env);
      if (distToPlayer > 0.05f) {
        targetYaw_ = std::atan2(toPlayer.x, toPlayer.z);
        yaw_ = WrapAnglePi(yaw_ + WrapAnglePi(targetYaw_ - yaw_) * (1.0f - std::exp(-11.0f * dt)));
      }
      stateTimer_ -= dt;
      // Strike window around mid-swipe (elapsed 0.38s .. 0.60s of 1.05s) + frontal claw arc check
      const float elapsed = 1.05f - stateTimer_;
      if (!attackDamageDealt_ && elapsed >= 0.38f && elapsed <= 0.60f) {
        const Vector3 predFwd = {std::sin(yaw_), 0.0f, std::cos(yaw_)};
        const Vector3 toPlDir =
            (distToPlayer > 0.05f) ? Vector3Scale(toPlayer, 1.0f / distToPlayer) : predFwd;
        const float frontDot = Vector3DotProduct(predFwd, toPlDir);
        if (!player.isDead && distToPlayer <= (attackRange_ + 0.35f) && frontDot > 0.25f) {
          attackDamageDealt_ = true;
          ++attacksLanded_;
          const float dmgMult = player.isShieldActive ? 0.25f : 1.0f;
          player.health = std::max(0.0f, player.health - attackDamage_ * dmgMult);
          player.damageFlashTimer = 0.45f;
          if (player.health <= 0.0f) {
            player.isDead = true;
          }
          if (audio) audio->PlayUI(GameSoundId::PlayerHit, 0.80f);
        }
      }
      if (stateTimer_ <= 0.0f) {
        attackCooldown_ = kAttackCooldownDuration;
        SetAIState(player.isDead ? PredatorAIState::Idle : PredatorAIState::Chase);
      }
      break;
    }

    case PredatorAIState::HitReact: {
      MoveWithTerrainAndObstacles({0.0f, 0.0f, 0.0f}, 0.0f, dt, env);
      stateTimer_ -= dt;
      if (stateTimer_ <= 0.0f) {
        SetAIState(returnStateAfterHit_);
      }
      break;
    }

    case PredatorAIState::Death:
      break;
  }

  UpdateAnimation(dt);
}

void XenoraPredator::UpdateAnimation(float dt) {
  const int curIdx = clipIndex_[static_cast<size_t>(animState_)];
  if (curIdx < 0 || curIdx >= animCount_) return;

  const int curKeyframes = animations_[curIdx].keyframeCount;
  const float curSpan = (curKeyframes > 1) ? static_cast<float>(curKeyframes - 1) : 1.0f;
  const float horizSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);

  float rate = 24.0f;
  bool loop = true;
  switch (animState_) {
    case PredatorAnimState::Idle:
      rate = 24.0f;
      loop = true;
      break;
    case PredatorAnimState::Walk:
      rate = std::clamp(horizSpeed / kWalkStride, 0.6f, 2.0f) * curSpan;
      loop = true;
      break;
    case PredatorAnimState::Run:
      rate = std::clamp(horizSpeed / kRunStride, 1.3f, 3.0f) * curSpan;
      loop = true;
      break;
    case PredatorAnimState::Roar:
      rate = curSpan / 0.85f;
      loop = false;
      break;
    case PredatorAnimState::Attack:
      rate = curSpan / 1.05f;
      loop = false;
      break;
    case PredatorAnimState::Hit:
      rate = curSpan / 0.42f;
      loop = false;
      break;
    case PredatorAnimState::Death:
      rate = curSpan / 1.35f;
      loop = false;
      break;
    default:
      break;
  }

  currentRate_ = rate;
  currentLoop_ = loop;
  currentFrame_ += currentRate_ * dt;
  if (currentLoop_) {
    if (curSpan > 0.0f) {
      currentFrame_ = std::fmod(currentFrame_, curSpan);
      if (currentFrame_ < 0.0f) currentFrame_ += curSpan;
    }
  } else {
    currentFrame_ = std::clamp(currentFrame_, 0.0f, curSpan);
  }

  const int prevIdx = clipIndex_[static_cast<size_t>(prevAnimState_)];
  if (blendFactor_ < 1.0f && prevIdx >= 0 && prevIdx < animCount_) {
    const float prevSpan = (animations_[prevIdx].keyframeCount > 1)
                               ? static_cast<float>(animations_[prevIdx].keyframeCount - 1)
                               : 1.0f;
    prevFrame_ += prevRate_ * dt;
    if (prevLoop_ && prevSpan > 0.0f) {
      prevFrame_ = std::fmod(prevFrame_, prevSpan);
    } else {
      prevFrame_ = std::clamp(prevFrame_, 0.0f, prevSpan);
    }
    blendFactor_ = std::min(1.0f, blendFactor_ + dt / blendDuration_);
    if (blendFactor_ < 0.999f) {
      UpdateModelAnimationEx(model_, animations_[prevIdx], prevFrame_,
                             animations_[curIdx], currentFrame_, blendFactor_);
      return;
    }
  }

  blendFactor_ = 1.0f;
  UpdateModelAnimation(model_, animations_[curIdx], currentFrame_);
}

bool XenoraPredator::RaycastHit(Vector3 start, Vector3 end, float boltRadius,
                                float &outT, Vector3 &outPos,
                                Vector3 &outNormal) const {
  if (!IsAlive()) return false;

  const Vector3 torsoCenter = {position_.x, position_.y + 1.00f, position_.z};
  const Vector3 headCenter = {position_.x, position_.y + 1.62f, position_.z};

  float bestT = 2.0f;
  Vector3 bestPos{}, bestNorm{};
  bool hit = false;

  float t0 = 2.0f;
  Vector3 p0{}, n0{};
  if (RaySphere(start, end, torsoCenter, 0.68f + boltRadius, t0, p0, n0) && t0 < bestT) {
    bestT = t0;
    bestPos = p0;
    bestNorm = n0;
    hit = true;
  }

  float t1 = 2.0f;
  Vector3 p1{}, n1{};
  if (RaySphere(start, end, headCenter, 0.48f + boltRadius, t1, p1, n1) && t1 < bestT) {
    bestT = t1;
    bestPos = p1;
    bestNorm = n1;
    hit = true;
  }

  if (hit) {
    outT = bestT;
    outPos = bestPos;
    outNormal = bestNorm;
  }
  return hit;
}

float XenoraPredator::ApplyDamage(float amount, Vector3 hitPos, Vector3 attackerPos,
                                  const Camera3D &camera, AudioSystem *audio) {
  (void)hitPos;
  if (!IsAlive() || amount <= 0.0f) return 0.0f;

  const float prevHealth = health_;
  health_ = std::max(0.0f, health_ - amount);
  const float actualDamage = prevHealth - health_;
  hitFlashTimer_ = 0.14f;
  ++hitsTaken_;
  lastKnownPlayerPos_ = attackerPos;

  if (health_ <= 0.0f) {
    SetAIState(PredatorAIState::Death);
    if (audio) audio->PlaySpatial(GameSoundId::PredatorDeath, position_, camera, 0.85f, 38.0f);
    return actualDamage;
  }

  if (audio) audio->PlaySpatial(GameSoundId::PredatorHit, position_, camera, 0.78f, 36.0f);

  if (hitStaggerCooldown_ <= 0.0f && aiState_ != PredatorAIState::Attack) {
    hitStaggerCooldown_ = 1.15f;
    returnStateAfterHit_ = PredatorAIState::Chase;
    SetAIState(PredatorAIState::HitReact);
  } else if (aiState_ == PredatorAIState::Idle || aiState_ == PredatorAIState::Patrol ||
             aiState_ == PredatorAIState::Investigate) {
    SetAIState(PredatorAIState::Chase);
  }
  return actualDamage;
}

bool XenoraPredator::ConsumePendingRangedShot(Vector3 &outOrigin, Vector3 &outDir) {
  if (!hasPendingShot_) return false;
  hasPendingShot_ = false;
  outOrigin = pendingShotOrigin_;
  outDir = pendingShotDir_;
  return true;
}

Matrix XenoraPredator::GetWorldTransform() const {
  const Matrix mScale = MatrixScale(modelScale_, modelScale_, modelScale_);
  const Matrix mRot = MatrixRotateY(yaw_);
  const Matrix mTrans = MatrixTranslate(position_.x, position_.y, position_.z);
  return MatrixMultiply(MatrixMultiply(mScale, mRot), mTrans);
}

void XenoraPredator::Draw(Shader shader, bool shadowPass) const {
  if (!loaded_) return;
  Model &mutableModel = const_cast<Model &>(model_);
  for (int i = 0; i < mutableModel.materialCount; ++i) {
    mutableModel.materials[i].shader = shader;
  }
  mutableModel.transform = GetWorldTransform();
  const Color tint =
      (!shadowPass && hitFlashTimer_ > 0.0f) ? Color{150, 240, 255, 255}
                                             : (shadowPass ? WHITE : tintColor_);
  DrawModel(mutableModel, {0.0f, 0.0f, 0.0f}, 1.0f, tint);
}

const char *XenoraPredator::GetEnemyTypeName() const {
  switch (enemyType_) {
    case EnemyType::Crawler:  return "XENORA CRAWLER";
    case EnemyType::Sentinel: return "XENORA SENTINEL";
    case EnemyType::Brute:    return "XENORA BRUTE";
    case EnemyType::Boss:     return "XENORA OVERLORD (BOSS)";
    case EnemyType::Predator:
    default:                  return "XENORA PREDATOR";
  }
}

const char *XenoraPredator::GetAIStateName() const {
  switch (aiState_) {
    case PredatorAIState::Idle:        return "Idle";
    case PredatorAIState::Patrol:      return "Patrol";
    case PredatorAIState::Alert:       return "Alert";
    case PredatorAIState::Chase:       return "Chase";
    case PredatorAIState::Investigate: return "Investigate";
    case PredatorAIState::Attack:      return "Attack";
    case PredatorAIState::HitReact:    return "HitReact";
    case PredatorAIState::Death:       return "Death";
    default:                           return "Unknown";
  }
}

const char *XenoraPredator::GetAnimStateName() const {
  switch (animState_) {
    case PredatorAnimState::Idle:   return "Idle";
    case PredatorAnimState::Walk:   return "Walk";
    case PredatorAnimState::Run:    return "Run";
    case PredatorAnimState::Roar:   return "Roar";
    case PredatorAnimState::Attack: return "Attack";
    case PredatorAnimState::Hit:    return "Hit";
    case PredatorAnimState::Death:  return "Death";
    default:                        return "Unknown";
  }
}
