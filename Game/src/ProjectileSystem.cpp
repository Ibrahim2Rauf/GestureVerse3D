#include "ProjectileSystem.hpp"

#include <algorithm>
#include <cmath>

#include "Terrain.hpp"
#include "raymath.h"
#include "rlgl.h"

namespace {

float NextRand01(unsigned int &state) {
  state = state * 1664525u + 1013904223u;
  return static_cast<float>((state >> 8) & 0x00FFFFFFu) / 16777216.0f;
}

bool SegmentSphereIntersect(Vector3 p0, Vector3 p1, Vector3 center, float radius,
                            float &outT, Vector3 &outPos, Vector3 &outNormal) {
  const Vector3 d = Vector3Subtract(p1, p0);
  const Vector3 m = Vector3Subtract(p0, center);
  const float a = Vector3DotProduct(d, d);
  if (a < 1e-8f) {
    if (Vector3LengthSqr(m) <= radius * radius) {
      outT = 0.0f;
      outPos = p0;
      const float len = Vector3Length(m);
      outNormal = (len > 1e-4f) ? Vector3Scale(m, 1.0f / len) : Vector3{0.0f, 1.0f, 0.0f};
      return true;
    }
    return false;
  }

  const float b = 2.0f * Vector3DotProduct(m, d);
  const float c = Vector3DotProduct(m, m) - radius * radius;
  if (c <= 0.0f) {
    outT = 0.0f;
    outPos = p0;
    const float len = Vector3Length(m);
    outNormal = (len > 1e-4f) ? Vector3Scale(m, 1.0f / len) : Vector3{0.0f, 1.0f, 0.0f};
    return true;
  }

  const float disc = b * b - 4.0f * a * c;
  if (disc < 0.0f) return false;

  const float t = (-b - std::sqrt(disc)) / (2.0f * a);
  if (t < 0.0f || t > 1.0f) return false;

  outT = t;
  outPos = Vector3Add(p0, Vector3Scale(d, t));
  const Vector3 n = Vector3Subtract(outPos, center);
  const float nLen = Vector3Length(n);
  outNormal = (nLen > 1e-4f) ? Vector3Scale(n, 1.0f / nLen) : Vector3{0.0f, 1.0f, 0.0f};
  return true;
}

Vector3 GetTerrainNormalAt(float x, float z) {
  constexpr float kEps = 0.18f;
  const float hL = GetValleyTerrainHeight(x - kEps, z);
  const float hR = GetValleyTerrainHeight(x + kEps, z);
  const float hD = GetValleyTerrainHeight(x, z - kEps);
  const float hU = GetValleyTerrainHeight(x, z + kEps);
  return Vector3Normalize({hL - hR, 2.0f * kEps, hD - hU});
}

Matrix BuildOrientationFromZ(Vector3 forwardDir) {
  const Vector3 f = Vector3Normalize(forwardDir);
  const Vector3 worldUp = (std::fabs(f.y) < 0.96f) ? Vector3{0.0f, 1.0f, 0.0f}
                                                   : Vector3{0.0f, 0.0f, 1.0f};
  const Vector3 r = Vector3Normalize(Vector3CrossProduct(worldUp, f));
  const Vector3 u = Vector3Normalize(Vector3CrossProduct(f, r));
  return Matrix{
      r.x, u.x, f.x, 0.0f,
      r.y, u.y, f.y, 0.0f,
      r.z, u.z, f.z, 0.0f,
      0.0f, 0.0f, 0.0f, 1.0f,
  };
}

}  // namespace

bool ProjectileSystem::Init(const WeaponConfig &config) {
  Unload();
  config_ = config;

  // Reusable lit meshes for Xenora-7 practice pylons (sleek pedestal + thin orbital collar + glowing core)
  pylonBaseMesh_ = GenMeshCylinder(0.20f, 0.96f, 12);
  pylonRingMesh_ = GenMeshTorus(0.065f, 0.88f, 12, 24);
  targetCoreMesh_ = GenMeshSphere(0.34f, 14, 12);

  // Reusable elongated cylinder & plasma orb meshes for high-visibility cyan energy bolts & sparks
  boltCoreMesh_ = GenMeshCylinder(0.042f, 1.0f, 8);
  boltShellMesh_ = GenMeshCylinder(0.105f, 1.0f, 10);
  impactRingMesh_ = GenMeshTorus(0.065f, 0.92f, 10, 24);
  sphereMesh_ = GenMeshSphere(1.0f, 10, 8);

  litPylonMat_ = LoadMaterialDefault();
  litPylonMat_.maps[MATERIAL_MAP_ALBEDO].color = Color{42, 48, 62, 255};
  litRingMat_ = LoadMaterialDefault();
  litRingMat_.maps[MATERIAL_MAP_ALBEDO].color = Color{98, 112, 134, 255};
  litCoreMat_ = LoadMaterialDefault();
  litCoreMat_.maps[MATERIAL_MAP_ALBEDO].color = Color{20, 224, 255, 255};
  fxMat_ = LoadMaterialDefault();

  ResetTargets();
  initialized_ = true;
  return true;
}

void ProjectileSystem::Unload() {
  if (!initialized_) return;

  UnloadMesh(pylonBaseMesh_);
  UnloadMesh(pylonRingMesh_);
  UnloadMesh(targetCoreMesh_);
  UnloadMesh(boltCoreMesh_);
  UnloadMesh(boltShellMesh_);
  UnloadMesh(impactRingMesh_);
  UnloadMesh(sphereMesh_);

  litPylonMat_.shader.id = rlGetShaderIdDefault();
  litRingMat_.shader.id = rlGetShaderIdDefault();
  litCoreMat_.shader.id = rlGetShaderIdDefault();
  fxMat_.shader.id = rlGetShaderIdDefault();
  UnloadMaterial(litPylonMat_);
  UnloadMaterial(litRingMat_);
  UnloadMaterial(litCoreMat_);
  UnloadMaterial(fxMat_);

  bolts_.fill({});
  impacts_.fill({});
  sparks_.fill({});
  initialized_ = false;
}

void ProjectileSystem::ResetTargets() {
  struct TargetLayout {
    float x;
    float z;
  };
  constexpr TargetLayout kRange[kNumTargets] = {
      {-4.2f, -24.0f},
      { 5.0f, -27.5f},
      {-9.8f, -35.5f},
      { 0.4f, -38.5f},
      {10.8f, -43.0f},
  };

  for (int i = 0; i < kNumTargets; ++i) {
    const float gy = GetValleyTerrainHeight(kRange[i].x, kRange[i].z);
    targets_[i] = PracticeTarget{
        {kRange[i].x, gy, kRange[i].z},
        {kRange[i].x, gy + 1.38f, kRange[i].z},
        0.52f,
        0,
        2,
        true,
        0.0f,
        0.0f,
        0.0f,
    };
  }
}

bool ProjectileSystem::RaycastTargets(Vector3 start, Vector3 end, float radius,
                                      int &outIdx, float &outT, Vector3 &outPos,
                                      Vector3 &outNormal) const {
  bool hit = false;
  float bestT = 2.0f;
  for (int i = 0; i < kNumTargets; ++i) {
    const PracticeTarget &tgt = targets_[i];
    if (!tgt.active) continue;
    float t = 2.0f;
    Vector3 p = {};
    Vector3 n = {};
    if (SegmentSphereIntersect(start, end, tgt.corePos, tgt.radius + radius, t, p, n)) {
      if (t < bestT) {
        bestT = t;
        outIdx = i;
        outT = t;
        outPos = p;
        outNormal = n;
        hit = true;
      }
    }
  }
  return hit;
}

bool ProjectileSystem::RaycastTerrain(Vector3 start, Vector3 end, float radius,
                                      float &outT, Vector3 &outPos,
                                      Vector3 &outNormal) const {
  const Vector3 seg = Vector3Subtract(end, start);
  const float len = Vector3Length(seg);
  if (len < 1e-5f) return false;

  const int steps = std::max(1, static_cast<int>(std::ceil(len / 0.16f)));
  float prevT = 0.0f;
  for (int i = 1; i <= steps; ++i) {
    const float curT = static_cast<float>(i) / static_cast<float>(steps);
    const Vector3 p = Vector3Add(start, Vector3Scale(seg, curT));
    const float h = GetValleyTerrainHeight(p.x, p.z) + radius * 0.5f;
    if (p.y <= h) {
      float lo = prevT;
      float hi = curT;
      for (int b = 0; b < 6; ++b) {
        const float mid = 0.5f * (lo + hi);
        const Vector3 mp = Vector3Add(start, Vector3Scale(seg, mid));
        if (mp.y <= GetValleyTerrainHeight(mp.x, mp.z) + radius * 0.5f) {
          hi = mid;
        } else {
          lo = mid;
        }
      }
      outT = hi;
      outPos = Vector3Add(start, Vector3Scale(seg, hi));
      outPos.y = std::max(outPos.y, GetValleyTerrainHeight(outPos.x, outPos.z) + 0.03f);
      outNormal = GetTerrainNormalAt(outPos.x, outPos.z);
      return true;
    }
    prevT = curT;
  }
  return false;
}

Vector3 ProjectileSystem::ComputeCameraAimPoint(
    const Camera3D &camera, const PlayerState &player,
    const EnvironmentSystem &environment,
    const XenoraPredator *predator) const {
  const Vector3 camFwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
  // Start ray cleanly ahead of Commander Apex so player geometry/feet never steal aim convergence
  const float playerDist = Vector3Distance(camera.position, player.position);
  const float startDist = playerDist + 0.65f;
  constexpr float kMaxAimRange = 140.0f;

  const Vector3 rayStart = Vector3Add(camera.position, Vector3Scale(camFwd, startDist));
  const Vector3 rayEnd = Vector3Add(camera.position, Vector3Scale(camFwd, kMaxAimRange));

  float bestDistSq = kMaxAimRange * kMaxAimRange * 4.0f;
  Vector3 bestPoint = Vector3Add(camera.position, Vector3Scale(camFwd, 95.0f));

  int tgtIdx = -1;
  float tgtT = 0.0f;
  Vector3 hitPos = {};
  Vector3 hitNorm = {};
  if (RaycastTargets(rayStart, rayEnd, 0.04f, tgtIdx, tgtT, hitPos, hitNorm)) {
    const float dSq = Vector3DistanceSqr(rayStart, hitPos);
    if (dSq < bestDistSq) {
      bestDistSq = dSq;
      bestPoint = hitPos;
    }
  }

  if (predator != nullptr && predator->IsAlive()) {
    float predT = 0.0f;
    if (predator->RaycastHit(rayStart, rayEnd, 0.04f, predT, hitPos, hitNorm)) {
      const float dSq = Vector3DistanceSqr(rayStart, hitPos);
      if (dSq < bestDistSq) {
        bestDistSq = dSq;
        bestPoint = hitPos;
      }
    }
  }

  if (environment.Raycast(rayStart, rayEnd, 0.02f, hitPos, hitNorm)) {
    const float dSq = Vector3DistanceSqr(rayStart, hitPos);
    if (dSq < bestDistSq) {
      bestDistSq = dSq;
      bestPoint = hitPos;
    }
  }

  float terT = 0.0f;
  if (RaycastTerrain(rayStart, rayEnd, 0.02f, terT, hitPos, hitNorm)) {
    const float dSq = Vector3DistanceSqr(rayStart, hitPos);
    if (dSq < bestDistSq) {
      bestDistSq = dSq;
      bestPoint = hitPos;
    }
  }

  return bestPoint;
}

void ProjectileSystem::SpawnImpact(Vector3 pos, Vector3 normal, bool targetHit) {
  // Spawn plasma shockwave impact flash
  int slot = 0;
  float oldestAge = -1.0f;
  for (int i = 0; i < kMaxImpacts; ++i) {
    if (!impacts_[i].active) {
      slot = i;
      break;
    }
    if (impacts_[i].age > oldestAge) {
      oldestAge = impacts_[i].age;
      slot = i;
    }
  }
  impacts_[slot] = ImpactFlashFX{
      true,
      Vector3Add(pos, Vector3Scale(normal, 0.04f)),
      normal,
      0.0f,
      targetHit ? 0.24f : 0.18f,
      targetHit,
  };

  // Spawn bright cyan sparks bursting off the surface normal cone
  const int sparkCount = targetHit ? 20 : 12;
  int spawned = 0;
  for (int i = 0; i < kMaxSparks && spawned < sparkCount; ++i) {
    if (sparks_[i].active) continue;
    const Vector3 randVec = {
        NextRand01(rngState_) * 2.0f - 1.0f,
        NextRand01(rngState_) * 2.0f - 1.0f,
        NextRand01(rngState_) * 2.0f - 1.0f,
    };
    Vector3 dir = Vector3Normalize(Vector3Add(Vector3Scale(normal, 1.35f), randVec));
    if (Vector3LengthSqr(dir) < 0.01f) dir = normal;
    const float spd = (targetHit ? 7.5f : 5.5f) + NextRand01(rngState_) * 9.5f;
    sparks_[i] = SparkParticle{
        true,
        Vector3Add(pos, Vector3Scale(normal, 0.05f)),
        Vector3Scale(dir, spd),
        0.0f,
        0.18f + NextRand01(rngState_) * 0.20f,
        0.032f + NextRand01(rngState_) * 0.025f,
        (spawned % 3) == 0,
    };
    ++spawned;
  }
}

void ProjectileSystem::SpawnDamageNumber(Vector3 worldPos, int amount) {
  if (amount <= 0) return;
  int slot = 0;
  float oldestAge = -1.0f;
  for (int i = 0; i < kMaxDamageNumbers; ++i) {
    if (!damageNumbers_[i].active) {
      slot = i;
      break;
    }
    if (damageNumbers_[i].age > oldestAge) {
      oldestAge = damageNumbers_[i].age;
      slot = i;
    }
  }
  const float lateral = (NextRand01(rngState_) * 2.0f - 1.0f) * 0.55f;
  const float depth = (NextRand01(rngState_) * 2.0f - 1.0f) * 0.30f;
  damageNumbers_[slot] = FloatingDamageNumber{
      true,
      {worldPos.x, worldPos.y + 0.35f, worldPos.z},
      {lateral, 1.65f, depth},
      amount,
      0.0f,
      0.88f,
  };
}

bool ProjectileSystem::TryFire(const Camera3D &camera, const PlayerState &player,
                                 PlayerCharacter &character,
                                 PrimaryWeapon &weapon,
                                 const EnvironmentSystem &environment,
                                 ThirdPersonCameraState *camState,
                                 const XenoraPredator *predator) {
  if (!initialized_ || !weapon.loaded || fireCooldownTimer_ > 0.0f) {
    return false;
  }

  const Vector3 camFwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
  const Vector3 aimPoint = ComputeCameraAimPoint(camera, player, environment, predator);
  const Vector3 muzzlePos = weapon.GetMuzzleWorldPos(character, player);

  Vector3 shotDir = Vector3Subtract(aimPoint, muzzlePos);
  const float toAimDist = Vector3Length(shotDir);
  if (toAimDist < 1.2f) {
    shotDir = camFwd;
  } else {
    shotDir = Vector3Scale(shotDir, 1.0f / toAimDist);
    if (Vector3DotProduct(shotDir, camFwd) < 0.25f) {
      shotDir = camFwd;
    }
  }

  // Advance spawn slightly ahead of muzzle bore so bolt never touches rifle or character geometry
  const Vector3 spawnPos = Vector3Add(muzzlePos, Vector3Scale(shotDir, 0.08f));

  int slot = 0;
  float oldestAge = -1.0f;
  for (int i = 0; i < kMaxProjectiles; ++i) {
    if (!bolts_[i].active) {
      slot = i;
      break;
    }
    if (bolts_[i].age > oldestAge) {
      oldestAge = bolts_[i].age;
      slot = i;
    }
  }

  bolts_[slot] = EnergyBolt{
      true,
      spawnPos,
      muzzlePos,
      shotDir,
      config_.projectileSpeed,
      0.0f,
      config_.projectileLifetime,
  };

  fireCooldownTimer_ = config_.fireCooldown;
  muzzleFlashTimer_ = 0.075f;
  muzzleFlashRoll_ = NextRand01(rngState_) * 6.28318f;
  muzzleFlashPos_ = muzzlePos;
  muzzleFlashDir_ = shotDir;
  crosshairBloom_ = std::min(1.0f, crosshairBloom_ + 0.65f);

  weapon.TriggerRecoil(config_.recoilKick, config_.recoilPitchKick,
                       player.isAiming, config_.adsRecoilScale);
  character.TriggerRecoilPulse(player.isAiming);
  if (camState != nullptr) {
    const float shakeScale = player.isAiming ? 0.65f : 1.0f;
    TriggerCameraShake(*camState, config_.cameraShake * shakeScale, 0.09f);
  }
  return true;
}

bool ProjectileSystem::TryMeleeAttack(PlayerState &player,
                                      PlayerCharacter &character,
                                      const PrimaryWeapon &weapon,
                                      const Camera3D &camera,
                                      ThirdPersonCameraState *camState,
                                      AudioSystem *audio, bool heavy) {
  (void)camState;
  if (!initialized_ || player.isDead || player.equippedWeapon != EquippedWeapon::Sword ||
      !weapon.swordLoaded || player.isMeleeAttacking || player.meleeCooldown > 0.0f ||
      player.isSliding) {
    return false;
  }

  player.isMeleeAttacking = true;
  player.meleeIsHeavy = heavy;
  player.meleeIsUltimate = false;
  if (!heavy) {
    player.meleeComboStep = 1 - player.meleeComboStep;
  }
  player.meleeDuration = heavy ? 0.72f : 0.44f;
  player.meleeTimer = 0.0f;
  player.meleeCooldown = heavy ? 0.92f : 0.48f;
  player.meleeHitDealt = false;
  player.isAiming = false;
  player.isSprinting = false;

  swordSlashMax_ = heavy ? 0.30f : 0.22f;
  swordSlashTimer_ = swordSlashMax_;
  swordSlashHeavy_ = heavy;
  swordSlashUltimate_ = false;
  swordSlashCenter_ = {player.position.x, player.position.y + 0.12f, player.position.z};
  swordSlashYaw_ = player.yaw;

  if (audio) {
    audio->PlaySpatial(GameSoundId::PredatorAttack, player.position, camera,
                       heavy ? 0.80f : 0.58f, 20.0f);
  }
  character.UpdateAnimation(player, 0.001f);
  return true;
}

bool ProjectileSystem::TryUltimateAttack(PlayerState &player,
                                         PlayerCharacter &character,
                                         const PrimaryWeapon &weapon,
                                         const Camera3D &camera,
                                         ThirdPersonCameraState *camState,
                                         AudioSystem *audio) {
  if (!initialized_ || player.isDead || player.equippedWeapon != EquippedWeapon::Sword ||
      !weapon.swordLoaded || player.isMeleeAttacking || player.ultimateCooldown > 0.0f ||
      player.isSliding) {
    return false;
  }

  player.isMeleeAttacking = true;
  player.meleeIsHeavy = false;
  player.meleeIsUltimate = true;
  player.meleeDuration = 1.35f;
  player.meleeTimer = 0.0f;
  player.meleeCooldown = 1.15f;
  player.ultimateCooldown = player.ultimateMaxCooldown;
  player.meleeHitDealt = false;
  player.isAiming = false;
  player.isSprinting = false;

  swordSlashMax_ = 1.15f;
  swordSlashTimer_ = swordSlashMax_;
  swordSlashHeavy_ = true;
  swordSlashUltimate_ = true;
  swordSlashCenter_ = {player.position.x, player.position.y + 0.15f, player.position.z};
  swordSlashYaw_ = player.yaw;

  if (camState != nullptr) {
    TriggerCameraShake(*camState, 0.025f, 0.18f);
  }
  if (audio) {
    audio->PlaySpatial(GameSoundId::PredatorRoar, player.position, camera, 0.65f, 24.0f);
  }
  character.UpdateAnimation(player, 0.001f);
  return true;
}

void ProjectileSystem::SpawnEnemyBolt(Vector3 origin, Vector3 dir) {
  if (!initialized_) return;
  int slot = 0;
  float oldestAge = -1.0f;
  for (int i = 0; i < kMaxProjectiles; ++i) {
    if (!bolts_[i].active) {
      slot = i;
      break;
    }
    if (bolts_[i].age > oldestAge) {
      oldestAge = bolts_[i].age;
      slot = i;
    }
  }
  bolts_[slot] = EnergyBolt{
      true,
      origin,
      origin,
      Vector3Normalize(dir),
      28.0f,
      0.0f,
      2.2f,
      true,
  };
}

void ProjectileSystem::UpdateMelee(float dt, PlayerState &player,
                                   const PrimaryWeapon &weapon,
                                   XenoraPredator *predator,
                                   const Camera3D &camera,
                                   ThirdPersonCameraState *camState,
                                   AudioSystem *audio,
                                   std::vector<XenoraPredator> *enemies) {
  (void)weapon;
  if (dt <= 0.0f) return;

  player.meleeCooldown = std::max(0.0f, player.meleeCooldown - dt);
  player.ultimateCooldown = std::max(0.0f, player.ultimateCooldown - dt);
  swordSlashTimer_ = std::max(0.0f, swordSlashTimer_ - dt);
  fireExplosionTimer_ = std::max(0.0f, fireExplosionTimer_ - dt);

  if (!player.isMeleeAttacking) return;

  player.meleeTimer += dt;
  const Vector3 fwd = {std::sin(player.yaw), 0.0f, std::cos(player.yaw)};

  // Forward lunge during Ultimate spin -> strike
  if (player.meleeIsUltimate && player.meleeTimer >= 0.35f && player.meleeTimer <= 0.80f) {
    player.position.x += fwd.x * 5.5f * dt;
    player.position.z += fwd.z * 5.5f * dt;
    swordSlashCenter_ = {player.position.x, player.position.y + 0.15f, player.position.z};
  }

  const float winStart = player.meleeIsUltimate ? 0.76f : (player.meleeIsHeavy ? 0.22f : 0.11f);
  const float winEnd = player.meleeIsUltimate ? 0.96f : (player.meleeIsHeavy ? 0.46f : 0.28f);

  if (!player.meleeHitDealt && player.meleeTimer >= winStart &&
      player.meleeTimer <= winEnd) {
    auto tryHitEnemy = [&](XenoraPredator &enemy) {
      if (!enemy.IsAlive()) return;
      const Vector3 toE = {enemy.GetPosition().x - player.position.x, 0.0f,
                           enemy.GetPosition().z - player.position.z};
      const float dist = Vector3Length(toE);
      const float reach = player.meleeIsUltimate ? 4.80f : (player.meleeIsHeavy ? 3.55f : 3.15f);
      const Vector3 dir = (dist > 0.05f) ? Vector3Scale(toE, 1.0f / dist) : fwd;
      const float frontDot = Vector3DotProduct(fwd, dir);
      const float minDot = player.meleeIsUltimate ? -1.0f : (player.meleeIsHeavy ? 0.10f : 0.20f);
      if (dist <= reach && frontDot >= minDot) {
        const float rawDmg = player.meleeIsUltimate ? 120.0f : (player.meleeIsHeavy ? 65.0f : 32.0f);
        const Vector3 hitPos = {enemy.GetPosition().x - dir.x * 0.45f,
                                enemy.GetPosition().y + 1.15f,
                                enemy.GetPosition().z - dir.z * 0.45f};
        const float dealt = enemy.ApplyDamage(rawDmg, hitPos, player.position, camera, audio);
        if (dealt > 0.0f) {
          SpawnImpact(hitPos, {-dir.x, 0.25f, -dir.z}, true);
          SpawnDamageNumber(hitPos, static_cast<int>(std::round(dealt)));
          hitMarkerTimer_ = 0.18f;
          ++totalHits_;
        }
      }
    };

    if (player.meleeIsUltimate) {
      player.meleeHitDealt = true;
      fireExplosionPos_ = {player.position.x + fwd.x * 1.8f,
                           player.position.y + 0.10f,
                           player.position.z + fwd.z * 1.8f};
      fireExplosionTimer_ = 0.55f;
      SpawnImpact(fireExplosionPos_, {0.0f, 1.0f, 0.0f}, true);
      if (camState != nullptr) {
        TriggerCameraShake(*camState, 0.065f, 0.22f);
      }
      if (audio) {
        audio->PlaySpatial(GameSoundId::PredatorDeath, fireExplosionPos_, camera, 0.85f, 34.0f);
      }
      if (enemies != nullptr) {
        for (XenoraPredator &e : *enemies) tryHitEnemy(e);
      } else if (predator != nullptr) {
        tryHitEnemy(*predator);
      }
    } else {
      if (enemies != nullptr) {
        for (XenoraPredator &e : *enemies) {
          if (player.meleeHitDealt) break;
          const int prev = totalHits_;
          tryHitEnemy(e);
          if (totalHits_ > prev) {
            player.meleeHitDealt = true;
            if (camState != nullptr) {
              TriggerCameraShake(*camState, player.meleeIsHeavy ? 0.032f : 0.016f, 0.09f);
            }
          }
        }
      } else if (predator != nullptr) {
        const int prev = totalHits_;
        tryHitEnemy(*predator);
        if (totalHits_ > prev) {
          player.meleeHitDealt = true;
          if (camState != nullptr) {
            TriggerCameraShake(*camState, player.meleeIsHeavy ? 0.032f : 0.016f, 0.09f);
          }
        }
      }
    }
  }

  if (player.meleeTimer >= player.meleeDuration) {
    player.isMeleeAttacking = false;
    player.meleeIsUltimate = false;
    player.meleeTimer = 0.0f;
  }
}

bool ProjectileSystem::TryMissileStrike(const Camera3D &camera,
                                        const PlayerState &player,
                                        PlayerCharacter &character,
                                        PrimaryWeapon &weapon,
                                        const EnvironmentSystem &environment,
                                        ThirdPersonCameraState *camState,
                                        AudioSystem *audio) {
  if (!initialized_ || player.isDead || missileCooldown_ > 0.0f || missileActive_) {
    return false;
  }
  const Vector3 aimPoint = ComputeCameraAimPoint(camera, player, environment, nullptr);
  const Vector3 muzzle = weapon.loaded ? weapon.GetMuzzleWorldPos(character, player)
                                       : Vector3{player.position.x, player.position.y + 1.35f, player.position.z};
  Vector3 dir = Vector3Subtract(aimPoint, muzzle);
  if (Vector3LengthSqr(dir) < 0.0001f) {
    dir = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
  } else {
    dir = Vector3Normalize(dir);
  }

  missileActive_ = true;
  missilePos_ = Vector3Add(muzzle, Vector3Scale(dir, 0.55f));
  missileDir_ = dir;
  missileAge_ = 0.0f;
  missileCooldown_ = 10.0f;

  weapon.TriggerRecoil(0.14f, 0.08f, false, 1.0f);
  if (camState != nullptr) {
    camState->shakeIntensity = std::max(camState->shakeIntensity, 0.25f);
    camState->shakeTimer = std::max(camState->shakeTimer, 0.16f);
  }
  if (audio != nullptr) {
    audio->PlayUI(GameSoundId::MissileLaunch, 0.85f);
  }
  return true;
}

void ProjectileSystem::Update(float dt, const PlayerCharacter &character,
                                PlayerState &player,
                                const PrimaryWeapon &weapon,
                                const EnvironmentSystem &environment,
                                XenoraPredator *predator,
                                const Camera3D *camera,
                                AudioSystem *audio,
                                std::vector<XenoraPredator> *enemies) {
  if (!initialized_ || dt <= 0.0f) return;

  fireCooldownTimer_ = std::max(0.0f, fireCooldownTimer_ - dt);
  muzzleFlashTimer_ = std::max(0.0f, muzzleFlashTimer_ - dt);
  hitMarkerTimer_ = std::max(0.0f, hitMarkerTimer_ - dt);
  crosshairBloom_ = std::max(0.0f, crosshairBloom_ - dt * 5.2f);
  missileCooldown_ = std::max(0.0f, missileCooldown_ - dt);
  explosionFlashTimer_ = std::max(0.0f, explosionFlashTimer_ - dt);

  if (missileActive_) {
    missileAge_ += dt;
    const Vector3 prevM = missilePos_;
    missilePos_ = Vector3Add(missilePos_, Vector3Scale(missileDir_, 36.0f * dt));
    bool detonate = (missileAge_ >= 2.2f);
    float tHit = 1.0f;
    Vector3 hitP{}, hitN{};
    if (RaycastTerrain(prevM, missilePos_, 0.22f, tHit, hitP, hitN)) {
      missilePos_ = hitP;
      detonate = true;
    } else if (enemies != nullptr) {
      for (const XenoraPredator &en : *enemies) {
        if (en.IsAlive() && en.RaycastHit(prevM, missilePos_, 0.30f, tHit, hitP, hitN)) {
          missilePos_ = hitP;
          detonate = true;
          break;
        }
      }
    }
    if (detonate) {
      missileActive_ = false;
      explosionFlashTimer_ = 0.55f;
      explosionPos_ = missilePos_;
      SpawnImpact(explosionPos_, {0.0f, 1.0f, 0.0f}, true);
      if (audio != nullptr) {
        audio->PlayUI(GameSoundId::MissileExplosion, 0.90f);
      }
      if (enemies != nullptr) {
        const Camera3D refCam = camera ? *camera : Camera3D{};
        for (XenoraPredator &en : *enemies) {
          if (!en.IsAlive()) continue;
          if (Vector3Distance(explosionPos_, en.GetCenterPosition()) <= 6.0f) {
            const float dealt = en.ApplyDamage(80.0f, explosionPos_, player.position, refCam, audio);
            if (dealt > 0.0f) {
              SpawnDamageNumber(en.GetCenterPosition(), static_cast<int>(std::round(dealt)));
              hitMarkerTimer_ = 0.16f;
            }
          }
        }
      }
    }
  }

  if (muzzleFlashTimer_ > 0.0f && weapon.loaded) {
    muzzleFlashPos_ = weapon.GetMuzzleWorldPos(character, player);
  }

  // Update target reactions & respawn timers
  for (PracticeTarget &tgt : targets_) {
    tgt.hitFlashTimer = std::max(0.0f, tgt.hitFlashTimer - dt);
    tgt.recoilAngle *= std::exp(-14.0f * dt);
    if (!tgt.active) {
      tgt.respawnTimer -= dt;
      if (tgt.respawnTimer <= 0.0f) {
        tgt.active = true;
        tgt.hitCount = 0;
        tgt.recoilAngle = 0.0f;
        tgt.hitFlashTimer = 0.18f;
      }
    }
  }

  // Advance energy bolts with full segment-swept collision detection
  for (EnergyBolt &bolt : bolts_) {
    if (!bolt.active) continue;
    bolt.age += dt;
    if (bolt.age >= bolt.maxLifetime) {
      bolt.active = false;
      continue;
    }

    const Vector3 p0 = bolt.pos;
    const Vector3 p1 = Vector3Add(p0, Vector3Scale(bolt.dir, bolt.speed * dt));

    float bestT = 2.0f;
    Vector3 bestHit = {};
    Vector3 bestNormal = {0.0f, 1.0f, 0.0f};
    int hitTargetIdx = -1;
    bool hitPredator = false;

    int tIdx = -1;
    float tFrac = 2.0f;
    Vector3 tPos = {};
    Vector3 tNorm = {};
    if (RaycastTargets(p0, p1, config_.projectileRadius, tIdx, tFrac, tPos, tNorm)) {
      bestT = tFrac;
      bestHit = tPos;
      bestNormal = tNorm;
      hitTargetIdx = tIdx;
    }

    if (bolt.isEnemyBolt) {
      // Enemy Sentinel plasma bolt vs Player
      if (!player.isDead && Vector3Distance(p1, player.position) <= 0.85f) {
        const float dmgMult = player.isShieldActive ? 0.25f : 1.0f;
        player.health = std::max(0.0f, player.health - 16.0f * dmgMult);
        player.damageFlashTimer = 0.40f;
        if (player.health <= 0.0f) player.isDead = true;
        if (audio) audio->PlayUI(GameSoundId::PlayerHit, 0.75f);
        SpawnImpact(p1, {0.0f, 1.0f, 0.0f}, true);
        bolt.active = false;
        continue;
      }
    } else if (enemies != nullptr) {
      for (size_t ei = 0; ei < enemies->size(); ++ei) {
        XenoraPredator &en = (*enemies)[ei];
        if (!en.IsAlive()) continue;
        float pFrac = 2.0f;
        Vector3 pPos = {}, pNorm = {};
        if (en.RaycastHit(p0, p1, config_.projectileRadius, pFrac, pPos, pNorm) &&
            pFrac < bestT) {
          bestT = pFrac;
          bestHit = pPos;
          bestNormal = pNorm;
          hitTargetIdx = -1;
          hitPredator = true;
          predator = &en;
        }
      }
    } else if (predator != nullptr && predator->IsAlive()) {
      float pFrac = 2.0f;
      Vector3 pPos = {};
      Vector3 pNorm = {};
      if (predator->RaycastHit(p0, p1, config_.projectileRadius, pFrac, pPos, pNorm)) {
        if (pFrac < bestT) {
          bestT = pFrac;
          bestHit = pPos;
          bestNormal = pNorm;
          hitTargetIdx = -1;
          hitPredator = true;
        }
      }
    }

    Vector3 envPos = {};
    Vector3 envNorm = {};
    if (environment.Raycast(p0, p1, config_.projectileRadius, envPos, envNorm)) {
      const float segLen = std::max(Vector3Distance(p0, p1), 1e-4f);
      const float envT = Vector3Distance(p0, envPos) / segLen;
      if (envT < bestT) {
        bestT = envT;
        bestHit = envPos;
        bestNormal = envNorm;
        hitTargetIdx = -1;
        hitPredator = false;
      }
    }

    float terT = 2.0f;
    Vector3 terPos = {};
    Vector3 terNorm = {};
    if (RaycastTerrain(p0, p1, config_.projectileRadius, terT, terPos, terNorm)) {
      if (terT < bestT) {
        bestT = terT;
        bestHit = terPos;
        bestNormal = terNorm;
        hitTargetIdx = -1;
        hitPredator = false;
      }
    }

    if (bestT <= 1.0f) {
      const bool isTarget = (hitTargetIdx >= 0) || hitPredator;
      SpawnImpact(bestHit, bestNormal, isTarget);
      if (hitPredator && predator != nullptr) {
        const Camera3D fallbackCam = {};
        const float dealt = predator->ApplyDamage(
            20.0f, bestHit, player.position, camera ? *camera : fallbackCam, audio);
        if (dealt > 0.0f) {
          SpawnDamageNumber(bestHit, static_cast<int>(std::round(dealt)));
        }
        hitMarkerTimer_ = 0.16f;
        ++totalHits_;
      } else if (hitTargetIdx >= 0) {
        PracticeTarget &tgt = targets_[hitTargetIdx];
        tgt.hitCount++;
        tgt.hitFlashTimer = 0.22f;
        tgt.recoilAngle = 0.28f;
        hitMarkerTimer_ = 0.14f;
        ++totalHits_;
        if (tgt.hitCount >= tgt.maxHits) {
          tgt.active = false;
          tgt.respawnTimer = config_.targetRespawnTime;
          SpawnImpact(tgt.corePos, {0.0f, 1.0f, 0.0f}, true);
        }
      }
      bolt.active = false;
    } else {
      bolt.prevPos = p0;
      bolt.pos = p1;
    }
  }

  for (ImpactFlashFX &fx : impacts_) {
    if (!fx.active) continue;
    fx.age += dt;
    if (fx.age >= fx.maxLifetime) fx.active = false;
  }

  for (SparkParticle &sp : sparks_) {
    if (!sp.active) continue;
    sp.age += dt;
    if (sp.age >= sp.maxLifetime) {
      sp.active = false;
      continue;
    }
    sp.vel.y -= 14.0f * dt;
    sp.pos = Vector3Add(sp.pos, Vector3Scale(sp.vel, dt));
  }

  for (FloatingDamageNumber &dn : damageNumbers_) {
    if (!dn.active) continue;
    dn.age += dt;
    if (dn.age >= dn.maxLifetime) {
      dn.active = false;
      continue;
    }
    dn.worldPos = Vector3Add(dn.worldPos, Vector3Scale(dn.vel, dt));
    dn.vel.y *= std::exp(-2.2f * dt);
  }
}

void ProjectileSystem::DrawTargets(Shader sceneShader, bool shadowPass) const {
  if (!initialized_) return;

  Material pylonMat = litPylonMat_;
  Material ringMat = litRingMat_;
  Material coreMat = litCoreMat_;
  pylonMat.shader = sceneShader;
  ringMat.shader = sceneShader;
  coreMat.shader = sceneShader;

  for (const PracticeTarget &tgt : targets_) {
    // Anchored base pedestal (top near gy + 0.96)
    const Matrix baseM = MatrixMultiply(
        MatrixRotateX(tgt.recoilAngle * 0.45f),
        MatrixTranslate(tgt.basePos.x, tgt.basePos.y + 0.48f, tgt.basePos.z));
    DrawMesh(pylonBaseMesh_, pylonMat, baseM);

    // Metallic target cradle ring framing the hovering cyan core
    const Matrix ringM = MatrixMultiply(
        MatrixMultiply(MatrixRotateZ(0.25f), MatrixRotateX(tgt.recoilAngle)),
        MatrixTranslate(tgt.corePos.x, tgt.corePos.y, tgt.corePos.z));
    DrawMesh(pylonRingMesh_, ringMat, ringM);

    if (!shadowPass && tgt.active) {
      if (tgt.hitFlashTimer > 0.04f) {
        coreMat.maps[MATERIAL_MAP_ALBEDO].color = Color{240, 255, 255, 255};
      } else if (tgt.hitCount == 1) {
        coreMat.maps[MATERIAL_MAP_ALBEDO].color = Color{75, 240, 255, 255};
      } else {
        coreMat.maps[MATERIAL_MAP_ALBEDO].color = Color{18, 224, 255, 255};
      }
      const Matrix coreM = MatrixTranslate(tgt.corePos.x, tgt.corePos.y, tgt.corePos.z);
      DrawMesh(targetCoreMesh_, coreMat, coreM);
    }
  }
}

void ProjectileSystem::DrawVFX() const {
  if (!initialized_) return;

  rlDrawRenderBatchActive();
  rlDisableDepthMask();
  rlSetBlendMode(RL_BLEND_ADDITIVE);

  Material fxMat = fxMat_;

  // 1. Muzzle Flash & Forward Plasma Jet Starburst
  if (missileActive_) {
    DrawSphere(missilePos_, 0.24f, Color{255, 165, 50, 240});
    DrawSphere(Vector3Subtract(missilePos_, Vector3Scale(missileDir_, 0.4f)), 0.16f, Color{255, 90, 20, 180});
  }
  if (explosionFlashTimer_ > 0.0f) {
    const float kExp = Clamp(explosionFlashTimer_ / 0.55f, 0.0f, 1.0f);
    const float rad = (1.0f - kExp) * 5.5f + 0.8f;
    DrawSphere(explosionPos_, rad, Color{255, 120, 35, static_cast<unsigned char>(170.0f * kExp)});
    DrawSphere(explosionPos_, rad * 0.55f, Color{255, 230, 130, static_cast<unsigned char>(220.0f * kExp)});
  }
  if (muzzleFlashTimer_ > 0.0f) {
    const float kAlpha = Clamp(muzzleFlashTimer_ / 0.075f, 0.0f, 1.0f);
    const Matrix rotDir = BuildOrientationFromZ(muzzleFlashDir_);
    const Vector3 jetPos = Vector3Add(muzzleFlashPos_, Vector3Scale(muzzleFlashDir_, 0.24f * kAlpha));

    // Bright cyan halo orb
    fxMat.maps[MATERIAL_MAP_ALBEDO].color =
        Color{30, 185, 255, static_cast<unsigned char>(195.0f * kAlpha)};
    DrawMesh(sphereMesh_, fxMat,
             MatrixMultiply(MatrixScale(0.18f * kAlpha + 0.05f,
                                        0.18f * kAlpha + 0.05f,
                                        0.38f * kAlpha + 0.10f),
                            MatrixMultiply(rotDir,
                                           MatrixTranslate(jetPos.x, jetPos.y, jetPos.z))));

    // White-hot inner flash core & forward spear
    fxMat.maps[MATERIAL_MAP_ALBEDO].color =
        Color{238, 252, 255, static_cast<unsigned char>(255.0f * kAlpha)};
    DrawMesh(sphereMesh_, fxMat,
             MatrixMultiply(MatrixScale(0.08f * kAlpha + 0.03f,
                                        0.08f * kAlpha + 0.03f,
                                        0.28f * kAlpha + 0.07f),
                            MatrixMultiply(rotDir,
                                           MatrixTranslate(jetPos.x, jetPos.y, jetPos.z))));

    // 2 tight radial cross-flare blades at muzzle mouth
    for (int s = 0; s < 2; ++s) {
      const float ang = muzzleFlashRoll_ + s * (PI * 0.5f);
      const Matrix spikeRot = MatrixMultiply(MatrixRotateZ(ang), rotDir);
      const Matrix spikeM = MatrixMultiply(
          MatrixScale(0.28f * kAlpha + 0.06f, 0.032f * kAlpha + 0.01f, 0.16f * kAlpha + 0.05f),
          MatrixMultiply(spikeRot, MatrixTranslate(muzzleFlashPos_.x,
                                                   muzzleFlashPos_.y,
                                                   muzzleFlashPos_.z)));
      fxMat.maps[MATERIAL_MAP_ALBEDO].color =
          Color{85, 225, 255, static_cast<unsigned char>(205.0f * kAlpha)};
      DrawMesh(sphereMesh_, fxMat, spikeM);
    }
  }

  // 2. Energy Bolts (White-hot core + Cyan plasma shell + Long luminous ion streak)
  for (const EnergyBolt &bolt : bolts_) {
    if (!bolt.active) continue;
    const Matrix rotDir = BuildOrientationFromZ(bolt.dir);
    const Matrix alignCyl = MatrixMultiply(MatrixRotateX(PI * 0.5f), rotDir);

    // Outer luminous cyan energy shell (stretched along Z)
    const Vector3 shellCenter = Vector3Subtract(bolt.pos, Vector3Scale(bolt.dir, 0.50f));
    const Matrix shellM = MatrixMultiply(
        MatrixScale(1.1f, 1.35f, 1.1f),
        MatrixMultiply(alignCyl,
                       MatrixTranslate(shellCenter.x, shellCenter.y, shellCenter.z)));
    fxMat.maps[MATERIAL_MAP_ALBEDO].color = Color{24, 185, 255, 200};
    DrawMesh(boltShellMesh_, fxMat, shellM);

    // Vivid electric blue-cyan trailing ion streak behind bolt
    const float trailLen = std::min(2.80f, 0.45f + bolt.age * bolt.speed);
    const Vector3 trailCenter =
        Vector3Subtract(bolt.pos, Vector3Scale(bolt.dir, trailLen * 0.52f));
    const Matrix trailM = MatrixMultiply(
        MatrixScale(0.58f, trailLen, 0.58f),
        MatrixMultiply(alignCyl,
                       MatrixTranslate(trailCenter.x, trailCenter.y, trailCenter.z)));
    fxMat.maps[MATERIAL_MAP_ALBEDO].color = Color{22, 145, 255, 145};
    DrawMesh(boltShellMesh_, fxMat, trailM);

    // White-hot inner core
    const Vector3 coreCenter = Vector3Subtract(bolt.pos, Vector3Scale(bolt.dir, 0.42f));
    const Matrix coreM = MatrixMultiply(
        MatrixScale(1.0f, 1.05f, 1.0f),
        MatrixMultiply(alignCyl,
                       MatrixTranslate(coreCenter.x, coreCenter.y, coreCenter.z)));
    fxMat.maps[MATERIAL_MAP_ALBEDO].color = Color{235, 252, 255, 255};
    DrawMesh(boltCoreMesh_, fxMat, coreM);
  }

  // 3. Impact Flashes & Expanding Shockwave Rings
  for (const ImpactFlashFX &fx : impacts_) {
    if (!fx.active) continue;
    const float t = Clamp(fx.age / fx.maxLifetime, 0.0f, 1.0f);
    const float alpha = 1.0f - t;
    const Matrix nRot = BuildOrientationFromZ(fx.normal);

    // Expanding cyan energy shockwave ring
    const float ringScale = (fx.targetHit ? 1.25f : 0.78f) * (0.25f + t * 0.95f);
    const Matrix ringM = MatrixMultiply(
        MatrixScale(ringScale, ringScale, 0.35f),
        MatrixMultiply(nRot, MatrixTranslate(fx.pos.x, fx.pos.y, fx.pos.z)));
    fxMat.maps[MATERIAL_MAP_ALBEDO].color =
        Color{45, 215, 255, static_cast<unsigned char>(210.0f * alpha)};
    DrawMesh(impactRingMesh_, fxMat, ringM);

    // Central white-cyan flash sphere
    const float flashR = (fx.targetHit ? 0.34f : 0.20f) * (1.0f - t * 0.7f);
    fxMat.maps[MATERIAL_MAP_ALBEDO].color =
        Color{225, 250, 255, static_cast<unsigned char>(240.0f * alpha)};
    DrawMesh(sphereMesh_, fxMat,
             MatrixMultiply(MatrixScale(flashR, flashR, flashR),
                            MatrixTranslate(fx.pos.x, fx.pos.y, fx.pos.z)));
  }

  // 4. Directional Spark Streaks & Hot Core Nodes (batched cleanly as glowing 3D streaks)
  for (const SparkParticle &sp : sparks_) {
    if (!sp.active) continue;
    const float t = Clamp(sp.age / sp.maxLifetime, 0.0f, 1.0f);
    const float alpha = 1.0f - t;
    const Vector3 vNorm = (Vector3LengthSqr(sp.vel) > 0.01f)
                              ? Vector3Normalize(sp.vel)
                              : Vector3{0.0f, 1.0f, 0.0f};
    const Matrix rotV = BuildOrientationFromZ(vNorm);
    const float streakLen = 0.24f * (1.0f - t * 0.4f);
    const Vector3 mid = Vector3Subtract(sp.pos, Vector3Scale(vNorm, streakLen * 0.5f));
    fxMat.maps[MATERIAL_MAP_ALBEDO].color = sp.hotCore
        ? Color{235, 252, 255, static_cast<unsigned char>(250.0f * alpha)}
        : Color{40, 200, 255, static_cast<unsigned char>(225.0f * alpha)};
    DrawMesh(sphereMesh_, fxMat,
             MatrixMultiply(MatrixScale(sp.size * 0.45f * alpha,
                                        sp.size * 0.45f * alpha,
                                        streakLen),
                            MatrixMultiply(rotV, MatrixTranslate(mid.x, mid.y, mid.z))));
  }

  // 5. Glowing Energy Sword Slash Crescent Arc & Fiery Ultimate Explosion
  if (swordSlashTimer_ > 0.0f && swordSlashMax_ > 0.0f) {
    const float t = 1.0f - Clamp(swordSlashTimer_ / swordSlashMax_, 0.0f, 1.0f);
    const float alpha = std::sin(t * PI);
    const float tilt = swordSlashUltimate_ ? (t * 10.0f) : (swordSlashHeavy_ ? 0.42f : -0.35f);
    const float scale = (swordSlashUltimate_ ? 2.85f : (swordSlashHeavy_ ? 2.15f : 1.75f)) *
                        (0.85f + 0.25f * t);
    const Matrix mSlash = MatrixMultiply(
        MatrixScale(scale, scale, 0.25f),
        MatrixMultiply(
            MatrixRotateX(PI * 0.5f + (swordSlashUltimate_ ? 0.15f : tilt)),
            MatrixMultiply(MatrixRotateY(swordSlashYaw_ + (swordSlashUltimate_ ? tilt : 0.0f)),
                           MatrixTranslate(swordSlashCenter_.x + std::sin(swordSlashYaw_) * 0.85f,
                                           swordSlashCenter_.y,
                                           swordSlashCenter_.z + std::cos(swordSlashYaw_) * 0.85f))));
    fxMat.maps[MATERIAL_MAP_ALBEDO].color = swordSlashUltimate_
        ? Color{255, 130, 35, static_cast<unsigned char>(235.0f * alpha)}
        : Color{65, 232, 255, static_cast<unsigned char>(210.0f * alpha)};
    DrawMesh(impactRingMesh_, fxMat, mSlash);
  }
  if (fireExplosionTimer_ > 0.0f) {
    const float t = 1.0f - Clamp(fireExplosionTimer_ / 0.55f, 0.0f, 1.0f);
    const float alpha = 1.0f - t;
    const float rad = 1.2f + t * 3.8f;
    fxMat.maps[MATERIAL_MAP_ALBEDO].color =
        Color{255, 110, 25, static_cast<unsigned char>(220.0f * alpha)};
    DrawMesh(sphereMesh_, fxMat,
             MatrixMultiply(MatrixScale(rad * 0.65f, rad * 0.45f, rad * 0.65f),
                            MatrixTranslate(fireExplosionPos_.x, fireExplosionPos_.y + 0.4f, fireExplosionPos_.z)));
    fxMat.maps[MATERIAL_MAP_ALBEDO].color =
        Color{255, 210, 75, static_cast<unsigned char>(240.0f * alpha)};
    DrawMesh(impactRingMesh_, fxMat,
             MatrixMultiply(MatrixScale(rad, rad, 0.45f),
                            MatrixMultiply(MatrixRotateX(PI * 0.5f),
                                           MatrixTranslate(fireExplosionPos_.x, fireExplosionPos_.y + 0.1f, fireExplosionPos_.z))));
  }

  rlDrawRenderBatchActive();
  rlSetBlendMode(RL_BLEND_ALPHA);
  rlEnableDepthMask();
}

void ProjectileSystem::DrawDamageNumbers(const Camera3D &camera) const {
  const Vector3 camFwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
  for (const FloatingDamageNumber &dn : damageNumbers_) {
    if (!dn.active) continue;
    const Vector3 toNum = Vector3Subtract(dn.worldPos, camera.position);
    const float forwardDist = Vector3DotProduct(toNum, camFwd);
    if (forwardDist <= 0.25f) continue;

    const Vector2 screenPos = GetWorldToScreen(dn.worldPos, camera);
    const float popT = std::clamp(dn.age / 0.10f, 0.0f, 1.0f);
    const float popScale = 1.0f + 0.36f * (1.0f - popT);
    const float distScale = std::clamp(13.0f / std::max(3.5f, forwardDist), 0.78f, 1.32f);
    const int fontSize = std::max(16, static_cast<int>(std::round(24.0f * distScale * popScale)));

    float alphaFrac = 1.0f;
    if (dn.age > 0.50f) {
      alphaFrac = 1.0f - std::clamp((dn.age - 0.50f) / (dn.maxLifetime - 0.50f), 0.0f, 1.0f);
    }
    const unsigned char alpha = static_cast<unsigned char>(255.0f * alphaFrac);
    const unsigned char shadowAlpha = static_cast<unsigned char>(215.0f * alphaFrac);

    const char *text = TextFormat("%d", dn.amount);
    const int textW = MeasureText(text, fontSize);
    const int x = static_cast<int>(screenPos.x) - textW / 2;
    const int y = static_cast<int>(screenPos.y) - fontSize / 2;

    const Color outlineCol = {18, 10, 8, shadowAlpha};
    DrawText(text, x - 1, y, fontSize, outlineCol);
    DrawText(text, x + 1, y, fontSize, outlineCol);
    DrawText(text, x, y - 1, fontSize, outlineCol);
    DrawText(text, x, y + 2, fontSize, outlineCol);
    DrawText(text, x, y, fontSize, Color{255, 118, 36, alpha});
  }
}

void ProjectileSystem::DrawCrosshair(int screenWidth, int screenHeight,
                                     float adsBlend) const {
  const int cx = screenWidth / 2;
  const int cy = screenHeight / 2;
  const float adsT = Clamp(adsBlend, 0.0f, 1.0f);
  // Tighten reticle gap and ticks smoothly when entering ADS precision aim
  const float gap = (6.0f - 2.8f * adsT) + crosshairBloom_ * (7.0f - 3.5f * adsT);
  const float tick = 7.0f - 2.0f * adsT;

  const Color ringCol = (hitMarkerTimer_ > 0.0f)
                            ? Color{220, 252, 255, 245}
                            : (adsT > 0.5f ? Color{150, 242, 255, 235}
                                           : Color{110, 225, 255, 205});
  const Color shadowCol = Color{8, 12, 22, 160};

  // Normal mode outer ring fades into tight precision ADS brackets
  if (adsT < 0.85f) {
    const unsigned char ringAlpha = static_cast<unsigned char>(95.0f * (1.0f - adsT));
    DrawCircleLines(cx, cy, gap + tick * 0.55f, Color{80, 200, 255, ringAlpha});
  }
  if (adsT > 0.25f) {
    // Minimal sleek ADS horizontal horizon wings & fine dot
    const unsigned char wingAlpha = static_cast<unsigned char>(165.0f * adsT);
    const float brk = 14.0f - 2.0f * adsT + crosshairBloom_ * 3.0f;
    DrawLineEx({cx - brk, cy - 6.0f}, {cx - brk, cy + 6.0f}, 1.5f, Color{120, 235, 255, wingAlpha});
    DrawLineEx({cx + brk, cy - 6.0f}, {cx + brk, cy + 6.0f}, 1.5f, Color{120, 235, 255, wingAlpha});
  }
  DrawCircle(cx, cy, 2.0f - 0.3f * adsT, ringCol);

  const int g = static_cast<int>(gap);
  const int tk = static_cast<int>(tick);
  // Shadow + crisp cyan ticks (Left, Right, Top, Bottom)
  DrawLine(cx - g - tk + 1, cy + 1, cx - g + 1, cy + 1, shadowCol);
  DrawLine(cx + g + 1, cy + 1, cx + g + tk + 1, cy + 1, shadowCol);
  DrawLine(cx + 1, cy - g - tk + 1, cx + 1, cy - g + 1, shadowCol);
  DrawLine(cx + 1, cy + g + 1, cx + 1, cy + g + tk + 1, shadowCol);

  DrawLineEx({static_cast<float>(cx - g - tk), static_cast<float>(cy)},
             {static_cast<float>(cx - g), static_cast<float>(cy)}, 2.0f, ringCol);
  DrawLineEx({static_cast<float>(cx + g), static_cast<float>(cy)},
             {static_cast<float>(cx + g + tk), static_cast<float>(cy)}, 2.0f, ringCol);
  DrawLineEx({static_cast<float>(cx), static_cast<float>(cy - g - tk)},
             {static_cast<float>(cx), static_cast<float>(cy - g)}, 2.0f, ringCol);
  DrawLineEx({static_cast<float>(cx), static_cast<float>(cy + g)},
             {static_cast<float>(cx), static_cast<float>(cy + g + tk)}, 2.0f, ringCol);

  // Diagonal X-tick flash when a target registers a hit
  if (hitMarkerTimer_ > 0.0f) {
    const float ha = Clamp(hitMarkerTimer_ / 0.14f, 0.0f, 1.0f);
    const Color hmCol = Color{240, 255, 255, static_cast<unsigned char>(255.0f * ha)};
    DrawLineEx({cx - 11.0f, cy - 11.0f}, {cx - 5.0f, cy - 5.0f}, 2.2f, hmCol);
    DrawLineEx({cx + 5.0f, cy + 5.0f}, {cx + 11.0f, cy + 11.0f}, 2.2f, hmCol);
    DrawLineEx({cx + 11.0f, cy - 11.0f}, {cx + 5.0f, cy - 5.0f}, 2.2f, hmCol);
    DrawLineEx({cx - 5.0f, cy + 5.0f}, {cx - 11.0f, cy + 11.0f}, 2.2f, hmCol);
  }
}

int ProjectileSystem::GetActiveBoltCount() const {
  int c = 0;
  for (const EnergyBolt &b : bolts_) {
    if (b.active) ++c;
  }
  return c;
}

int ProjectileSystem::GetActiveDamageNumberCount() const {
  int c = 0;
  for (const FloatingDamageNumber &dn : damageNumbers_) {
    if (dn.active) ++c;
  }
  return c;
}

int ProjectileSystem::GetActiveTargetCount() const {
  int c = 0;
  for (const PracticeTarget &t : targets_) {
    if (t.active) ++c;
  }
  return c;
}
