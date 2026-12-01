#pragma once

#include "Player.hpp"
#include "raylib.h"

enum class CharacterAnimState {
  Idle = 0,
  Walk = 1,
  Run = 2,
  Jump = 3,
  Fall = 4,
  Land = 5,
  Slide = 6,
  Count = 7
};

struct PlayerCharacter {
  Model model{};
  ModelAnimation *animations{nullptr};
  int animCount{0};
  int clipIndex[static_cast<int>(CharacterAnimState::Count)]{-1, -1, -1, -1, -1, -1, -1};

  CharacterAnimState currentState{CharacterAnimState::Idle};
  CharacterAnimState prevState{CharacterAnimState::Idle};
  float currentFrame{0.0f};
  float prevFrame{0.0f};
  float currentRate{28.0f};
  float prevRate{28.0f};
  bool currentLoop{true};
  bool prevLoop{true};
  float blendFactor{1.0f};
  float blendDuration{0.16f};
  float landTimer{0.0f};
  bool wasGrounded{true};
  bool loaded{false};
  int rightHandBoneIndex{-1};
  int leftHandBoneIndex{-1};

  bool Load(const char *glbPath, Shader defaultShader);
  void Unload();

  void UpdateAnimation(const PlayerState &player, float dt);
  void SetPose(CharacterAnimState state, float frame);
  void Draw(const PlayerState &player, Shader shader, bool shadowPass) const;

  int FindBoneIndex(const char *boneName) const;
  Matrix GetWorldTransform(const PlayerState &player) const;
  bool GetBoneWorldMatrix(const PlayerState &player, int boneIndex, Matrix &outMatrix) const;

  const char *GetStateName() const;
  float GetPlaybackPhase() const;
};
