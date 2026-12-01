#include "GraphicsSettings.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>

#include "raylib.h"

namespace {

std::string Trim(std::string s) {
  auto notSpace = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
  s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
  return s;
}

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

bool ParseBool(const std::string &v, bool fallback) {
  const std::string low = ToLower(v);
  if (low == "true" || low == "1" || low == "yes" || low == "on") return true;
  if (low == "false" || low == "0" || low == "no" || low == "off") return false;
  return fallback;
}

void ApplyPresetDefaults(GraphicsSettings &settings, GraphicsPreset preset) {
  settings.preset = preset;
  switch (preset) {
    case GraphicsPreset::Low:
      settings.msaa4x = false;
      settings.enableShadows = false;
      settings.shadowMapSize = 1024;
      settings.enablePostProcess = false;
      settings.enableBloom = false;
      break;
    case GraphicsPreset::Medium:
      settings.msaa4x = true;
      settings.enableShadows = true;
      settings.shadowMapSize = 1024;
      settings.enablePostProcess = true;
      settings.enableBloom = false;
      break;
    case GraphicsPreset::High:
      settings.msaa4x = true;
      settings.enableShadows = true;
      settings.shadowMapSize = 2048;
      settings.enablePostProcess = true;
      settings.enableBloom = true;
      break;
  }
}

}  // namespace

std::string ResolveProjectPath(const char *relativePath) {
  namespace fs = std::filesystem;
  const fs::path rel(relativePath);

  if (fs::exists(rel)) return rel.string();

  const char *candidates[] = {
      ".",
      "..",
      "../..",
      "GestureVerse3D",
  };
  for (const char *prefix : candidates) {
    const fs::path candidate = fs::path(prefix) / rel;
    if (fs::exists(candidate)) return candidate.string();
  }

  // Also search relative to executable directory (available even without InitWindow)
  const char *appDir = GetApplicationDirectory();
  if (appDir != nullptr && appDir[0] != '\0') {
    const fs::path base(appDir);
    for (const fs::path &p :
         {base / rel, base / ".." / rel, base / "../.." / rel,
          base / "../../.." / rel}) {
      if (fs::exists(p)) return p.lexically_normal().string();
    }
  }

  return rel.string();
}

GraphicsSettings LoadGraphicsSettings(const char *relativePath) {
  GraphicsSettings settings;
  const std::string resolved = ResolveProjectPath(relativePath);
  std::ifstream file(resolved);
  if (!file.is_open()) {
    return settings;
  }

  std::string line;
  while (std::getline(file, line)) {
    const size_t commentPos = line.find('#');
    if (commentPos != std::string::npos) {
      line.erase(commentPos);
    }
    line = Trim(line);
    if (line.empty()) continue;

    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;

    const std::string key = ToLower(Trim(line.substr(0, eq)));
    const std::string val = Trim(line.substr(eq + 1));

    if (key == "preset") {
      const std::string low = ToLower(val);
      if (low == "low") ApplyPresetDefaults(settings, GraphicsPreset::Low);
      else if (low == "medium") ApplyPresetDefaults(settings, GraphicsPreset::Medium);
      else if (low == "high") ApplyPresetDefaults(settings, GraphicsPreset::High);
    } else if (key == "msaa4x") {
      settings.msaa4x = ParseBool(val, settings.msaa4x);
    } else if (key == "shadows") {
      settings.enableShadows = ParseBool(val, settings.enableShadows);
    } else if (key == "shadow_map_size") {
      try {
        const int sz = std::stoi(val);
        if (sz >= 512 && sz <= 4096) settings.shadowMapSize = sz;
      } catch (...) {
      }
    } else if (key == "post_process") {
      settings.enablePostProcess = ParseBool(val, settings.enablePostProcess);
    } else if (key == "bloom") {
      settings.enableBloom = ParseBool(val, settings.enableBloom);
    } else if (key == "target_fps") {
      try {
        const int fps = std::stoi(val);
        if (fps >= 30 && fps <= 240) settings.targetFps = fps;
      } catch (...) {
      }
    }
  }

  return settings;
}
