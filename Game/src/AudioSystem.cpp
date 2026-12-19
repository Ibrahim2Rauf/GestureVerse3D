#include "AudioSystem.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "GraphicsSettings.hpp"
#include "raymath.h"

namespace {

Sound CreateSynthSound(float durationSec, const std::vector<float> &samples) {
  Wave w{};
  w.frameCount = static_cast<unsigned int>(samples.size());
  w.sampleRate = 22050;
  w.sampleSize = 16;
  w.channels = 1;
  auto *pcm = static_cast<int16_t *>(std::malloc(samples.size() * sizeof(int16_t)));
  for (size_t i = 0; i < samples.size(); ++i) {
    float v = std::clamp(samples[i], -1.0f, 1.0f);
    pcm[i] = static_cast<int16_t>(v * 32000.0f);
  }
  w.data = pcm;
  Sound s = LoadSoundFromWave(w);
  UnloadWave(w);
  (void)durationSec;
  return s;
}

Sound BuildMissionPassedSound() {
  // Iconic 80s synth-style ascending victory arpeggio (C5-E5-G5-C6)
  const int sr = 22050;
  const float dur = 1.6f;
  std::vector<float> buf(static_cast<size_t>(sr * dur), 0.0f);
  const float notes[] = {523.25f, 659.25f, 783.99f, 1046.50f};
  for (size_t i = 0; i < buf.size(); ++i) {
    float t = static_cast<float>(i) / sr;
    int nIdx = std::min(3, static_cast<int>(t / 0.16f));
    float freq = notes[nIdx];
    float env = std::exp(-t * 1.8f);
    float s = std::sin(2.0f * PI * freq * t) * 0.55f +
              std::sin(2.0f * PI * freq * 0.5f * t) * 0.25f;
    buf[i] = s * env * 0.7f;
  }
  return CreateSynthSound(dur, buf);
}

Sound BuildMissionFailedSound() {
  const int sr = 22050;
  const float dur = 1.3f;
  std::vector<float> buf(static_cast<size_t>(sr * dur), 0.0f);
  for (size_t i = 0; i < buf.size(); ++i) {
    float t = static_cast<float>(i) / sr;
    float freq = 185.0f - t * 65.0f;
    float env = std::exp(-t * 1.6f);
    buf[i] = (std::sin(2.0f * PI * freq * t) * 0.6f +
              std::sin(2.0f * PI * (freq * 1.03f) * t) * 0.4f) * env * 0.65f;
  }
  return CreateSynthSound(dur, buf);
}

Sound BuildMissileLaunchSound() {
  const int sr = 22050;
  const float dur = 0.55f;
  std::vector<float> buf(static_cast<size_t>(sr * dur), 0.0f);
  for (size_t i = 0; i < buf.size(); ++i) {
    float t = static_cast<float>(i) / sr;
    float freq = 240.0f + t * 520.0f;
    float noise = (static_cast<float>(std::rand() % 2000) / 1000.0f - 1.0f) * 0.35f;
    float env = std::exp(-t * 4.0f);
    buf[i] = (std::sin(2.0f * PI * freq * t) * 0.5f + noise) * env * 0.7f;
  }
  return CreateSynthSound(dur, buf);
}

Sound BuildMissileExplosionSound() {
  const int sr = 22050;
  const float dur = 0.85f;
  std::vector<float> buf(static_cast<size_t>(sr * dur), 0.0f);
  for (size_t i = 0; i < buf.size(); ++i) {
    float t = static_cast<float>(i) / sr;
    float freq = 95.0f * std::exp(-t * 2.5f);
    float noise = (static_cast<float>(std::rand() % 2000) / 1000.0f - 1.0f) * 0.55f;
    float env = std::exp(-t * 3.2f);
    buf[i] = (std::sin(2.0f * PI * freq * t) * 0.65f + noise) * env * 0.85f;
  }
  return CreateSynthSound(dur, buf);
}

Sound BuildAlienAmbienceSound() {
  const int sr = 22050;
  const float dur = 3.0f;
  std::vector<float> buf(static_cast<size_t>(sr * dur), 0.0f);
  for (size_t i = 0; i < buf.size(); ++i) {
    float t = static_cast<float>(i) / sr;
    float lfo = 0.5f + 0.5f * std::sin(2.0f * PI * 0.33f * t);
    float s = std::sin(2.0f * PI * 55.0f * t) * 0.45f +
              std::sin(2.0f * PI * 82.4f * t) * 0.30f * lfo;
    buf[i] = s * 0.25f;
  }
  return CreateSynthSound(dur, buf);
}

const char *GetSoundRelPath(GameSoundId id) {
  switch (id) {
    case GameSoundId::PredatorIdle:   return "assets/audio/predator_idle.wav";
    case GameSoundId::PredatorStep:   return "assets/audio/predator_step.wav";
    case GameSoundId::PredatorRoar:   return "assets/audio/predator_roar.wav";
    case GameSoundId::PredatorAttack: return "assets/audio/predator_attack.wav";
    case GameSoundId::PredatorHit:    return "assets/audio/predator_hit.wav";
    case GameSoundId::PredatorDeath:  return "assets/audio/predator_death.wav";
    case GameSoundId::PlayerHit:      return "assets/audio/player_hit.wav";
    default:                          return nullptr;
  }
}

}  // namespace

bool AudioSystem::Init(bool headlessMode) {
  if (headlessMode) {
    initialized_ = false;
    return false;
  }
  InitAudioDevice();
  if (!IsAudioDeviceReady()) {
    TraceLog(LOG_WARNING, "AUDIO: Audio device unavailable, continuing muted");
    initialized_ = false;
    return false;
  }

  for (size_t i = 0; i < sounds_.size(); ++i) {
    const char *rel = GetSoundRelPath(static_cast<GameSoundId>(i));
    if (!rel) continue;
    const std::string full = ResolveProjectPath(rel);
    if (FileExists(full.c_str())) {
      sounds_[i] = LoadSound(full.c_str());
      loaded_[i] = (sounds_[i].frameCount > 0);
    }
  }
  auto loadSynth = [&](GameSoundId id, Sound s) {
    const size_t idx = static_cast<size_t>(id);
    if (!loaded_[idx] && s.frameCount > 0) {
      sounds_[idx] = s;
      loaded_[idx] = true;
    }
  };
  loadSynth(GameSoundId::MissionPassed, BuildMissionPassedSound());
  loadSynth(GameSoundId::MissionFailed, BuildMissionFailedSound());
  loadSynth(GameSoundId::MissileLaunch, BuildMissileLaunchSound());
  loadSynth(GameSoundId::MissileExplosion, BuildMissileExplosionSound());
  loadSynth(GameSoundId::AlienAmbience, BuildAlienAmbienceSound());

  initialized_ = true;
  TraceLog(LOG_INFO, "AUDIO: Spatial audio initialized");
  return true;
}

void AudioSystem::Unload() {
  if (!initialized_) return;
  for (size_t i = 0; i < sounds_.size(); ++i) {
    if (loaded_[i]) {
      UnloadSound(sounds_[i]);
      loaded_[i] = false;
    }
  }
  if (IsAudioDeviceReady()) {
    CloseAudioDevice();
  }
  initialized_ = false;
}

void AudioSystem::PlaySpatial(GameSoundId id, Vector3 sourcePos,
                              const Camera3D &camera, float baseVolume,
                              float maxDistance) {
  if (!initialized_) return;
  const size_t idx = static_cast<size_t>(id);
  if (idx >= sounds_.size() || !loaded_[idx]) return;

  const Vector3 toSrc = Vector3Subtract(sourcePos, camera.position);
  const float dist = Vector3Length(toSrc);
  if (dist >= maxDistance) return;

  const float atten = 1.0f - std::clamp(dist / std::max(1.0f, maxDistance), 0.0f, 1.0f);
  const float volume = std::clamp(baseVolume * atten * atten, 0.0f, 1.0f);

  const Vector3 fwd = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
  const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, camera.up));
  const Vector3 dir = (dist > 0.01f) ? Vector3Scale(toSrc, 1.0f / dist) : fwd;
  // Raylib SetSoundPan: 0.0 = right, 0.5 = center, 1.0 = left
  const float pan = std::clamp(0.5f - 0.45f * Vector3DotProduct(dir, right), 0.05f, 0.95f);

  SetSoundVolume(sounds_[idx], volume);
  SetSoundPan(sounds_[idx], pan);
  PlaySound(sounds_[idx]);
}

void AudioSystem::PlayUI(GameSoundId id, float volume) {
  if (!initialized_) return;
  const size_t idx = static_cast<size_t>(id);
  if (idx >= sounds_.size() || !loaded_[idx]) return;
  SetSoundVolume(sounds_[idx], std::clamp(volume, 0.0f, 1.0f));
  SetSoundPan(sounds_[idx], 0.5f);
  PlaySound(sounds_[idx]);
}
