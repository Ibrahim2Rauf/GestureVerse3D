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

Matrix BuildRightHandSocketMatrix(float adsBlend, float recoilOffset,
                                    float recoilPitch, float recoilRoll) {
  // Interpolate smoothly from carry socket to shoulder-aligned ADS sight socket
  const Vector3 gripOffset = {
      0.004f + adsBlend * 0.012f,
      0.092f + adsBlend * 0.006f,
      0.028f + adsBlend * 0.014f,
  };
  const Vector3 fwd = Vector3Normalize({
      -0.08f + adsBlend * 0.07f,
      0.990f,
      -0.11f + adsBlend * 0.06f,
  });
  const Vector3 upHint = Vector3Normalize({
      0.94f,
      0.04f,
      0.34f - adsBlend * 0.16f,
  });
  const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, upHint));
  const Vector3 up = Vector3Normalize(Vector3CrossProduct(right, fwd));

  // Column-vector basis [right | up | fwd] in RightHand bone space
  Matrix socket = {
      right.x * kWeaponScale, up.x * kWeaponScale, fwd.x * kWeaponScale, gripOffset.x,
      right.y * kWeaponScale, up.y * kWeaponScale, fwd.y * kWeaponScale, gripOffset.y,
      right.z * kWeaponScale, up.z * kWeaponScale, fwd.z * kWeaponScale, gripOffset.z,
      0.0f,                   0.0f,                0.0f,                 1.0f,
  };
  if (recoilOffset > 0.0001f || recoilPitch > 0.0001f || std::fabs(recoilRoll) > 0.0001f) {
    // Apply physical backward stock kick (-Z local), subtle hip-fire shoulder lift (+Y),
    // muzzle climb (-X), and alternating roll
    const float hipLift = recoilOffset * 0.28f * (1.0f - adsBlend);
    const Matrix mRot = MatrixMultiply(MatrixRotateZ(recoilRoll), MatrixRotateX(-recoilPitch));
    const Matrix mRecoil = MatrixMultiply(mRot, MatrixTranslate(0.0f, hipLift, -recoilOffset));
    return MatrixMultiply(mRecoil, socket);
  }
  return socket;
}

Matrix BuildSwordSocketMatrix() {
  // Sword hilt sits inside RightHand palm (+Y_bone wrist->fingers, +X_bone thumb/radial forward)
  const Vector3 gripOffset = {0.012f, 0.088f, 0.022f};
  const Vector3 fwd = Vector3Normalize({0.90f, 0.34f, -0.26f});
  const Vector3 upHint = Vector3Normalize({-0.24f, 0.92f, 0.30f});
  const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, upHint));
  const Vector3 up = Vector3Normalize(Vector3CrossProduct(right, fwd));

  return {
      right.x * kWeaponScale, up.x * kWeaponScale, fwd.x * kWeaponScale, gripOffset.x,
      right.y * kWeaponScale, up.y * kWeaponScale, fwd.y * kWeaponScale, gripOffset.y,
      right.z * kWeaponScale, up.z * kWeaponScale, fwd.z * kWeaponScale, gripOffset.z,
      0.0f,                   0.0f,                0.0f,                 1.0f,
  };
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
    else if (key == "recoil_pitch_kick" && fval >= 0.0f) cfg.recoilPitchKick = fval;
    else if (key == "ads_recoil_scale" && fval > 0.05f) cfg.adsRecoilScale = fval;
    else if (key == "camera_shake" && fval >= 0.0f) cfg.cameraShake = fval;
    else if (key == "ads_distance" && fval > 1.2f) cfg.adsDistance = fval;
    else if (key == "ads_shoulder_offset" && fval >= 0.0f) cfg.adsShoulderOffset = fval;
    else if (key == "ads_fov" && fval >= 15.0f && fval <= 60.0f) cfg.adsFov = fval;
    else if (key == "ads_transition_speed" && fval > 1.0f) cfg.adsTransitionSpeed = fval;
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

bool PrimaryWeapon::LoadSword(const char *glbPath, Shader defaultShader) {
  if (swordModel.meshCount > 0) {
    UnloadModel(swordModel);
  }
  swordModel = {};
  swordLoaded = false;

  swordModel = LoadModel(glbPath);
  if (swordModel.meshCount <= 0) {
    TraceLog(LOG_WARNING, "PrimaryWeapon: failed to load sword model %s", glbPath);
    return false;
  }
  for (int i = 0; i < swordModel.meshCount; ++i) {
    if (swordModel.meshes[i].tangents == nullptr) {
      GenMeshTangents(&swordModel.meshes[i]);
    }
  }
  for (int i = 0; i < swordModel.materialCount; ++i) {
    swordModel.materials[i].shader = defaultShader;
  }
  swordLoaded = true;
  TraceLog(LOG_INFO, "PrimaryWeapon loaded sword '%s': meshes=%d mats=%d",
           glbPath, swordModel.meshCount, swordModel.materialCount);
  return true;
}

void PrimaryWeapon::Unload() {
  if (model.meshCount > 0) {
    UnloadModel(model);
  }
  if (swordModel.meshCount > 0) {
    UnloadModel(swordModel);
  }
  model = {};
  swordModel = {};
  rightHandBone = -1;
  leftHandBone = -1;
  recoilOffset = 0.0f;
  recoilPitch = 0.0f;
  recoilRoll = 0.0f;
  recoilVelBack = 0.0f;
  recoilVelPitch = 0.0f;
  adsBlend = 0.0f;
  loaded = false;
  swordLoaded = false;
}

void PrimaryWeapon::TriggerRecoil(float kickAmount, float pitchAmount, bool isAiming,
                                  float adsScale) {
  // Hip-fire uses stronger kick/pitch so recoil reads clearly from the wider 3rd-person camera;
  // ADS keeps its tighter adsScale tuning unchanged.
  const float backScale = isAiming ? adsScale : 1.55f;
  const float pitchScale = isAiming ? adsScale : 2.15f;
  const float rollScale = isAiming ? adsScale : 1.80f;
  recoilOffset = std::min(0.165f, recoilOffset + kickAmount * backScale * 0.78f);
  recoilVelBack = std::min(1.75f, recoilVelBack + kickAmount * backScale * 6.8f);
  recoilPitch = std::min(0.28f, recoilPitch + pitchAmount * pitchScale * 0.68f);
  recoilVelPitch = std::min(2.75f, recoilVelPitch + pitchAmount * pitchScale * 7.2f);
  recoilRoll = static_cast<float>(recoilPolarity) * 0.032f * rollScale;
  recoilPolarity = -recoilPolarity;
}

void PrimaryWeapon::UpdateFeedback(float dt, bool isAiming, float adsTransitionSpeed) {
  if (dt <= 0.0f) return;

  const float adsTarget = isAiming ? 1.0f : 0.0f;
  const float adsFactor = 1.0f - std::exp(-adsTransitionSpeed * dt);
  adsBlend += (adsTarget - adsBlend) * adsFactor;

  // Frame-rate independent sub-stepped critically damped second-order spring return
  constexpr float kStiffness = 150.0f;
  constexpr float kDamping = 22.5f;
  float remaining = std::min(dt, 0.05f);
  while (remaining > 1e-5f) {
    const float h = std::min(remaining, 0.012f);
    remaining -= h;

    const float accBack = -kStiffness * recoilOffset - kDamping * recoilVelBack;
    recoilVelBack += accBack * h;
    recoilOffset = std::clamp(recoilOffset + recoilVelBack * h, 0.0f, 0.17f);

    const float accPitch = -kStiffness * recoilPitch - kDamping * recoilVelPitch;
    recoilVelPitch += accPitch * h;
    recoilPitch = std::clamp(recoilPitch + recoilVelPitch * h, 0.0f, 0.30f);

    recoilRoll *= std::exp(-18.0f * h);
  }
  if (recoilOffset < 0.0002f && std::fabs(recoilVelBack) < 0.001f) {
    recoilOffset = 0.0f;
    recoilVelBack = 0.0f;
  }
  if (recoilPitch < 0.0002f && std::fabs(recoilVelPitch) < 0.001f) {
    recoilPitch = 0.0f;
    recoilVelPitch = 0.0f;
  }
}

Matrix PrimaryWeapon::ComputeWorldTransform(const PlayerCharacter &character,
                                            const PlayerState &player) const {
  Matrix handWorld = MatrixIdentity();
  if (!character.GetBoneWorldMatrix(player, rightHandBone, handWorld)) {
    return MatrixIdentity();
  }
  const Matrix socket =
      BuildRightHandSocketMatrix(adsBlend, recoilOffset, recoilPitch, recoilRoll);
  return MatrixMultiply(socket, handWorld);
}

Matrix PrimaryWeapon::ComputeSwordWorldTransform(const PlayerCharacter &character,
                                                 const PlayerState &player) const {
  Matrix handWorld = MatrixIdentity();
  if (!character.GetBoneWorldMatrix(player, rightHandBone, handWorld)) {
    return MatrixIdentity();
  }
  return MatrixMultiply(BuildSwordSocketMatrix(), handWorld);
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

  if (player.equippedWeapon == EquippedWeapon::Sword && swordLoaded) {
    Model &mutableSword = const_cast<Model &>(swordModel);
    for (int i = 0; i < mutableSword.materialCount; ++i) {
      mutableSword.materials[i].shader = shader;
    }
    mutableSword.transform = ComputeSwordWorldTransform(character, player);
    DrawModel(mutableSword, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
    return;
  }

  Model &mutableModel = const_cast<Model &>(model);
  for (int i = 0; i < mutableModel.materialCount; ++i) {
    mutableModel.materials[i].shader = shader;
  }
  mutableModel.transform = ComputeWorldTransform(character, player);
  DrawModel(mutableModel, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}
