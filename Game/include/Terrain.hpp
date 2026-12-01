#pragma once

#include "GraphicsSettings.hpp"
#include "raylib.h"

namespace TerrainConfig {
constexpr float kValleyWidth = 200.0f;
constexpr float kValleyLength = 220.0f;
constexpr float kValleyZCenter = -55.0f;
constexpr int kValleyCellsX = 200;
constexpr int kValleyCellsZ = 220;
constexpr float kPlayerMinX = -88.0f;
constexpr float kPlayerMaxX = 88.0f;
constexpr float kPlayerMinZ = -150.0f;
constexpr float kPlayerMaxZ = 42.0f;
}  // namespace TerrainConfig

float GetValleyTerrainHeight(float x, float z);

class TerrainSystem {
 public:
  bool Init(Shader shader, const GraphicsSettings &settings);
  void SetShader(Shader shader);
  void Draw() const;
  void DrawGeometryOnly(Material depthMaterial) const;
  void Unload();

 private:
  void LoadPbrTextures(const GraphicsSettings &settings);
  void UnloadPbrTextures();

  Mesh terrainMesh_ = {};
  Mesh mountainMesh_ = {};
  Material material_ = {};
  Texture2D sandAlbedoRough_ = {};
  Texture2D sandNormal_ = {};
  Texture2D soilAlbedoRough_ = {};
  Texture2D soilNormal_ = {};
  Texture2D cliffAlbedoRough_ = {};
  Texture2D cliffNormal_ = {};
  int hasPbrLoc_ = -1;
  bool hasPbrTextures_ = false;
  bool initialized_ = false;
};
