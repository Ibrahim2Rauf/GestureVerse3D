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
  return s == CharacterAnimState::Walk || s == CharacterAnimState::Run;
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
      "Idle", "Walk", "Run", "Jump", "Fall", "Land", "Slide"};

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

void PlayerCharacter::UpdateAnimation(const PlayerState &player, float dt) {
  if (!loaded || dt <= 0.0f) return;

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
  if (!player.isGrounded) {
    desired = (player.velocity.y > 0.7f) ? CharacterAnimState::Jump : CharacterAnimState::Fall;
    landTimer = 0.0f;
  } else if (player.isSliding) {
    desired = CharacterAnimState::Slide;
    landTimer = 0.0f;
  } else if (landTimer > 0.0f && !player.isSprinting && horizSpeed < 3.8f) {
    desired = CharacterAnimState::Land;
  } else {
    const float walkEnterSpeed = (currentState == CharacterAnimState::Idle) ? 0.22f : 0.14f;
    const float runEnterSpeed = (currentState == CharacterAnimState::Run) ? 3.10f : 3.65f;
    if (horizSpeed < walkEnterSpeed) {
      desired = CharacterAnimState::Idle;
    } else if ((player.isSprinting && horizSpeed > 2.60f) || horizSpeed > runEnterSpeed) {
      desired = CharacterAnimState::Run;
    } else {
      desired = CharacterAnimState::Walk;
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
    } else if (desired == CharacterAnimState::Idle) {
      currentFrame = 0.0f;
      blendDuration = 0.22f;
    } else {
      // Idle/Land -> Walk/Run
      currentFrame = 0.0f;
      blendDuration = 0.18f;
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
      rate = 28.0f;
      loop = true;
      break;
    case CharacterAnimState::Walk: {
      // At 2.45 m/s with 1.842m stride -> 1.33 cycles/s (~0.75s gait cycle)
      const float cyclesPerSec = std::clamp(horizSpeed / kWalkStrideMeters, 0.45f, 1.85f);
      rate = cyclesPerSec * curSpan;
      loop = true;
      break;
    }
    case CharacterAnimState::Run: {
      // At 7.60 m/s with 3.457m stride -> 2.20 cycles/s (~0.45s gait cycle)
      const float cyclesPerSec = std::clamp(horizSpeed / kRunStrideMeters, 1.15f, 2.55f);
      rate = cyclesPerSec * curSpan;
      loop = true;
      break;
    }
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
    if (blendFactor < 0.999f) {
      UpdateModelAnimationEx(model, animations[prevIdx], prevFrame,
                             animations[curIdx], currentFrame, blendFactor);
      return;
    }
  }

  blendFactor = 1.0f;
  UpdateModelAnimation(model, animations[curIdx], currentFrame);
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
