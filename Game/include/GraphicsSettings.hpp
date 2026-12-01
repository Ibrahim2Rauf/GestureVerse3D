#pragma once

#include <string>

enum class GraphicsPreset {
  Low,
  Medium,
  High,
};

struct GraphicsSettings {
  GraphicsPreset preset = GraphicsPreset::High;
  bool msaa4x = true;
  bool enableShadows = true;
  int shadowMapSize = 2048;
  bool enablePostProcess = true;
  bool enableBloom = true;
  int targetFps = 60;
};

// Loads graphics settings from disk, falling back to safe defaults if missing.
GraphicsSettings LoadGraphicsSettings(const char *relativePath);

// Resolves a relative project path (e.g. "assets/..." or "config/...") from common working directories.
std::string ResolveProjectPath(const char *relativePath);
