#include "SurvivorSystem.hpp"

#include <cmath>

#include "Terrain.hpp"
#include "raymath.h"

void SurvivorSystem::SpawnSurvivors(const std::vector<Vector3> &spawns,
                                    const EnvironmentSystem &env,
                                    Vector3 safeZonePos,
                                    float safeZoneRadius) {
  (void)env;
  survivors_.clear();
  safeZonePos_ = safeZonePos;
  safeZonePos_.y = GetValleyTerrainHeight(safeZonePos.x, safeZonePos.z);
  safeZoneRadius_ = safeZoneRadius;

  for (size_t i = 0; i < spawns.size(); ++i) {
    SurvivorNPC s;
    s.position = spawns[i];
    s.position.y = GetValleyTerrainHeight(s.position.x, s.position.z);
    s.yaw = static_cast<float>(i) * 1.2f;
    s.state = SurvivorState::Frightened;
    s.animTimer = static_cast<float>(i) * 0.7f;
    survivors_.push_back(s);
  }
}

bool SurvivorSystem::IsCarryingAny() const {
  for (const auto &s : survivors_) {
    if (s.state == SurvivorState::Carried) return true;
  }
  return false;
}

bool SurvivorSystem::IsNearRescueableSurvivor(Vector3 playerPos) const {
  if (IsCarryingAny()) return false;
  for (const auto &s : survivors_) {
    if (s.state == SurvivorState::Frightened &&
        Vector3Distance(playerPos, s.position) <= 3.0f) {
      return true;
    }
  }
  return false;
}

int SurvivorSystem::GetRescuedCount() const {
  int count = 0;
  for (const auto &s : survivors_) {
    if (s.state == SurvivorState::Rescued) ++count;
  }
  return count;
}

void SurvivorSystem::Update(float dt, const PlayerState &player, bool canRescue,
                            bool interactPressed, int &outRescuedCount) {
  const bool carrying = IsCarryingAny();

  for (auto &s : survivors_) {
    s.animTimer += dt;
    if (s.state == SurvivorState::Frightened) {
      // Face toward player when close
      Vector3 toP = Vector3Subtract(player.position, s.position);
      toP.y = 0.0f;
      if (Vector3LengthSqr(toP) > 0.01f) {
        s.yaw = std::atan2(toP.x, toP.z);
      }
      if (canRescue && !carrying && interactPressed &&
          Vector3Distance(player.position, s.position) <= 3.0f) {
        s.state = SurvivorState::Carried;
      }
    } else if (s.state == SurvivorState::Carried) {
      // Carry-on-back attachment behind Commander Apex's shoulders
      const Vector3 backOffset = {-std::sin(player.yaw) * 0.42f, 1.15f,
                                  -std::cos(player.yaw) * 0.42f};
      s.position = Vector3Add(player.position, backOffset);
      s.yaw = player.yaw;

      const float distToSafe = Vector2Distance(
          {player.position.x, player.position.z},
          {safeZonePos_.x, safeZonePos_.z});
      if (distToSafe <= safeZoneRadius_) {
        s.state = SurvivorState::Rescued;
        s.position = {safeZonePos_.x + 1.2f * static_cast<float>(GetRescuedCount()),
                      safeZonePos_.y, safeZonePos_.z};
        s.rescuedConfirmTimer = 2.5f;
      }
    } else if (s.state == SurvivorState::Rescued) {
      if (s.rescuedConfirmTimer > 0.0f) {
        s.rescuedConfirmTimer = std::max(0.0f, s.rescuedConfirmTimer - dt);
      }
    }
  }

  outRescuedCount = GetRescuedCount();
}

void SurvivorSystem::DrawSurvivorModel(const SurvivorNPC &s) const {
  const float bob = (s.state == SurvivorState::Frightened)
                        ? std::sin(s.animTimer * 4.5f) * 0.04f
                        : (s.state == SurvivorState::Rescued
                               ? std::fabs(std::sin(s.animTimer * 3.0f)) * 0.08f
                               : 0.0f);
  const float crouch = (s.state == SurvivorState::Frightened) ? 0.82f : 1.0f;
  const Color suitColor = (s.state == SurvivorState::Rescued)
                              ? Color{65, 210, 145, 255}
                              : Color{225, 145, 55, 255};
  const Color visorColor = {70, 235, 255, 255};
  const Color darkArmor = {42, 48, 58, 255};

  Vector3 base = s.position;
  base.y += bob;

  const float fwdX = std::sin(s.yaw);
  const float fwdZ = std::cos(s.yaw);
  const float rightX = std::cos(s.yaw);
  const float rightZ = -std::sin(s.yaw);

  // Legs
  if (s.state != SurvivorState::Carried) {
    DrawCylinderEx({base.x - rightX * 0.14f, base.y, base.z - rightZ * 0.14f},
                   {base.x - rightX * 0.14f, base.y + 0.72f * crouch, base.z - rightZ * 0.14f},
                   0.10f, 0.09f, 8, darkArmor);
    DrawCylinderEx({base.x + rightX * 0.14f, base.y, base.z + rightZ * 0.14f},
                   {base.x + rightX * 0.14f, base.y + 0.72f * crouch, base.z + rightZ * 0.14f},
                   0.10f, 0.09f, 8, darkArmor);
  }

  // Torso
  const float hipY = (s.state == SurvivorState::Carried) ? base.y - 0.15f : base.y + 0.72f * crouch;
  DrawCylinderEx({base.x, hipY, base.z},
                 {base.x, hipY + 0.56f, base.z},
                 0.21f, 0.18f, 10, suitColor);

  // Head + Visor
  const Vector3 headPos = {base.x, hipY + 0.74f, base.z};
  DrawSphere(headPos, 0.16f, darkArmor);
  DrawSphere({headPos.x + fwdX * 0.10f, headPos.y + 0.02f, headPos.z + fwdZ * 0.10f},
             0.10f, visorColor);

  // Arms (waving if frightened/rescued)
  const float wave = (s.state == SurvivorState::Frightened)
                         ? std::sin(s.animTimer * 6.0f) * 0.25f
                         : 0.0f;
  DrawCylinderEx({base.x - rightX * 0.22f, hipY + 0.48f, base.z - rightZ * 0.22f},
                 {base.x - rightX * 0.34f, hipY + 0.18f + wave, base.z - rightZ * 0.34f},
                 0.07f, 0.06f, 6, suitColor);
  DrawCylinderEx({base.x + rightX * 0.22f, hipY + 0.48f, base.z + rightZ * 0.22f},
                 {base.x + rightX * 0.34f, hipY + 0.18f - wave, base.z + rightZ * 0.34f},
                 0.07f, 0.06f, 6, suitColor);

  // Distress beacon above frightened survivor
  if (s.state == SurvivorState::Frightened) {
    const float pulse = 0.5f + 0.5f * std::sin(s.animTimer * 5.0f);
    DrawSphere({base.x, hipY + 1.18f, base.z}, 0.09f + 0.04f * pulse, Color{255, 190, 50, 220});
  }
}

void SurvivorSystem::DrawSafeZone(float timeSec) const {
  const float pulse = 0.5f + 0.5f * std::sin(timeSec * 3.0f);
  DrawCylinder(safeZonePos_, safeZoneRadius_, safeZoneRadius_ + 0.2f, 0.14f, 24,
               Color{35, 190, 140, 75});
  DrawCylinderWires(safeZonePos_, safeZoneRadius_, safeZoneRadius_, 0.20f, 24,
                    Color{80, 255, 190, 210});

  // 4 perimeter beacons
  for (int i = 0; i < 4; ++i) {
    const float ang = static_cast<float>(i) * (PI * 0.5f) + 0.785f;
    const Vector3 bPos = {safeZonePos_.x + std::cos(ang) * safeZoneRadius_,
                          safeZonePos_.y,
                          safeZonePos_.z + std::sin(ang) * safeZoneRadius_};
    DrawCylinderEx(bPos, {bPos.x, bPos.y + 1.6f, bPos.z}, 0.12f, 0.09f, 8, {45, 55, 68, 255});
    DrawSphere({bPos.x, bPos.y + 1.7f, bPos.z}, 0.16f + 0.03f * pulse, {70, 255, 195, 230});
  }
}

void SurvivorSystem::Draw(float timeSec) const {
  if (!survivors_.empty()) {
    DrawSafeZone(timeSec);
  }
  for (const auto &s : survivors_) {
    DrawSurvivorModel(s);
  }
}
