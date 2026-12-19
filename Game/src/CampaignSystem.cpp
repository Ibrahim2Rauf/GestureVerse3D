#include "CampaignSystem.hpp"

#include <algorithm>
#include <fstream>

void CampaignSystem::Init(const char *savePath) {
  savePath_ = savePath ? savePath : "campaign_save.txt";
  missions_.clear();

  // LEVEL 1 — THE FIRST RESCUE (5 aliens, 1 survivor)
  {
    MissionDefinition m;
    m.levelNumber = 1;
    m.title = "LEVEL 1: THE FIRST RESCUE";
    m.subtitle = "Eliminate 5 hostile aliens and rescue the stranded survivor";
    m.enemies = {
        {{-10.0f, 0.0f, -14.0f}, EnemyType::Predator},
        {{12.0f, 0.0f, -18.0f}, EnemyType::Crawler},
        {{-16.0f, 0.0f, -26.0f}, EnemyType::Crawler},
        {{8.0f, 0.0f, -30.0f}, EnemyType::Sentinel},
        {{0.0f, 0.0f, -36.0f}, EnemyType::Predator},
    };
    m.survivorSpawns = {{-4.0f, 0.0f, -34.0f}};
    m.safeZonePos = {0.0f, 0.0f, 16.0f};
    missions_.push_back(m);
  }

  // LEVEL 2 — THE SURVIVORS (10 aliens, 2 survivors)
  {
    MissionDefinition m;
    m.levelNumber = 2;
    m.title = "LEVEL 2: THE SURVIVORS";
    m.subtitle = "Clear 10 aliens and rescue both survivors to the Safe Zone";
    m.enemies = {
        {{-12.0f, 0.0f, -12.0f}, EnemyType::Crawler},
        {{12.0f, 0.0f, -14.0f}, EnemyType::Crawler},
        {{-18.0f, 0.0f, -20.0f}, EnemyType::Predator},
        {{16.0f, 0.0f, -22.0f}, EnemyType::Sentinel},
        {{0.0f, 0.0f, -24.0f}, EnemyType::Brute},
        {{-14.0f, 0.0f, -30.0f}, EnemyType::Sentinel},
        {{14.0f, 0.0f, -32.0f}, EnemyType::Predator},
        {{-8.0f, 0.0f, -38.0f}, EnemyType::Crawler},
        {{8.0f, 0.0f, -40.0f}, EnemyType::Crawler},
        {{0.0f, 0.0f, -44.0f}, EnemyType::Brute},
    };
    m.survivorSpawns = {{-16.0f, 0.0f, -34.0f}, {16.0f, 0.0f, -38.0f}};
    m.safeZonePos = {0.0f, 0.0f, 16.0f};
    missions_.push_back(m);
  }

  // LEVEL 3 — THE ALIEN BOSS
  {
    MissionDefinition m;
    m.levelNumber = 3;
    m.title = "LEVEL 3: THE ALIEN BOSS";
    m.subtitle = "Defeat the Xenora Overlord in the Forgotten Valley Arena";
    m.enemies = {
        {{0.0f, 0.0f, -28.0f}, EnemyType::Boss},
    };
    m.survivorSpawns = {};
    m.safeZonePos = {0.0f, 0.0f, 16.0f};
    m.hasBoss = true;
    missions_.push_back(m);
  }

  // LEVEL 4 — VALLEY EXTRACTION (12 mixed aliens + 2 survivors)
  {
    MissionDefinition m;
    m.levelNumber = 4;
    m.title = "LEVEL 4: VALLEY EXTRACTION";
    m.subtitle = "Break through 12 elite aliens and extract both survivors";
    m.enemies = {
        {{-10.0f, 0.0f, -12.0f}, EnemyType::Crawler},
        {{10.0f, 0.0f, -12.0f}, EnemyType::Crawler},
        {{-16.0f, 0.0f, -18.0f}, EnemyType::Brute},
        {{16.0f, 0.0f, -18.0f}, EnemyType::Sentinel},
        {{0.0f, 0.0f, -22.0f}, EnemyType::Predator},
        {{-12.0f, 0.0f, -26.0f}, EnemyType::Sentinel},
        {{12.0f, 0.0f, -28.0f}, EnemyType::Brute},
        {{-18.0f, 0.0f, -34.0f}, EnemyType::Crawler},
        {{18.0f, 0.0f, -34.0f}, EnemyType::Crawler},
        {{0.0f, 0.0f, -36.0f}, EnemyType::Sentinel},
        {{-8.0f, 0.0f, -42.0f}, EnemyType::Brute},
        {{8.0f, 0.0f, -42.0f}, EnemyType::Predator},
    };
    m.survivorSpawns = {{-18.0f, 0.0f, -38.0f}, {18.0f, 0.0f, -40.0f}};
    m.safeZonePos = {0.0f, 0.0f, 16.0f};
    missions_.push_back(m);
  }

  // LEVEL 5 — HEART OF XENORA (FINAL MISSION)
  {
    MissionDefinition m;
    m.levelNumber = 5;
    m.title = "LEVEL 5: HEART OF XENORA";
    m.subtitle = "FINAL MISSION: Slay the Overlord, clear the swarm & rescue the scientist";
    m.enemies = {
        {{-12.0f, 0.0f, -14.0f}, EnemyType::Crawler},
        {{12.0f, 0.0f, -14.0f}, EnemyType::Crawler},
        {{-16.0f, 0.0f, -22.0f}, EnemyType::Sentinel},
        {{16.0f, 0.0f, -22.0f}, EnemyType::Sentinel},
        {{-8.0f, 0.0f, -26.0f}, EnemyType::Brute},
        {{8.0f, 0.0f, -26.0f}, EnemyType::Brute},
        {{0.0f, 0.0f, -34.0f}, EnemyType::Boss},
    };
    m.survivorSpawns = {{0.0f, 0.0f, -44.0f}};
    m.safeZonePos = {0.0f, 0.0f, 16.0f};
    m.hasBoss = true;
    m.isFinalMission = true;
    missions_.push_back(m);
  }

  LoadProgress();
}

void CampaignSystem::SaveProgress() const {
  std::ofstream out(savePath_);
  if (out.is_open()) {
    out << unlockedLevel_ << "\n" << currentLevel_ << "\n";
  }
}

void CampaignSystem::LoadProgress() {
  std::ifstream in(savePath_);
  if (in.is_open()) {
    int unlocked = 1;
    int current = 1;
    if (in >> unlocked) {
      unlockedLevel_ = std::clamp(unlocked, 1, GetTotalLevels());
    }
    if (in >> current) {
      currentLevel_ = std::clamp(current, 1, unlockedLevel_);
    }
  }
}

const MissionDefinition &CampaignSystem::GetMission(int level) const {
  int idx = std::clamp(level - 1, 0, static_cast<int>(missions_.size()) - 1);
  return missions_[idx];
}

void CampaignSystem::SetCurrentLevel(int level) {
  currentLevel_ = std::clamp(level, 1, unlockedLevel_);
  SaveProgress();
}

void CampaignSystem::UnlockNextLevel() {
  if (currentLevel_ >= unlockedLevel_ && unlockedLevel_ < GetTotalLevels()) {
    unlockedLevel_ = currentLevel_ + 1;
  }
  SaveProgress();
}
