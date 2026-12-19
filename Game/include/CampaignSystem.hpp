#pragma once

#include <string>
#include <vector>

#include "XenoraPredator.hpp"
#include "raylib.h"

enum class CampaignScreenState {
  Playing = 0,
  MissionPassed,
  MissionFailed,
  MissionSelect
};

struct EnemySpawnSpec {
  Vector3 position;
  EnemyType type;
};

struct MissionDefinition {
  int levelNumber{1};
  std::string title;
  std::string subtitle;
  std::vector<EnemySpawnSpec> enemies;
  std::vector<Vector3> survivorSpawns;
  Vector3 safeZonePos{0.0f, 0.0f, 18.0f};
  float safeZoneRadius{4.5f};
  bool hasBoss{false};
  bool isFinalMission{false};
};

class CampaignSystem {
 public:
  void Init(const char *savePath = "campaign_save.txt");
  void SaveProgress() const;
  void LoadProgress();

  int GetCurrentLevel() const { return currentLevel_; }
  int GetUnlockedLevel() const { return unlockedLevel_; }
  int GetTotalLevels() const { return static_cast<int>(missions_.size()); }
  const MissionDefinition &GetMission(int level) const;
  const MissionDefinition &GetCurrentMission() const { return GetMission(currentLevel_); }

  void SetCurrentLevel(int level);
  void UnlockNextLevel();

  CampaignScreenState screenState{CampaignScreenState::Playing};
  float stateTimer{0.0f};
  int enemiesDefeated{0};
  int survivorsRescued{0};
  bool bossIntroShown{false};
  float bossIntroTimer{0.0f};

 private:
  std::string savePath_{"campaign_save.txt"};
  int currentLevel_{1};
  int unlockedLevel_{1};
  std::vector<MissionDefinition> missions_;
};
