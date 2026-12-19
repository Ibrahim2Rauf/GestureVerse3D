#pragma once

#include <array>
#include <cstddef>

#include "raylib.h"

enum class GameSoundId {
  PredatorIdle = 0,
  PredatorStep,
  PredatorRoar,
  PredatorAttack,
  PredatorHit,
  PredatorDeath,
  PlayerHit,
  MissionPassed,
  MissionFailed,
  MissileLaunch,
  MissileExplosion,
  AlienAmbience,
  Count
};

class AudioSystem {
 public:
  bool Init(bool headlessMode = false);
  void Unload();

  void PlaySpatial(GameSoundId id, Vector3 sourcePos, const Camera3D &camera,
                   float baseVolume = 0.7f, float maxDistance = 36.0f);
  void PlayUI(GameSoundId id, float volume = 0.7f);

  bool IsInitialized() const { return initialized_; }

 private:
  std::array<Sound, static_cast<size_t>(GameSoundId::Count)> sounds_{};
  std::array<bool, static_cast<size_t>(GameSoundId::Count)> loaded_{};
  bool initialized_{false};
};
