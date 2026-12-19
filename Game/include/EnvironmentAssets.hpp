#pragma once

#include <array>
#include <vector>

#include "GraphicsSettings.hpp"
#include "Player.hpp"
#include "raylib.h"

enum class PropMaterialType {
  Rock = 0,
  Flora = 1,
  Crystal = 2,
  Beacon = 3,
};

enum class EnvAssetId {
  // Phase C/D Geological Assets
  BoulderAngular = 0,
  BoulderRounded,
  BoulderTall,
  RockCluster,
  MesaButte,
  CliffOverhang,
  CliffWallMass,
  LandmarkSpire,
  LandmarkArch,
  StoneDebris,
  AbandonedBeacon,
  // Phase D Alien Vegetation
  FloraGrassTuft,
  FloraGroundFern,
  FloraShrubBroad,
  FloraShrubSpined,
  FloraTreeCanopy,
  FloraLandmarkBlossom,
  // Phase D Energy Crystals
  CrystalSmallShard,
  CrystalClusterMedium,
  CrystalOutcropLarge,
  CrystalLandmarkSpire,
  Count
};

struct CrystalLight {
  Vector3 position;
  float radius;
};

struct EnvCollider {
  Vector3 center;
  float radius;
  float minY;
  float maxY;
};

class EnvironmentSystem {
 public:
  bool Init(Shader propInstancedShader, const GraphicsSettings &settings);
  void Unload();

  void Draw(Shader propInstancedShader) const;
  void DrawDepth(Shader shadowInstancedShader) const;

  void ResolvePlayerCollision(PlayerState &player, float playerRadius,
                              float playerHalfHeight) const;
  void ResolveCylinderCollision(Vector3 &pos, float radius,
                                float height) const;

  bool Raycast(Vector3 start, Vector3 end, float radius, Vector3 &outHitPos,
               Vector3 &outHitNormal) const;

  int GetTotalInstances() const { return totalInstances_; }
  int GetFloraInstances() const { return floraInstances_; }
  int GetCrystalInstances() const { return crystalInstances_; }
  const std::vector<CrystalLight> &GetCrystalLights() const {
    return crystalLights_;
  }

 private:
  struct AssetBucket {
    Model model = {};
    Material material = {};
    std::vector<Matrix> transforms;
    bool loaded = false;
    PropMaterialType matType = PropMaterialType::Rock;
    bool useBoulderTexture = true;
    float texScale = 0.22f;
  };

  void BuildForgottenValleyLayout();

  std::array<AssetBucket, static_cast<size_t>(EnvAssetId::Count)> buckets_{};
  std::vector<EnvCollider> colliders_;
  std::vector<CrystalLight> crystalLights_;
  Texture2D boulderAlbedoRough_ = {};
  Texture2D boulderNormal_ = {};
  Texture2D cliffAlbedoRough_ = {};
  Texture2D cliffNormal_ = {};
  Texture2D floraAlbedoRough_ = {};
  Texture2D floraNormal_ = {};
  Texture2D crystalAlbedoRough_ = {};
  Texture2D crystalNormal_ = {};
  bool hasBoulderTex_ = false;
  bool hasCliffTex_ = false;
  bool hasFloraTex_ = false;
  bool hasCrystalTex_ = false;
  int albedoLoc_ = -1;
  int normalLoc_ = -1;
  int scaleLoc_ = -1;
  int hasTexLoc_ = -1;
  int propModeLoc_ = -1;
  int totalInstances_ = 0;
  int floraInstances_ = 0;
  int crystalInstances_ = 0;
  bool initialized_ = false;
};
