#pragma once

#include "Player.hpp"
#include "PlayerCharacter.hpp"
#include "Renderer.hpp"
#include "Weapon.hpp"
#include "raylib.h"

class LoadoutScreen {
 public:
  void Init(EquippedWeapon initialWeapon);

  // Returns true while staying in loadout; returns false when user clicks DEPLOY / presses Enter/Esc
  bool Update(float dt, PlayerState &gameplayPlayer, PlayerCharacter &character);

  void Draw(const PlayerCharacter &character, const PrimaryWeapon &weapon,
            Shader sceneShader) const;

  EquippedWeapon GetSelectedWeapon() const { return selectedWeapon_; }
  int GetSelectedCharacterIndex() const { return selectedCharacter_; }

 private:
  EquippedWeapon selectedWeapon_{EquippedWeapon::Rifle};
  int selectedCharacter_{0};
  float previewYaw_{0.35f};
  float transitionAlpha_{0.0f};
  PlayerState previewPlayer_{};
};
