#include "PlayerCharacter.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Terrain.hpp"
#include "raymath.h"

namespace {

// Exact world-scaled stride lengths from tools/prepare_commander_apex.py (1.03x model scale)
constexpr float kModelScale = 1.03f;
constexpr float kWalkStrideMeters = 1.788f * kModelScale;  // 1.842m per 2-step cycle
constexpr float kRunStrideMeters = 3.356f * kModelScale;   // 3.457m per 2-step cycle

int FindClipByName(const ModelAnimation *anims, int count, const char *name) {
  for (int i = 0; i < count; ++i) {
    if (std::strcmp(anims[i].name, name) == 0) {
      return i;
    }
  }
  return -1;
}

float WrapFrame(float frame, int keyframeCount) {
  if (keyframeCount <= 1) return 0.0f;
  const float span = static_cast<float>(keyframeCount - 1);
  float wrapped = std::fmod(frame, span);
  if (wrapped < 0.0f) wrapped += span;
  return wrapped;
}

float ClampFrame(float frame, int keyframeCount) {
  if (keyframeCount <= 1) return 0.0f;
  return std::clamp(frame, 0.0f, static_cast<float>(keyframeCount - 1));
}

float AdvanceClipFrame(float frame, float rate, float dt, int keyframeCount, bool loop) {
  if (keyframeCount <= 1) return 0.0f;
  const float next = frame + rate * dt;
  return loop ? WrapFrame(next, keyframeCount) : ClampFrame(next, keyframeCount);
}

bool IsGaitState(CharacterAnimState s) {
  return s == CharacterAnimState::Walk || s == CharacterAnimState::Run ||
         s == CharacterAnimState::AimWalk || s == CharacterAnimState::SwordWalk ||
         s == CharacterAnimState::SwordRun;
}

}  // namespace

bool PlayerCharacter::Load(const char *glbPath, Shader defaultShader) {
  Unload();

  model = LoadModel(glbPath);
  if (model.meshCount <= 0) {
    TraceLog(LOG_WARNING, "PlayerCharacter: failed to load model %s", glbPath);
    return false;
  }

  for (int i = 0; i < model.meshCount; ++i) {
    if (model.meshes[i].tangents == nullptr) {
      GenMeshTangents(&model.meshes[i]);
    }
  }

  for (int i = 0; i < model.materialCount; ++i) {
    model.materials[i].shader = defaultShader;
    TraceLog(LOG_INFO, "  Mat[%d]: albedoTex=%u normalTex=%u",
             i,
             model.materials[i].maps[MATERIAL_MAP_ALBEDO].texture.id,
             model.materials[i].maps[MATERIAL_MAP_NORMAL].texture.id);
  }

  animations = LoadModelAnimations(glbPath, &animCount);
  if (animations == nullptr || animCount <= 0) {
    TraceLog(LOG_WARNING, "PlayerCharacter: no animations found in %s", glbPath);
    UnloadModel(model);
    model = {};
    return false;
  }

  const char *clipNames[static_cast<int>(CharacterAnimState::Count)] = {
      "Idle",       "Walk",      "Run",      "Jump",       "Fall",        "Land",
      "Slide",      "AimIdle",   "AimWalk",  "Recoil",     "HipRecoil",   "SwordIdle",
      "SwordWalk",  "SwordRun",  "SwordLight", "SwordHeavy", "SwordLight2", "SwordUltimate"};

  for (int s = 0; s < static_cast<int>(CharacterAnimState::Count); ++s) {
    clipIndex[s] = FindClipByName(animations, animCount, clipNames[s]);
    if (clipIndex[s] < 0) {
      clipIndex[s] = (s < animCount) ? s : 0;
      TraceLog(LOG_WARNING, "PlayerCharacter: clip '%s' not found by name, falling back to index %d",
               clipNames[s], clipIndex[s]);
    } else if (!IsModelAnimationValid(model, animations[clipIndex[s]])) {
      TraceLog(LOG_WARNING, "PlayerCharacter: animation '%s' skeleton mismatch warning", clipNames[s]);
    }
  }

  TraceLog(LOG_INFO, "PlayerCharacter loaded '%s': meshes=%d mats=%d bones=%u anims=%d",
           glbPath, model.meshCount, model.materialCount, model.skeleton.boneCount, animCount);
  for (int i = 0; i < animCount; ++i) {
    TraceLog(LOG_INFO, "  Anim[%d]: '%s' keyframes=%d bones=%u",
             i, animations[i].name, animations[i].keyframeCount, animations[i].boneCount);
  }

  rightHandBoneIndex = -1;
  leftHandBoneIndex = -1;
  for (unsigned int i = 0; i < model.skeleton.boneCount; ++i) {
    if (std::strcmp(model.skeleton.bones[i].name, "mixamorig:RightHand") == 0) {
      rightHandBoneIndex = static_cast<int>(i);
    } else if (std::strcmp(model.skeleton.bones[i].name, "mixamorig:LeftHand") == 0) {
      leftHandBoneIndex = static_cast<int>(i);
    }
  }
  TraceLog(LOG_INFO, "PlayerCharacter sockets: RightHand=%d LeftHand=%d",
           rightHandBoneIndex, leftHandBoneIndex);

  loaded = true;
  currentState = CharacterAnimState::Idle;
  prevState = CharacterAnimState::Idle;
  currentFrame = 0.0f;
  prevFrame = 0.0f;
  currentRate = 28.0f;
  prevRate = 28.0f;
  currentLoop = true;
  prevLoop = true;
  blendFactor = 1.0f;
  recoilPulse = 0.0f;
  hipFireTimer = 0.0f;
  lastRecoilWasAiming = false;
  wasGrounded = true;

  SetPose(CharacterAnimState::Idle, 0.0f);
  return true;
}

void PlayerCharacter::Unload() {
  if (animations != nullptr && animCount > 0) {
    UnloadModelAnimations(animations, animCount);
  }
  animations = nullptr;
  animCount = 0;

  if (model.meshCount > 0) {
    UnloadModel(model);
  }
  model = {};
  rightHandBoneIndex = -1;
  leftHandBoneIndex = -1;
  loaded = false;
}

void PlayerCharacter::SetPose(CharacterAnimState state, float frame) {
  if (!loaded) return;
  const int idx = clipIndex[static_cast<int>(state)];
  if (idx < 0 || idx >= animCount) return;

  currentState = state;
  prevState = state;
  blendFactor = 1.0f;
  currentFrame = ClampFrame(frame, animations[idx].keyframeCount);
  prevFrame = currentFrame;
  UpdateModelAnimation(model, animations[idx], currentFrame);
}

void PlayerCharacter::ApplyCurrentPose() {
  if (!loaded) return;
  const int curIdx = clipIndex[static_cast<int>(currentState)];
  const int prevIdx = clipIndex[static_cast<int>(prevState)];
  if (curIdx < 0 || curIdx >= animCount) return;

  if (blendFactor < 0.999f && prevIdx >= 0 && prevIdx < animCount) {
    // Allow recoil pulse to show through during hip-fire/ADS transitions once mostly blended
    const CharacterAnimState recoilState =
        lastRecoilWasAiming ? CharacterAnimState::Recoil : CharacterAnimState::HipRecoil;
    const int recoilIdx = clipIndex[static_cast<int>(recoilState)];
    if (recoilPulse > 0.05f && blendFactor >= 0.45f && recoilIdx >= 0 &&
        recoilIdx < animCount && currentState != CharacterAnimState::Slide) {
      UpdateModelAnimationEx(model, animations[curIdx], currentFrame,
                             animations[recoilIdx], 0.0f, recoilPulse);
    } else {
      UpdateModelAnimationEx(model, animations[prevIdx], prevFrame,
                             animations[curIdx], currentFrame, blendFactor);
    }
    return;
  }

  const CharacterAnimState recoilState =
      lastRecoilWasAiming ? CharacterAnimState::Recoil : CharacterAnimState::HipRecoil;
  const int recoilIdx = clipIndex[static_cast<int>(recoilState)];
  if (recoilPulse > 0.01f && recoilIdx >= 0 && recoilIdx < animCount &&
      currentState != CharacterAnimState::Slide) {
    UpdateModelAnimationEx(model, animations[curIdx], currentFrame,
                           animations[recoilIdx], 0.0f, recoilPulse);
  } else {
    UpdateModelAnimation(model, animations[curIdx], currentFrame);
  }
}

void PlayerCharacter::TriggerRecoilPulse(bool isAiming) {
  lastRecoilWasAiming = isAiming;
  if (isAiming) {
    recoilPulse = std::min(0.55f, recoilPulse + 0.34f);
  } else {
    recoilPulse = std::min(0.90f, recoilPulse + 0.68f);
    hipFireTimer = 0.45f;
    // Snap into high-ready hip-fire combat stance when firing from Idle/Walk so rifle recoil is visible
    if (currentState == CharacterAnimState::Idle &&
        clipIndex[static_cast<int>(CharacterAnimState::AimIdle)] >= 0) {
      prevState = currentState;
      prevFrame = currentFrame;
      prevRate = currentRate;
      prevLoop = currentLoop;
      currentState = CharacterAnimState::AimIdle;
      currentFrame = 0.0f;
      blendFactor = 0.55f;
      blendDuration = 0.09f;
    } else if (currentState == CharacterAnimState::Walk &&
               clipIndex[static_cast<int>(CharacterAnimState::AimWalk)] >= 0) {
      prevState = currentState;
      prevFrame = currentFrame;
      prevRate = currentRate;
      prevLoop = currentLoop;
      currentState = CharacterAnimState::AimWalk;
      blendFactor = 0.65f;
      blendDuration = 0.10f;
    }
  }
  ApplyCurrentPose();
}

void PlayerCharacter::UpdateAnimation(const PlayerState &player, float dt) {
  if (!loaded || dt <= 0.0f) return;

  hipFireTimer = std::max(0.0f, hipFireTimer - dt);
  const float decayRate = (player.isAiming || lastRecoilWasAiming) ? 16.0f : 9.8f;
  recoilPulse *= std::exp(-decayRate * dt);
  if (recoilPulse < 0.005f) recoilPulse = 0.0f;

  const float horizSpeed =
      std::sqrt(player.velocity.x * player.velocity.x + player.velocity.z * player.velocity.z);

  const bool justLanded = (!wasGrounded && player.isGrounded);
  wasGrounded = player.isGrounded;

  if (justLanded) {
    landTimer = 0.30f;
  } else if (landTimer > 0.0f) {
    landTimer = std::max(0.0f, landTimer - dt);
  }

  // Smooth state selection with velocity hysteresis so start/stop/walk<->run never chatter
  CharacterAnimState desired = currentState;
  if (player.isMeleeAttacking) {
    if (player.meleeIsUltimate) {
      desired = CharacterAnimState::SwordUltimate;
    } else if (player.meleeIsHeavy) {
      desired = CharacterAnimState::SwordHeavy;
    } else {
      desired = (player.meleeComboStep == 1) ? CharacterAnimState::SwordLight2
                                             : CharacterAnimState::SwordLight;
    }
    landTimer = 0.0f;
  } else if (!player.isGrounded) {
    desired = (player.velocity.y > 0.7f) ? CharacterAnimState::Jump : CharacterAnimState::Fall;
    landTimer = 0.0f;
  } else if (player.isSliding) {
    desired = CharacterAnimState::Slide;
    landTimer = 0.0f;
  } else if (landTimer > 0.0f && !player.isSprinting && horizSpeed < 3.8f) {
    desired = CharacterAnimState::Land;
  } else {
    const float walkEnterSpeed = (currentState == CharacterAnimState::Idle ||
                                  currentState == CharacterAnimState::AimIdle ||
                                  currentState == CharacterAnimState::SwordIdle)
                                     ? 0.22f
                                     : 0.14f;
    const float runEnterSpeed = (currentState == CharacterAnimState::Run ||
                                 currentState == CharacterAnimState::SwordRun)
                                    ? 3.10f
                                    : 3.65f;
    if (player.equippedWeapon == EquippedWeapon::Sword) {
      if (horizSpeed < walkEnterSpeed) {
        desired = CharacterAnimState::SwordIdle;
      } else if ((player.isSprinting && horizSpeed > 2.60f) || horizSpeed > runEnterSpeed) {
        desired = CharacterAnimState::SwordRun;
      } else {
        desired = CharacterAnimState::SwordWalk;
      }
    } else if (player.isAiming) {
      desired = (horizSpeed < walkEnterSpeed) ? CharacterAnimState::AimIdle
                                              : CharacterAnimState::AimWalk;
    } else if (horizSpeed < walkEnterSpeed) {
      desired = (hipFireTimer > 0.0f) ? CharacterAnimState::AimIdle
                                      : CharacterAnimState::Idle;
    } else if ((player.isSprinting && horizSpeed > 2.60f) || horizSpeed > runEnterSpeed) {
      desired = CharacterAnimState::Run;
    } else {
      desired = (hipFireTimer > 0.0f) ? CharacterAnimState::AimWalk
                                      : CharacterAnimState::Walk;
    }
  }

  if (desired != currentState) {
    const int oldIdx = clipIndex[static_cast<int>(currentState)];
    const int newIdx = clipIndex[static_cast<int>(desired)];
    const float oldSpan = (oldIdx >= 0 && animations[oldIdx].keyframeCount > 1)
                              ? static_cast<float>(animations[oldIdx].keyframeCount - 1)
                              : 1.0f;
    const float newSpan = (newIdx >= 0 && animations[newIdx].keyframeCount > 1)
                              ? static_cast<float>(animations[newIdx].keyframeCount - 1)
                              : 1.0f;
    const float oldPhase = currentFrame / oldSpan;

    prevState = currentState;
    prevFrame = currentFrame;
    prevRate = currentRate;
    prevLoop = currentLoop;
    currentState = desired;
    blendFactor = 0.0f;

    if (IsGaitState(prevState) && IsGaitState(currentState)) {
      // Phase-lock Walk <-> Run so stance legs stay synchronized instead of crossing mid-air
      currentFrame = oldPhase * newSpan;
      blendDuration = 0.22f;
    } else if (desired == CharacterAnimState::Jump) {
      currentFrame = 0.0f;
      blendDuration = 0.08f;
    } else if (desired == CharacterAnimState::Fall) {
      currentFrame = 0.0f;
      blendDuration = 0.16f;
    } else if (desired == CharacterAnimState::Land) {
      currentFrame = 0.0f;
      blendDuration = 0.07f;
    } else if (desired == CharacterAnimState::Slide) {
      currentFrame = 0.0f;
      blendDuration = 0.10f;
    } else if (desired == CharacterAnimState::SwordLight || desired == CharacterAnimState::SwordHeavy ||
               desired == CharacterAnimState::SwordLight2 || desired == CharacterAnimState::SwordUltimate) {
      currentFrame = 0.0f;
      blendDuration = 0.06f;
    } else if (desired == CharacterAnimState::Idle || desired == CharacterAnimState::AimIdle ||
               desired == CharacterAnimState::SwordIdle) {
      currentFrame = 0.0f;
      blendDuration = (desired == CharacterAnimState::AimIdle || prevState == CharacterAnimState::AimIdle)
                          ? 0.14f
                          : 0.22f;
    } else {
      // Idle/Land -> Walk/Run/AimWalk
      currentFrame = 0.0f;
      blendDuration = 0.16f;
    }
  }

  const int curIdx = clipIndex[static_cast<int>(currentState)];
  const int prevIdx = clipIndex[static_cast<int>(prevState)];
  if (curIdx < 0 || curIdx >= animCount) return;

  const int curKeyframes = animations[curIdx].keyframeCount;
  const float curSpan = (curKeyframes > 1) ? static_cast<float>(curKeyframes - 1) : 1.0f;

  // Match playback frequency directly to world velocity / true stride length (zero foot sliding)
  float rate = 30.0f;
  bool loop = true;
  switch (currentState) {
    case CharacterAnimState::Idle:
    case CharacterAnimState::AimIdle:
    case CharacterAnimState::SwordIdle:
      rate = 24.0f;
      loop = true;
      break;
    case CharacterAnimState::Walk:
    case CharacterAnimState::AimWalk:
    case CharacterAnimState::SwordWalk: {
      // At 2.45 m/s with 1.842m stride -> 1.33 cycles/s (~0.75s gait cycle)
      const float cyclesPerSec = std::clamp(horizSpeed / kWalkStrideMeters, 0.45f, 1.85f);
      rate = cyclesPerSec * curSpan;
      loop = true;
      break;
    }
    case CharacterAnimState::Run:
    case CharacterAnimState::SwordRun: {
      // At 7.60 m/s with 3.457m stride -> 2.20 cycles/s (~0.45s gait cycle)
      const float cyclesPerSec = std::clamp(horizSpeed / kRunStrideMeters, 1.15f, 2.55f);
      rate = cyclesPerSec * curSpan;
      loop = true;
      break;
    }
    case CharacterAnimState::SwordLight:
    case CharacterAnimState::SwordLight2:
      rate = curSpan / std::max(0.25f, player.meleeDuration > 0.0f ? player.meleeDuration : 0.44f);
      loop = false;
      break;
    case CharacterAnimState::SwordHeavy:
      rate = curSpan / std::max(0.35f, player.meleeDuration > 0.0f ? player.meleeDuration : 0.72f);
      loop = false;
      break;
    case CharacterAnimState::SwordUltimate:
      rate = curSpan / std::max(0.60f, player.meleeDuration > 0.0f ? player.meleeDuration : 1.35f);
      loop = false;
      break;
    case CharacterAnimState::Jump:
      rate = curSpan / 0.42f;
      loop = false;
      break;
    case CharacterAnimState::Fall:
      rate = curSpan / 0.70f;
      loop = true;
      break;
    case CharacterAnimState::Land:
      rate = curSpan / 0.42f;
      loop = false;
      break;
    case CharacterAnimState::Slide:
      rate = curSpan / 0.78f;
      loop = false;
      break;
    default:
      break;
  }

  currentRate = rate;
  currentLoop = loop;
  currentFrame = AdvanceClipFrame(currentFrame, currentRate, dt, curKeyframes, currentLoop);

  if (blendFactor < 1.0f && prevIdx >= 0 && prevIdx < animCount) {
    // Keep previous clip moving naturally during crossfade so blend transitions stay fluid
    prevFrame = AdvanceClipFrame(prevFrame, prevRate, dt, animations[prevIdx].keyframeCount, prevLoop);
    blendFactor = std::min(1.0f, blendFactor + dt / std::max(0.04f, blendDuration));
  } else {
    blendFactor = 1.0f;
  }
  ApplyCurrentPose();
}

float ComputeGroundedSlopeSeat(const PlayerState &player) {
  if (!player.isGrounded) return 0.0f;
  const float fx = std::sin(player.yaw) * 0.28f;
  const float fz = std::cos(player.yaw) * 0.28f;
  const float hC = GetValleyTerrainHeight(player.position.x, player.position.z);
  const float hF = GetValleyTerrainHeight(player.position.x + fx, player.position.z + fz);
  const float hB = GetValleyTerrainHeight(player.position.x - fx, player.position.z - fz);
  return std::clamp(0.5f * (std::min(hF, hB) - hC), -0.06f, 0.0f);
}

Matrix PlayerCharacter::GetWorldTransform(const PlayerState &player) const {
  const float slopeSeat = ComputeGroundedSlopeSeat(player);
  const Matrix mScale = MatrixScale(kModelScale, kModelScale, kModelScale);
  const Matrix mRot = MatrixRotateY(player.yaw);
  const Matrix mTrans =
      MatrixTranslate(player.position.x, player.position.y - 1.0f + slopeSeat, player.position.z);
  return MatrixMultiply(MatrixMultiply(mScale, mRot), mTrans);
}

int PlayerCharacter::FindBoneIndex(const char *boneName) const {
  if (!loaded || boneName == nullptr) return -1;
  for (unsigned int i = 0; i < model.skeleton.boneCount; ++i) {
    if (std::strcmp(model.skeleton.bones[i].name, boneName) == 0) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bool PlayerCharacter::GetBoneWorldMatrix(const PlayerState &player, int boneIndex,
                                         Matrix &outMatrix) const {
  if (!loaded || model.currentPose == nullptr || boneIndex < 0 ||
      boneIndex >= static_cast<int>(model.skeleton.boneCount)) {
    return false;
  }

  const Transform &pose = model.currentPose[boneIndex];
  const Matrix mS = MatrixScale(pose.scale.x, pose.scale.y, pose.scale.z);
  const Matrix mR = QuaternionToMatrix(pose.rotation);
  const Matrix mT = MatrixTranslate(pose.translation.x, pose.translation.y, pose.translation.z);
  const Matrix boneModel = MatrixMultiply(MatrixMultiply(mS, mR), mT);

  outMatrix = MatrixMultiply(boneModel, GetWorldTransform(player));
  return true;
}

void PlayerCharacter::Draw(const PlayerState &player, Shader shader, bool shadowPass) const {
  if (!loaded) return;

  Model &mutableModel = const_cast<Model &>(model);
  for (int i = 0; i < mutableModel.materialCount; ++i) {
    mutableModel.materials[i].shader = shader;
  }

  const float slopeSeat = ComputeGroundedSlopeSeat(player);
  const Vector3 drawPos = {
      player.position.x,
      player.position.y - 1.0f + slopeSeat,
      player.position.z,
  };
  const Vector3 rotAxis = {0.0f, 1.0f, 0.0f};
  const float rotAngle = player.yaw * RAD2DEG;
  const Vector3 scaleVec = {kModelScale, kModelScale, kModelScale};

  DrawModelEx(mutableModel, drawPos, rotAxis, rotAngle, scaleVec, WHITE);
}

const char *PlayerCharacter::GetStateName() const {
  switch (currentState) {
    case CharacterAnimState::Idle: return "Idle";
    case CharacterAnimState::Walk: return "Walk";
    case CharacterAnimState::Run:  return "Run";
    case CharacterAnimState::Jump: return "Jump";
    case CharacterAnimState::Fall: return "Fall";
    case CharacterAnimState::Land: return "Land";
    case CharacterAnimState::Slide: return "Slide";
    case CharacterAnimState::AimIdle: return "AimIdle";
    case CharacterAnimState::AimWalk: return "AimWalk";
    case CharacterAnimState::Recoil: return "Recoil";
    case CharacterAnimState::HipRecoil: return "HipRecoil";
    case CharacterAnimState::SwordIdle: return "SwordIdle";
    case CharacterAnimState::SwordWalk: return "SwordWalk";
    case CharacterAnimState::SwordRun: return "SwordRun";
    case CharacterAnimState::SwordLight: return "SwordLight";
    case CharacterAnimState::SwordHeavy: return "SwordHeavy";
    case CharacterAnimState::SwordLight2: return "SwordLight2";
    case CharacterAnimState::SwordUltimate: return "SwordUltimate";
    default: return "Unknown";
  }
}

float PlayerCharacter::GetPlaybackPhase() const {
  const int idx = clipIndex[static_cast<int>(currentState)];
  if (!loaded || idx < 0 || idx >= animCount || animations[idx].keyframeCount <= 1) {
    return 0.0f;
  }
  return currentFrame / static_cast<float>(animations[idx].keyframeCount - 1);
}
