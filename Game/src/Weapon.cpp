#include "Weapon.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>

#include "GraphicsSettings.hpp"
#include "raymath.h"

namespace {

// Hand-socket calibration matching tools/prepare_commander_apex.py & tools/generate_energy_rifle.py:
//   - RightHand bone space: +Y = wrist->fingers, +X = radial/thumb side, +Z = palm normal
//   - Energy rifle GLB (Y-up): origin = pistol grip center, +X = right, +Y = up, +Z = forward barrel
constexpr float kWeaponScale = 1.0f;

std::string TrimCopy(std::string s) {
  auto notSpace = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
  s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
  return s;
}

Matrix BuildRightHandSocketMatrix(float recoilOffset, float recoilPitch) {
  const Vector3 gripOffset = {0.004f, 0.092f, 0.028f};
  const Vector3 fwd = Vector3Normalize({-0.08f, 0.990f, -0.11f});
  const Vector3 upHint = Vector3Normalize({0.94f, 0.04f, 0.34f});
  const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, upHint));
  const Vector3 up = Vector3Normalize(Vector3CrossProduct(right, fwd));

  // Column-vector basis [right | up | fwd] in RightHand bone space
  Matrix socket = {
      right.x * kWeaponScale, up.x * kWeaponScale, fwd.x * kWeaponScale, gripOffset.x,
      right.y * kWeaponScale, up.y * kWeaponScale, fwd.y * kWeaponScale, gripOffset.y,
      right.z * kWeaponScale, up.z * kWeaponScale, fwd.z * kWeaponScale, gripOffset.z,
      0.0f,                   0.0f,                0.0f,                 1.0f,
  };
  if (recoilOffset > 0.0001f || recoilPitch > 0.0001f) {
    // Apply subtle local recoil kick back (-Z rifle local) and muzzle rise (-X rotation)
    const Matrix mRecoil = MatrixMultiply(MatrixRotateX(-recoilPitch),
                                          MatrixTranslate(0.0f, 0.0f, -recoilOffset));
    return MatrixMultiply(mRecoil, socket);
  }
  return socket;
}

}  // namespace

WeaponConfig LoadWeaponConfig(const char *relativePath) {
  WeaponConfig cfg;
  const std::string fullPath = ResolveProjectPath(relativePath);
  std::ifstream file(fullPath);
  if (!file.is_open()) {
    TraceLog(LOG_INFO, "WEAPON: %s not found, using default weapon config", relativePath);
    return cfg;
  }

  std::string line;
  while (std::getline(file, line)) {
    const std::string clean = TrimCopy(line);
    if (clean.empty() || clean[0] == '#') continue;
    const size_t eq = clean.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = TrimCopy(clean.substr(0, eq));
    const std::string val = TrimCopy(clean.substr(eq + 1));
    const float fval = std::strtof(val.c_str(), nullptr);
    if (key == "fire_cooldown" && fval > 0.02f) cfg.fireCooldown = fval;
    else if (key == "projectile_speed" && fval > 5.0f) cfg.projectileSpeed = fval;
    else if (key == "projectile_lifetime" && fval > 0.1f) cfg.projectileLifetime = fval;
    else if (key == "projectile_radius" && fval > 0.01f) cfg.projectileRadius = fval;
    else if (key == "recoil_kick" && fval >= 0.0f) cfg.recoilKick = fval;
    else if (key == "camera_shake" && fval >= 0.0f) cfg.cameraShake = fval;
    else if (key == "target_respawn_time" && fval > 0.2f) cfg.targetRespawnTime = fval;
  }
  TraceLog(LOG_INFO, "WEAPON: Loaded %s (cooldown=%.2fs speed=%.1fm/s life=%.2fs)",
           fullPath.c_str(), cfg.fireCooldown, cfg.projectileSpeed, cfg.projectileLifetime);
  return cfg;
}

bool PrimaryWeapon::Load(const char *glbPath, Shader defaultShader,
                         const PlayerCharacter &character) {
  Unload();

  model = LoadModel(glbPath);
  if (model.meshCount <= 0) {
    TraceLog(LOG_WARNING, "PrimaryWeapon: failed to load model %s", glbPath);
    return false;
  }

  for (int i = 0; i < model.meshCount; ++i) {
    if (model.meshes[i].tangents == nullptr) {
      GenMeshTangents(&model.meshes[i]);
    }
  }

  for (int i = 0; i < model.materialCount; ++i) {
    model.materials[i].shader = defaultShader;
  }

  rightHandBone = character.rightHandBoneIndex;
  if (rightHandBone < 0) {
    rightHandBone = character.FindBoneIndex("mixamorig:RightHand");
  }
  leftHandBone = character.leftHandBoneIndex;
  if (leftHandBone < 0) {
    leftHandBone = character.FindBoneIndex("mixamorig:LeftHand");
  }

  TraceLog(LOG_INFO, "PrimaryWeapon loaded '%s': meshes=%d mats=%d | rightHandBone=%d leftHandBone=%d",
           glbPath, model.meshCount, model.materialCount, rightHandBone, leftHandBone);
  loaded = (rightHandBone >= 0);
  return loaded;
}

void PrimaryWeapon::Unload() {
  if (model.meshCount > 0) {
    UnloadModel(model);
  }
  model = {};
  rightHandBone = -1;
  leftHandBone = -1;
  recoilOffset = 0.0f;
  recoilPitch = 0.0f;
  loaded = false;
}

void PrimaryWeapon::TriggerRecoil(float kickAmount) {
  recoilOffset = std::min(kickAmount * 1.4f, recoilOffset + kickAmount);
  recoilPitch = std::min(0.08f, recoilPitch + 0.045f);
}

void PrimaryWeapon::UpdateFeedback(float dt) {
  const float decay = std::exp(-24.0f * dt);
  recoilOffset *= decay;
  recoilPitch *= decay;
  if (recoilOffset < 0.0002f) recoilOffset = 0.0f;
  if (recoilPitch < 0.0002f) recoilPitch = 0.0f;
}

Matrix PrimaryWeapon::ComputeWorldTransform(const PlayerCharacter &character,
                                            const PlayerState &player) const {
  Matrix handWorld = MatrixIdentity();
  if (!character.GetBoneWorldMatrix(player, rightHandBone, handWorld)) {
    return MatrixIdentity();
  }
  const Matrix socket = BuildRightHandSocketMatrix(recoilOffset, recoilPitch);
  return MatrixMultiply(socket, handWorld);
}

Vector3 PrimaryWeapon::GetMuzzleWorldPos(const PlayerCharacter &character,
                                         const PlayerState &player) const {
  const Matrix worldMat = ComputeWorldTransform(character, player);
  // Muzzle bore mouth in energy_rifle.glb Y-up space: (0.0, +0.106, +0.562)
  return Vector3Transform({0.0f, 0.106f, 0.562f}, worldMat);
}

Vector3 PrimaryWeapon::GetForegripWorldPos(const PlayerCharacter &character,
                                           const PlayerState &player) const {
  const Matrix worldMat = ComputeWorldTransform(character, player);
  // Foregrip target in energy_rifle.glb Y-up space: (-0.008, +0.022, +0.32)
  return Vector3Transform({-0.008f, 0.022f, 0.32f}, worldMat);
}

void PrimaryWeapon::Draw(const PlayerCharacter &character, const PlayerState &player,
                         Shader shader, bool shadowPass) const {
  (void)shadowPass;
  if (!loaded || !character.loaded) return;

  Model &mutableModel = const_cast<Model &>(model);
  for (int i = 0; i < mutableModel.materialCount; ++i) {
    mutableModel.materials[i].shader = shader;
  }
  mutableModel.transform = ComputeWorldTransform(character, player);
  DrawModel(mutableModel, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}
