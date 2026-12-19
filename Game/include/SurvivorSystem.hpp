#pragma once

#include <vector>

#include "EnvironmentAssets.hpp"
#include "Player.hpp"
#include "raylib.h"

enum class SurvivorState {
  Frightened = 0,
  Carried,
  Rescued
};

struct SurvivorNPC {
  Vector3 position{};
  float yaw{0.0f};
  SurvivorState state{SurvivorState::Frightened};
  float animTimer{0.0f};
  float rescuedConfirmTimer{0.0f};
};

class SurvivorSystem {
 public:
  void SpawnSurvivors(const std::vector<Vector3> &spawns,
                      const EnvironmentSystem &env,
                      Vector3 safeZonePos,
                      float safeZoneRadius);

  void Update(float dt, const PlayerState &player, bool canRescue,
              bool interactPressed, int &outRescuedCount);

  void Draw(float timeSec) const;

  bool IsCarryingAny() const;
  bool IsNearRescueableSurvivor(Vector3 playerPos) const;
  int GetRescuedCount() const;
  int GetTotalCount() const { return static_cast<int>(survivors_.size()); }
  Vector3 GetSafeZonePos() const { return safeZonePos_; }

 private:
  std::vector<SurvivorNPC> survivors_;
  Vector3 safeZonePos_{0.0f, 0.0f, 16.0f};
  float safeZoneRadius_{4.5f};

  void DrawSurvivorModel(const SurvivorNPC &s) const;
  void DrawSafeZone(float timeSec) const;
};
