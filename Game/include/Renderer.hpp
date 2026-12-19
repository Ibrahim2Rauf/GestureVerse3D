#pragma once

#include <functional>
#include <vector>

#include "EnvironmentAssets.hpp"
#include "GraphicsSettings.hpp"
#include "Player.hpp"
#include "PlayerCharacter.hpp"
#include "ProjectileSystem.hpp"
#include "Terrain.hpp"
#include "Weapon.hpp"
#include "XenoraPredator.hpp"
#include "raylib.h"

class Renderer {
 public:
  bool Init(const GraphicsSettings &settings);
  void Unload();

  void RenderFrame(const Camera3D &camera, const TerrainSystem &terrain,
                   const EnvironmentSystem &environment,
                   const PlayerState &player, Vector3 obstaclePosition,
                   bool debugMode = false,
                   const PlayerCharacter *character = nullptr,
                   const PrimaryWeapon *weapon = nullptr,
                   const ProjectileSystem *projectiles = nullptr,
                   const XenoraPredator *predator = nullptr,
                   const std::vector<XenoraPredator> *enemies = nullptr,
                   const std::function<void()> &extra3D = nullptr,
                   const std::function<void()> &extra2D = nullptr);

  Shader GetSceneShader() const { return sceneShader_; }
  Shader GetTerrainShader() const { return terrainShader_; }
  Shader GetPropInstancedShader() const { return propInstancedShader_; }

 private:
  struct LitShaderLocs {
    int viewPos = -1;
    int lightVp = -1;
    int shadowMap = -1;
    int shadowRes = -1;
    int shadowsEnabled = -1;
  };

  GraphicsSettings settings_{};
  Shader sceneShader_{};
  Shader terrainShader_{};
  Shader propInstancedShader_{};
  Shader shadowInstancedShader_{};
  Shader skyboxShader_{};
  Shader shadowDepthShader_{};
  Shader postProcessShader_{};
  Material shadowDepthMaterial_{};
  RenderTexture2D shadowMap_{};
  RenderTexture2D sceneTarget_{};
  Mesh skyboxMesh_{};
  Material skyboxMaterial_{};
  LitShaderLocs sceneLocs_{};
  LitShaderLocs terrainLocs_{};
  LitShaderLocs propLocs_{};
  int sceneCrystalLightsLoc_ = -1;
  int sceneCrystalCountLoc_ = -1;
  int sceneUseNormalMapLoc_ = -1;
  int terrainCrystalLightsLoc_ = -1;
  int terrainCrystalCountLoc_ = -1;
  int propCrystalLightsLoc_ = -1;
  int propCrystalCountLoc_ = -1;
  int propTimeLoc_ = -1;
  Vector3 lightDir_{};
  bool ownsSceneShader_ = false;
  bool ownsTerrainShader_ = false;
  bool ownsPropShaders_ = false;
  bool ownsSkybox_ = false;
  bool ownsShadowMap_ = false;
  bool ownsPostProcess_ = false;
};
