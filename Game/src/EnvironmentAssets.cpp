#include "EnvironmentAssets.hpp"

#include <cmath>
#include <filesystem>

#include "Terrain.hpp"
#include "TextureUtils.hpp"
#include "raymath.h"
#include "rlgl.h"

namespace {

struct AssetDef {
  EnvAssetId id;
  const char *relPath;
  PropMaterialType matType;
  bool useBoulderTexture;
  float texScale;
};

constexpr AssetDef kAssetDefs[] = {
    {EnvAssetId::BoulderAngular, "assets/models/environment/boulder_angular.glb", PropMaterialType::Rock, true, 0.22f},
    {EnvAssetId::BoulderRounded, "assets/models/environment/boulder_rounded.glb", PropMaterialType::Rock, true, 0.22f},
    {EnvAssetId::BoulderTall, "assets/models/environment/boulder_tall.glb", PropMaterialType::Rock, true, 0.16f},
    {EnvAssetId::RockCluster, "assets/models/environment/rock_cluster.glb", PropMaterialType::Rock, true, 0.19f},
    {EnvAssetId::MesaButte, "assets/models/environment/mesa_butte.glb", PropMaterialType::Rock, false, 0.085f},
    {EnvAssetId::CliffOverhang, "assets/models/environment/cliff_overhang.glb", PropMaterialType::Rock, false, 0.095f},
    {EnvAssetId::CliffWallMass, "assets/models/environment/cliff_wall_mass.glb", PropMaterialType::Rock, false, 0.085f},
    {EnvAssetId::LandmarkSpire, "assets/models/environment/landmark_spire.glb", PropMaterialType::Rock, false, 0.075f},
    {EnvAssetId::LandmarkArch, "assets/models/environment/landmark_arch.glb", PropMaterialType::Rock, false, 0.085f},
    {EnvAssetId::StoneDebris, "assets/models/environment/stone_debris.glb", PropMaterialType::Rock, true, 0.24f},
    {EnvAssetId::AbandonedBeacon, "assets/models/environment/abandoned_beacon.glb", PropMaterialType::Beacon, false, 1.0f},

    {EnvAssetId::FloraGrassTuft, "assets/models/flora/flora_grass_tuft.glb", PropMaterialType::Flora, false, 1.0f},
    {EnvAssetId::FloraGroundFern, "assets/models/flora/flora_ground_fern.glb", PropMaterialType::Flora, false, 1.0f},
    {EnvAssetId::FloraShrubBroad, "assets/models/flora/flora_shrub_broad.glb", PropMaterialType::Flora, false, 1.0f},
    {EnvAssetId::FloraShrubSpined, "assets/models/flora/flora_shrub_spined.glb", PropMaterialType::Flora, false, 1.0f},
    {EnvAssetId::FloraTreeCanopy, "assets/models/flora/flora_tree_canopy.glb", PropMaterialType::Flora, false, 1.0f},
    {EnvAssetId::FloraLandmarkBlossom, "assets/models/flora/flora_landmark_blossom.glb", PropMaterialType::Flora, false, 1.0f},

    {EnvAssetId::CrystalSmallShard, "assets/models/crystals/crystal_small_shard.glb", PropMaterialType::Crystal, false, 1.0f},
    {EnvAssetId::CrystalClusterMedium, "assets/models/crystals/crystal_cluster_medium.glb", PropMaterialType::Crystal, false, 1.0f},
    {EnvAssetId::CrystalOutcropLarge, "assets/models/crystals/crystal_outcrop_large.glb", PropMaterialType::Crystal, false, 1.0f},
    {EnvAssetId::CrystalLandmarkSpire, "assets/models/crystals/crystal_landmark_spire.glb", PropMaterialType::Crystal, false, 1.0f},
};

Matrix MakeTransform(Vector3 pos, Vector3 rotDeg, Vector3 scale) {
  const Matrix s = MatrixScale(scale.x, scale.y, scale.z);
  const Matrix r = MatrixRotateXYZ(
      {rotDeg.x * DEG2RAD, rotDeg.y * DEG2RAD, rotDeg.z * DEG2RAD});
  const Matrix t = MatrixTranslate(pos.x, pos.y, pos.z);
  return MatrixMultiply(MatrixMultiply(s, r), t);
}

}  // namespace

bool EnvironmentSystem::Init(Shader propInstancedShader,
                             const GraphicsSettings &settings) {
  const int filterMode = (settings.preset == GraphicsPreset::High)
                             ? TEXTURE_FILTER_ANISOTROPIC_4X
                             : TEXTURE_FILTER_TRILINEAR;

  boulderAlbedoRough_ = LoadPackedAlbedoRoughness(
      "assets/textures/rocks/boulder_albedo.png",
      "assets/textures/rocks/boulder_roughness.png", filterMode);
  boulderNormal_ = LoadPbrNormalTexture(
      "assets/textures/rocks/boulder_normal.png", filterMode);
  hasBoulderTex_ = (boulderAlbedoRough_.id > 0 && boulderNormal_.id > 0);

  cliffAlbedoRough_ = LoadPackedAlbedoRoughness(
      "assets/textures/terrain/cliff_albedo.png",
      "assets/textures/terrain/cliff_roughness.png", filterMode);
  cliffNormal_ = LoadPbrNormalTexture(
      "assets/textures/terrain/cliff_normal.png", filterMode);
  hasCliffTex_ = (cliffAlbedoRough_.id > 0 && cliffNormal_.id > 0);

  floraAlbedoRough_ = LoadPackedAlbedoRoughness(
      "assets/textures/flora/flora_albedo.png",
      "assets/textures/flora/flora_roughness.png", filterMode);
  floraNormal_ = LoadPbrNormalTexture(
      "assets/textures/flora/flora_normal.png", filterMode);
  hasFloraTex_ = (floraAlbedoRough_.id > 0 && floraNormal_.id > 0);

  crystalAlbedoRough_ = LoadPackedAlbedoRoughness(
      "assets/textures/crystals/crystal_albedo.png",
      "assets/textures/crystals/crystal_roughness.png", filterMode);
  crystalNormal_ = LoadPbrNormalTexture(
      "assets/textures/crystals/crystal_normal.png", filterMode);
  hasCrystalTex_ = (crystalAlbedoRough_.id > 0 && crystalNormal_.id > 0);

  albedoLoc_ = GetShaderLocation(propInstancedShader, "propAlbedoRoughMap");
  normalLoc_ = GetShaderLocation(propInstancedShader, "propNormalMap");
  scaleLoc_ = GetShaderLocation(propInstancedShader, "propTexScale");
  hasTexLoc_ = GetShaderLocation(propInstancedShader, "hasPropTextures");
  propModeLoc_ = GetShaderLocation(propInstancedShader, "propMode");

  for (const AssetDef &def : kAssetDefs) {
    const size_t idx = static_cast<size_t>(def.id);
    AssetBucket &bucket = buckets_[idx];
    bucket.matType = def.matType;
    bucket.useBoulderTexture = def.useBoulderTexture;
    bucket.texScale = def.texScale;

    const std::string resolved = ResolveProjectPath(def.relPath);
    if (!std::filesystem::exists(resolved)) {
      TraceLog(LOG_WARNING, "ENV: Missing model asset (%s), skipping",
               resolved.c_str());
      continue;
    }

    bucket.model = LoadModel(resolved.c_str());
    if (bucket.model.meshCount <= 0) {
      TraceLog(LOG_WARNING, "ENV: Failed to load meshes from (%s)",
               resolved.c_str());
      continue;
    }

    for (int m = 0; m < bucket.model.meshCount; ++m) {
      if (bucket.model.meshes[m].tangents == nullptr) {
        GenMeshTangents(&bucket.model.meshes[m]);
      }
    }

    bucket.material = LoadMaterialDefault();
    bucket.material.shader = propInstancedShader;
    bucket.loaded = true;
    TraceLog(LOG_INFO, "ENV: Loaded model (%s | %d meshes, %d tris)",
             resolved.c_str(), bucket.model.meshCount,
             bucket.model.meshes[0].triangleCount);
  }

  BuildForgottenValleyLayout();
  initialized_ = true;
  return true;
}

void EnvironmentSystem::BuildForgottenValleyLayout() {
  totalInstances_ = 0;
  floraInstances_ = 0;
  crystalInstances_ = 0;
  colliders_.clear();
  crystalLights_.clear();

  auto addGrounded = [&](EnvAssetId id, float x, float z, float sinkY,
                         Vector3 rotDeg, Vector3 scale, float colRadius,
                         float colHeight, float glowRadius = 0.0f,
                         float glowHeightOffset = 0.9f) {
    const size_t idx = static_cast<size_t>(id);
    if (!buckets_[idx].loaded) return;

    const float y = GetValleyTerrainHeight(x, z) - sinkY;
    buckets_[idx].transforms.push_back(MakeTransform({x, y, z}, rotDeg, scale));
    ++totalInstances_;
    if (buckets_[idx].matType == PropMaterialType::Flora) ++floraInstances_;
    else if (buckets_[idx].matType == PropMaterialType::Crystal) ++crystalInstances_;

    if (colRadius > 0.0f) {
      colliders_.push_back(EnvCollider{{x, y, z}, colRadius, y - 1.5f, y + colHeight});
    }
    if (glowRadius > 0.0f && crystalLights_.size() < 16) {
      crystalLights_.push_back(
          CrystalLight{{x, y + glowHeightOffset, z}, glowRadius});
    }
  };

  // =========================================================================
  // WIDE MULTI-ROUTE XENORA-7 FORGOTTEN VALLEY COMPOSITION
  // 1. Landing Basin | 2. Main Open Valley | 3. Hero Arch & Western Terrace
  // 4. Eastern Crystal Crater | 5. Rocky Exploration Pocket | 6. Horizon Vista
  // =========================================================================

  // --- 1. Landing Basin & Scattered Floor Debris (wide & open around spawn 0,0) ---
  addGrounded(EnvAssetId::StoneDebris, -3.8f, -6.5f, 0.04f, {0, 22, 0}, {1.05f, 0.90f, 1.05f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, 4.6f, -11.0f, 0.04f, {0, 118, 0}, {1.15f, 0.95f, 1.10f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, -9.5f, -16.5f, 0.04f, {0, 64, 0}, {1.20f, 1.00f, 1.15f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, 11.0f, -19.5f, 0.04f, {0, -45, 0}, {1.25f, 1.00f, 1.20f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, -0.4f, -24.2f, 0.04f, {0, 140, 0}, {1.10f, 0.88f, 1.05f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, 7.5f, -34.0f, 0.04f, {0, -82, 0}, {1.25f, 0.95f, 1.20f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, -13.5f, -43.0f, 0.04f, {0, 35, 0}, {1.30f, 1.00f, 1.25f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, 2.5f, -52.0f, 0.04f, {0, 92, 0}, {1.15f, 0.90f, 1.15f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, -24.5f, -48.0f, 0.04f, {0, 155, 0}, {1.20f, 0.95f, 1.20f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, 21.0f, -49.0f, 0.04f, {0, -18, 0}, {1.35f, 1.05f, 1.30f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, -6.5f, -70.0f, 0.04f, {0, 48, 0}, {1.25f, 0.95f, 1.25f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, 12.5f, -78.0f, 0.04f, {0, -130, 0}, {1.30f, 1.00f, 1.25f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::StoneDebris, -2.0f, -92.0f, 0.04f, {0, 12, 0}, {1.35f, 1.05f, 1.30f}, 0.0f, 0.0f);

  // Foreground flanking boulder gardens & alien flora/crystal pockets (leaving wide entrance vista open)
  addGrounded(EnvAssetId::RockCluster, -12.5f, -9.5f, 0.28f, {0, 28, 0}, {1.25f, 1.15f, 1.20f}, 2.8f, 2.4f);
  addGrounded(EnvAssetId::BoulderAngular, -15.8f, -5.5f, 0.22f, {3, 72, -2}, {1.15f, 1.05f, 1.10f}, 1.55f, 1.6f);
  addGrounded(EnvAssetId::BoulderRounded, -7.8f, -14.2f, 0.22f, {-2, 130, 4}, {0.95f, 0.85f, 0.92f}, 1.30f, 1.2f);
  addGrounded(EnvAssetId::CrystalOutcropLarge, -10.2f, -12.8f, 0.14f, {4, -28, -3}, {0.82f, 0.88f, 0.82f}, 1.25f, 3.2f, 12.0f, 1.5f);
  addGrounded(EnvAssetId::CrystalSmallShard, -8.5f, -9.2f, 0.04f, {2, 44, -2}, {0.95f, 0.95f, 0.95f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraTreeCanopy, -15.2f, -13.5f, 0.10f, {0, 26, 0}, {1.12f, 1.10f, 1.12f}, 0.45f, 5.0f);
  addGrounded(EnvAssetId::FloraShrubBroad, -8.8f, -7.2f, 0.05f, {2, 48, -2}, {1.00f, 0.96f, 1.00f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraShrubSpined, -13.2f, -16.2f, 0.05f, {0, 110, 0}, {1.05f, 1.05f, 1.05f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGroundFern, -9.8f, -10.8f, 0.04f, {0, 18, 0}, {1.10f, 1.05f, 1.10f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, -7.8f, -5.8f, 0.03f, {0, 72, 0}, {1.15f, 1.15f, 1.15f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, -11.4f, -15.2f, 0.03f, {0, 145, 0}, {1.20f, 1.15f, 1.20f}, 0.0f, 0.0f);

  addGrounded(EnvAssetId::RockCluster, 13.5f, -11.0f, 0.28f, {0, -68, 0}, {1.30f, 1.18f, 1.25f}, 2.9f, 2.5f);
  addGrounded(EnvAssetId::BoulderRounded, 10.5f, -6.5f, 0.22f, {-2, 145, 5}, {1.05f, 0.92f, 1.00f}, 1.45f, 1.3f);
  addGrounded(EnvAssetId::BoulderTall, 16.5f, -15.5f, 0.35f, {1, -55, 2}, {1.05f, 1.10f, 1.02f}, 1.65f, 4.0f);
  addGrounded(EnvAssetId::CrystalOutcropLarge, 12.2f, -14.2f, 0.14f, {3, 145, 2}, {0.86f, 0.92f, 0.86f}, 1.30f, 3.4f, 12.5f, 1.6f);
  addGrounded(EnvAssetId::CrystalSmallShard, 9.6f, -11.5f, 0.04f, {-3, 18, 2}, {1.00f, 1.00f, 1.00f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraShrubBroad, 11.5f, -8.8f, 0.05f, {0, -36, 0}, {1.12f, 1.08f, 1.12f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraTreeCanopy, 17.5f, -19.5f, 0.10f, {0, -112, 0}, {1.15f, 1.12f, 1.15f}, 0.45f, 5.2f);
  addGrounded(EnvAssetId::FloraGroundFern, 9.2f, -8.5f, 0.04f, {0, 88, 0}, {1.10f, 1.05f, 1.10f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, 10.2f, -13.0f, 0.03f, {0, 35, 0}, {1.20f, 1.15f, 1.20f}, 0.0f, 0.0f);

  // Rear landing perimeter framing
  addGrounded(EnvAssetId::BoulderRounded, -11.5f, 8.5f, 0.24f, {3, -35, 2}, {1.30f, 1.15f, 1.20f}, 1.75f, 1.6f);
  addGrounded(EnvAssetId::RockCluster, 12.8f, 9.5f, 0.28f, {0, 160, 0}, {1.35f, 1.20f, 1.25f}, 2.9f, 2.4f);
  addGrounded(EnvAssetId::CrystalClusterMedium, 10.8f, 7.2f, 0.10f, {0, -140, 0}, {0.95f, 0.95f, 0.95f}, 0.85f, 1.9f, 8.5f, 1.0f);
  addGrounded(EnvAssetId::FloraShrubBroad, -9.2f, 10.5f, 0.05f, {0, 115, 0}, {1.05f, 1.00f, 1.05f}, 0.0f, 0.0f);

  // --- 2. Main Open Central Valley Islands & Sparse Desert Growth (z = -24 to -78) ---
  // Asymmetric standalone islands leaving generous exploration room between Central, West & East
  addGrounded(EnvAssetId::RockCluster, -4.8f, -29.5f, 0.28f, {0, 108, 0}, {1.15f, 1.08f, 1.12f}, 2.6f, 2.3f);
  addGrounded(EnvAssetId::BoulderAngular, 5.8f, -26.5f, 0.24f, {-4, 190, 3}, {1.05f, 0.95f, 1.00f}, 1.45f, 1.4f);
  addGrounded(EnvAssetId::CrystalSmallShard, -2.8f, -31.2f, 0.04f, {2, 95, 0}, {1.05f, 1.05f, 1.05f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, -5.8f, -27.2f, 0.03f, {0, 48, 0}, {1.20f, 1.15f, 1.20f}, 0.0f, 0.0f);

  addGrounded(EnvAssetId::BoulderTall, 8.5f, -43.5f, 0.38f, {2, -40, 2}, {1.18f, 1.24f, 1.14f}, 1.85f, 4.6f);
  addGrounded(EnvAssetId::BoulderRounded, 5.2f, -40.8f, 0.22f, {3, 25, -4}, {0.90f, 0.82f, 0.88f}, 1.25f, 1.2f);
  addGrounded(EnvAssetId::CrystalClusterMedium, 6.2f, -45.5f, 0.10f, {0, -52, 0}, {1.05f, 1.08f, 1.05f}, 0.90f, 2.2f, 10.0f, 1.1f);
  addGrounded(EnvAssetId::FloraShrubBroad, 4.2f, -43.2f, 0.05f, {0, 74, 0}, {1.05f, 1.00f, 1.05f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGroundFern, 7.8f, -39.5f, 0.04f, {0, 12, 0}, {1.15f, 1.10f, 1.15f}, 0.0f, 0.0f);

  addGrounded(EnvAssetId::MesaButte, 4.5f, -66.5f, 0.60f, {0, -24, 0}, {1.05f, 1.15f, 1.00f}, 3.9f, 5.4f);
  addGrounded(EnvAssetId::RockCluster, 1.2f, -61.5f, 0.28f, {0, 42, 0}, {1.20f, 1.10f, 1.15f}, 2.7f, 2.3f);
  addGrounded(EnvAssetId::CrystalClusterMedium, 0.5f, -64.5f, 0.10f, {0, 22, 0}, {1.02f, 1.05f, 1.02f}, 0.90f, 2.1f, 9.5f, 1.0f);
  addGrounded(EnvAssetId::FloraShrubSpined, 8.2f, -63.0f, 0.05f, {0, -95, 0}, {1.10f, 1.10f, 1.10f}, 0.0f, 0.0f);

  // --- 3. Hero Natural Stone Arch (diagonal canyon gateway linking Central Basin & Western Terrace) ---
  const float archX = -10.8f;
  const float archZ = -51.0f;
  const float archYawDeg = 28.0f;
  const float archScaleXZ = 1.52f;
  const float archScaleY = 1.58f;
  addGrounded(EnvAssetId::LandmarkArch, archX, archZ, 0.85f, {0, archYawDeg, 0},
              {archScaleXZ, archScaleY, archScaleXZ}, 0.0f, 0.0f);
  const float archRad = archYawDeg * DEG2RAD;
  const float pierLocalX = 6.1f * archScaleXZ;
  for (float sign : {-1.0f, 1.0f}) {
    const float px = archX + sign * pierLocalX * std::cos(archRad);
    const float pz = archZ - sign * pierLocalX * std::sin(archRad);
    const float py = GetValleyTerrainHeight(px, pz);
    colliders_.push_back(EnvCollider{{px, py, pz}, 2.65f, py - 1.5f, py + 12.0f});
  }
  addGrounded(EnvAssetId::RockCluster, -18.5f, -46.0f, 0.30f, {0, -18, 0}, {1.25f, 1.18f, 1.20f}, 2.8f, 2.4f);
  addGrounded(EnvAssetId::BoulderAngular, -2.5f, -55.8f, 0.24f, {-3, 88, 4}, {1.10f, 1.02f, 1.05f}, 1.50f, 1.5f);
  addGrounded(EnvAssetId::FloraLandmarkBlossom, -18.2f, -53.8f, 0.14f, {0, 32, 0}, {1.15f, 1.15f, 1.15f}, 0.58f, 6.6f);

  // --- 4. Western Terrace Exploration Loop & Derelict Survey Beacon (x = -18 to -36) ---
  addGrounded(EnvAssetId::MesaButte, -29.5f, -34.0f, 0.65f, {0, 18, 0}, {1.25f, 1.35f, 1.20f}, 4.6f, 6.2f);
  addGrounded(EnvAssetId::MesaButte, -31.0f, -66.0f, 0.65f, {0, 74, 0}, {1.30f, 1.40f, 1.22f}, 4.8f, 6.5f);
  addGrounded(EnvAssetId::BoulderTall, -20.5f, -29.5f, 0.38f, {2, 60, -2}, {1.10f, 1.15f, 1.08f}, 1.70f, 4.4f);
  addGrounded(EnvAssetId::AbandonedBeacon, -26.5f, -54.5f, 0.15f, {8, -32, -6}, {1.20f, 1.20f, 1.20f}, 0.75f, 3.4f, 6.5f, 2.2f);
  addGrounded(EnvAssetId::CrystalOutcropLarge, -25.2f, -57.2f, 0.16f, {-3, 45, 2}, {0.95f, 1.02f, 0.95f}, 1.45f, 3.8f, 13.0f, 1.8f);
  addGrounded(EnvAssetId::CrystalClusterMedium, -24.0f, -34.5f, 0.10f, {0, 118, 0}, {1.05f, 1.05f, 1.05f}, 0.90f, 2.1f, 9.5f, 1.1f);
  addGrounded(EnvAssetId::FloraTreeCanopy, -23.5f, -40.5f, 0.10f, {0, 82, 0}, {1.12f, 1.12f, 1.12f}, 0.45f, 5.2f);
  addGrounded(EnvAssetId::FloraShrubBroad, -22.5f, -53.0f, 0.05f, {0, -18, 0}, {1.15f, 1.10f, 1.15f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraShrubSpined, -28.0f, -46.0f, 0.05f, {0, 140, 0}, {1.12f, 1.12f, 1.12f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGroundFern, -24.5f, -55.8f, 0.04f, {0, 52, 0}, {1.20f, 1.10f, 1.20f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, -21.5f, -36.5f, 0.03f, {0, 18, 0}, {1.25f, 1.20f, 1.25f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, -27.2f, -52.5f, 0.03f, {0, -85, 0}, {1.25f, 1.20f, 1.25f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, -22.0f, -63.0f, 0.03f, {0, 118, 0}, {1.20f, 1.15f, 1.20f}, 0.0f, 0.0f);

  // --- 5. Eastern Crystal-Rich Crater & Bench (x = +17 to +38, z = -28 to -84) ---
  addGrounded(EnvAssetId::MesaButte, 30.5f, -54.0f, 0.70f, {0, -110, 0}, {1.45f, 1.65f, 1.35f}, 5.4f, 7.6f);
  addGrounded(EnvAssetId::RockCluster, 18.5f, -34.0f, 0.30f, {0, -82, 0}, {1.30f, 1.20f, 1.25f}, 2.9f, 2.5f);
  addGrounded(EnvAssetId::BoulderAngular, 21.5f, -68.0f, 0.25f, {-3, 30, 2}, {1.25f, 1.15f, 1.20f}, 1.75f, 1.7f);
  addGrounded(EnvAssetId::AbandonedBeacon, 21.5f, -36.5f, 0.18f, {-12, 115, 9}, {1.18f, 1.18f, 1.18f}, 0.75f, 3.2f, 6.5f, 2.1f);
  addGrounded(EnvAssetId::CrystalLandmarkSpire, 25.5f, -50.5f, 0.24f, {2, -62, 2}, {1.10f, 1.18f, 1.10f}, 2.40f, 7.4f, 18.5f, 3.2f);
  addGrounded(EnvAssetId::CrystalOutcropLarge, 22.8f, -55.0f, 0.16f, {-3, 18, 3}, {1.05f, 1.12f, 1.05f}, 1.55f, 4.2f, 14.5f, 2.0f);
  addGrounded(EnvAssetId::CrystalOutcropLarge, 27.5f, -45.5f, 0.16f, {3, -125, -2}, {0.98f, 1.05f, 0.98f}, 1.45f, 3.9f, 13.5f, 1.8f);
  addGrounded(EnvAssetId::CrystalClusterMedium, 19.2f, -51.5f, 0.10f, {0, 48, 0}, {1.12f, 1.15f, 1.12f}, 0.95f, 2.4f, 10.5f, 1.2f);
  addGrounded(EnvAssetId::CrystalClusterMedium, 25.8f, -58.5f, 0.10f, {0, -90, 0}, {1.08f, 1.12f, 1.08f}, 0.92f, 2.3f, 10.0f, 1.1f);
  addGrounded(EnvAssetId::CrystalSmallShard, 17.5f, -47.0f, 0.04f, {2, -20, 3}, {1.15f, 1.15f, 1.15f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::CrystalSmallShard, 21.8f, -48.2f, 0.04f, {-2, 72, 2}, {1.10f, 1.10f, 1.10f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraTreeCanopy, 22.5f, -61.5f, 0.10f, {0, -142, 0}, {1.18f, 1.18f, 1.18f}, 0.48f, 5.4f);
  addGrounded(EnvAssetId::FloraShrubBroad, 19.5f, -44.0f, 0.05f, {0, 42, 0}, {1.12f, 1.08f, 1.12f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraShrubSpined, 28.0f, -58.0f, 0.05f, {0, -38, 0}, {1.12f, 1.12f, 1.12f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGroundFern, 22.0f, -52.5f, 0.04f, {0, 12, 0}, {1.20f, 1.12f, 1.20f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, 18.0f, -55.0f, 0.03f, {0, 134, 0}, {1.25f, 1.20f, 1.25f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, 24.5f, -44.0f, 0.03f, {0, -28, 0}, {1.25f, 1.20f, 1.25f}, 0.0f, 0.0f);

  // --- 6. Northern Rocky Exploration Pocket & Arch-Through Sightlines (z = -72 to -102) ---
  addGrounded(EnvAssetId::MesaButte, -16.5f, -80.0f, 0.65f, {0, 64, 0}, {1.20f, 1.32f, 1.15f}, 4.5f, 6.2f);
  addGrounded(EnvAssetId::BoulderTall, -8.5f, -77.5f, 0.36f, {2, 115, -2}, {1.05f, 1.12f, 1.02f}, 1.65f, 4.2f);
  addGrounded(EnvAssetId::RockCluster, 12.0f, -82.0f, 0.30f, {0, 15, 0}, {1.35f, 1.22f, 1.28f}, 3.0f, 2.6f);
  addGrounded(EnvAssetId::BoulderRounded, -3.5f, -86.5f, 0.24f, {2, 170, -2}, {1.25f, 1.12f, 1.18f}, 1.70f, 1.6f);
  addGrounded(EnvAssetId::FloraLandmarkBlossom, 14.5f, -76.5f, 0.12f, {0, -120, 0}, {1.15f, 1.15f, 1.15f}, 0.56f, 6.4f);
  addGrounded(EnvAssetId::CrystalLandmarkSpire, -12.5f, -89.5f, 0.24f, {2, 42, -2}, {1.08f, 1.15f, 1.08f}, 2.30f, 7.2f, 18.0f, 3.1f);
  addGrounded(EnvAssetId::CrystalClusterMedium, -5.5f, -84.0f, 0.10f, {0, -76, 0}, {1.12f, 1.15f, 1.12f}, 0.95f, 2.3f, 10.0f, 1.1f);
  addGrounded(EnvAssetId::CrystalClusterMedium, 8.5f, -88.5f, 0.10f, {0, 84, 0}, {1.15f, 1.18f, 1.15f}, 0.98f, 2.4f, 10.5f, 1.2f);
  addGrounded(EnvAssetId::FloraTreeCanopy, -18.5f, -92.0f, 0.10f, {0, 44, 0}, {1.18f, 1.18f, 1.18f}, 0.48f, 5.4f);
  addGrounded(EnvAssetId::FloraShrubBroad, -9.2f, -81.5f, 0.05f, {0, 16, 0}, {1.15f, 1.10f, 1.15f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, -6.5f, -88.0f, 0.03f, {0, 118, 0}, {1.25f, 1.20f, 1.25f}, 0.0f, 0.0f);
  addGrounded(EnvAssetId::FloraGrassTuft, 6.2f, -92.0f, 0.03f, {0, -28, 0}, {1.30f, 1.25f, 1.30f}, 0.0f, 0.0f);

  // --- 7. Outer Grounded Canyon Buttresses & Anchored Overhangs (wide valley flanks ±34..±44) ---
  addGrounded(EnvAssetId::CliffWallMass, -34.0f, -14.0f, 1.3f, {0, 18, 2}, {2.0f, 1.9f, 1.9f}, 5.2f, 15.0f);
  addGrounded(EnvAssetId::CliffWallMass, 34.0f, -12.0f, 1.3f, {0, -145, -2}, {2.1f, 2.0f, 2.0f}, 5.4f, 15.5f);
  addGrounded(EnvAssetId::CliffWallMass, -39.0f, -45.0f, 1.5f, {0, 42, 1}, {2.2f, 2.2f, 2.1f}, 5.8f, 17.0f);
  addGrounded(EnvAssetId::CliffWallMass, 39.5f, -46.0f, 1.5f, {0, -110, 0}, {2.3f, 2.3f, 2.1f}, 6.0f, 18.0f);
  addGrounded(EnvAssetId::CliffWallMass, -38.5f, -80.0f, 1.5f, {0, 15, -2}, {2.3f, 2.2f, 2.1f}, 5.8f, 17.5f);
  addGrounded(EnvAssetId::CliffWallMass, 40.0f, -82.0f, 1.5f, {0, 195, 1}, {2.3f, 2.3f, 2.1f}, 6.0f, 18.0f);
  addGrounded(EnvAssetId::CliffWallMass, -26.0f, 24.0f, 1.1f, {0, -45, 0}, {2.0f, 1.8f, 1.9f}, 5.0f, 14.0f);
  addGrounded(EnvAssetId::CliffWallMass, 27.0f, 22.0f, 1.1f, {0, 130, 0}, {2.0f, 1.8f, 1.9f}, 5.0f, 14.0f);

  // Grounded overhanging sandstone cliff columns flanking outer basin walls
  addGrounded(EnvAssetId::CliffOverhang, -35.5f, -28.0f, 1.5f, {0, 88, 0}, {2.0f, 2.2f, 1.9f}, 4.2f, 13.0f);
  addGrounded(EnvAssetId::CliffOverhang, 34.5f, -32.0f, 1.5f, {0, -94, 0}, {2.1f, 2.3f, 2.0f}, 4.4f, 14.0f);
  addGrounded(EnvAssetId::CliffOverhang, -36.5f, -64.0f, 1.5f, {0, 76, 0}, {2.1f, 2.3f, 2.0f}, 4.4f, 14.0f);
  addGrounded(EnvAssetId::CliffOverhang, 36.0f, -68.0f, 1.5f, {0, -104, 0}, {2.2f, 2.4f, 2.1f}, 4.5f, 14.5f);

  // --- 8. Towering Misty Northern Horizon Spires & Crystal Vista (z = -102 to -148) ---
  addGrounded(EnvAssetId::MesaButte, -24.0f, -104.0f, 0.70f, {0, -28, 0}, {1.45f, 1.60f, 1.40f}, 5.4f, 7.6f);
  addGrounded(EnvAssetId::MesaButte, 24.0f, -106.0f, 0.70f, {0, 42, 0}, {1.45f, 1.55f, 1.40f}, 5.4f, 7.4f);
  addGrounded(EnvAssetId::CrystalLandmarkSpire, 16.5f, -104.0f, 0.26f, {-2, -32, 2}, {1.20f, 1.28f, 1.20f}, 2.60f, 8.2f, 19.0f, 3.4f);
  addGrounded(EnvAssetId::CrystalOutcropLarge, -2.5f, -102.0f, 0.16f, {-2, 110, 3}, {1.12f, 1.18f, 1.12f}, 1.65f, 4.4f, 14.5f, 2.0f);

  addGrounded(EnvAssetId::LandmarkSpire, -32.0f, -114.0f, 1.8f, {1, 18, -2}, {1.55f, 1.90f, 1.55f}, 5.4f, 26.0f);
  addGrounded(EnvAssetId::LandmarkSpire, 30.0f, -116.0f, 1.8f, {-1, -42, 2}, {1.65f, 2.10f, 1.65f}, 5.6f, 29.0f);
  addGrounded(EnvAssetId::LandmarkSpire, -12.5f, -132.0f, 1.8f, {0, 92, 1}, {1.55f, 2.05f, 1.55f}, 5.2f, 28.0f);
  addGrounded(EnvAssetId::LandmarkSpire, 11.5f, -136.0f, 1.8f, {-1, 145, -1}, {1.75f, 2.35f, 1.75f}, 5.8f, 32.0f);
  addGrounded(EnvAssetId::LandmarkSpire, 26.0f, -142.0f, 1.8f, {1, -18, 1}, {1.45f, 1.85f, 1.45f}, 4.8f, 25.0f);
  addGrounded(EnvAssetId::LandmarkSpire, -27.5f, -138.0f, 1.8f, {-1, 64, 0}, {1.40f, 1.80f, 1.40f}, 4.6f, 24.0f);
}

void EnvironmentSystem::Unload() {
  if (!initialized_) return;
  for (AssetBucket &bucket : buckets_) {
    if (bucket.loaded) {
      bucket.material.shader.id = rlGetShaderIdDefault();
      UnloadMaterial(bucket.material);
      UnloadModel(bucket.model);
      bucket.loaded = false;
    }
    bucket.transforms.clear();
  }
  if (hasBoulderTex_) {
    UnloadTexture(boulderAlbedoRough_);
    UnloadTexture(boulderNormal_);
    hasBoulderTex_ = false;
  }
  if (hasCliffTex_) {
    UnloadTexture(cliffAlbedoRough_);
    UnloadTexture(cliffNormal_);
    hasCliffTex_ = false;
  }
  if (hasFloraTex_) {
    UnloadTexture(floraAlbedoRough_);
    UnloadTexture(floraNormal_);
    hasFloraTex_ = false;
  }
  if (hasCrystalTex_) {
    UnloadTexture(crystalAlbedoRough_);
    UnloadTexture(crystalNormal_);
    hasCrystalTex_ = false;
  }
  colliders_.clear();
  crystalLights_.clear();
  initialized_ = false;
}

void EnvironmentSystem::Draw(Shader propInstancedShader) const {
  if (!initialized_) return;

  for (const AssetBucket &bucket : buckets_) {
    if (!bucket.loaded || bucket.transforms.empty()) continue;

    const int modeVal = static_cast<int>(bucket.matType);
    if (propModeLoc_ != -1) {
      SetShaderValue(propInstancedShader, propModeLoc_, &modeVal,
                     SHADER_UNIFORM_INT);
    }

    bool useTex = false;
    Texture2D albedoTex = {};
    Texture2D normalTex = {};
    if (bucket.matType == PropMaterialType::Flora) {
      useTex = hasFloraTex_;
      albedoTex = floraAlbedoRough_;
      normalTex = floraNormal_;
    } else if (bucket.matType == PropMaterialType::Crystal) {
      useTex = hasCrystalTex_;
      albedoTex = crystalAlbedoRough_;
      normalTex = crystalNormal_;
    } else {
      useTex = bucket.useBoulderTexture ? hasBoulderTex_ : hasCliffTex_;
      albedoTex = bucket.useBoulderTexture ? boulderAlbedoRough_ : cliffAlbedoRough_;
      normalTex = bucket.useBoulderTexture ? boulderNormal_ : cliffNormal_;
    }

    const int texFlag = useTex ? 1 : 0;
    if (hasTexLoc_ != -1) {
      SetShaderValue(propInstancedShader, hasTexLoc_, &texFlag,
                     SHADER_UNIFORM_INT);
    }
    if (scaleLoc_ != -1) {
      SetShaderValue(propInstancedShader, scaleLoc_, &bucket.texScale,
                     SHADER_UNIFORM_FLOAT);
    }

    if (useTex) {
      const int slotA = 1;
      const int slotN = 2;
      rlActiveTextureSlot(slotA);
      rlEnableTexture(albedoTex.id);
      rlActiveTextureSlot(slotN);
      rlEnableTexture(normalTex.id);
      rlActiveTextureSlot(0);
      if (albedoLoc_ != -1) {
        SetShaderValue(propInstancedShader, albedoLoc_, &slotA,
                       SHADER_UNIFORM_INT);
      }
      if (normalLoc_ != -1) {
        SetShaderValue(propInstancedShader, normalLoc_, &slotN,
                       SHADER_UNIFORM_INT);
      }
    }

    for (int m = 0; m < bucket.model.meshCount; ++m) {
      DrawMeshInstanced(bucket.model.meshes[m], bucket.material,
                        bucket.transforms.data(),
                        static_cast<int>(bucket.transforms.size()));
    }
  }

  rlActiveTextureSlot(1);
  rlDisableTexture();
  rlActiveTextureSlot(2);
  rlDisableTexture();
  rlActiveTextureSlot(0);
}

void EnvironmentSystem::DrawDepth(Shader shadowInstancedShader) const {
  if (!initialized_) return;
  Material depthMat = LoadMaterialDefault();
  depthMat.shader = shadowInstancedShader;

  for (const AssetBucket &bucket : buckets_) {
    if (!bucket.loaded || bucket.transforms.empty()) continue;
    for (int m = 0; m < bucket.model.meshCount; ++m) {
      DrawMeshInstanced(bucket.model.meshes[m], depthMat,
                        bucket.transforms.data(),
                        static_cast<int>(bucket.transforms.size()));
    }
  }

  depthMat.shader.id = rlGetShaderIdDefault();
  UnloadMaterial(depthMat);
}

void EnvironmentSystem::ResolveCylinderCollision(Vector3 &pos, float radius,
                                                 float height) const {
  const float bottom = pos.y;
  const float top = pos.y + height;
  for (const EnvCollider &col : colliders_) {
    if (top < col.minY || bottom >= col.maxY - 0.15f) continue;
    const float dx = pos.x - col.center.x;
    const float dz = pos.z - col.center.z;
    const float minDist = col.radius + radius;
    const float distSq = dx * dx + dz * dz;
    if (distSq < minDist * minDist) {
      const float dist = std::sqrt(distSq);
      if (dist > 0.0001f) {
        const float push = (minDist - dist) / dist;
        pos.x += dx * push;
        pos.z += dz * push;
      } else {
        pos.z += minDist;
      }
    }
  }
}

void EnvironmentSystem::ResolvePlayerCollision(PlayerState &player,
                                               float playerRadius,
                                               float playerHalfHeight) const {
  const float playerBottom = player.position.y - playerHalfHeight;
  const float playerTop = player.position.y + playerHalfHeight;

  for (const EnvCollider &col : colliders_) {
    if (playerTop < col.minY) continue;

    // Allow standing/jumping onto low rocks if feet are near or above topY
    if (playerBottom >= col.maxY - 0.15f) {
      const float dx = player.position.x - col.center.x;
      const float dz = player.position.z - col.center.z;
      if (dx * dx + dz * dz < (col.radius + playerRadius * 0.6f) *
                                  (col.radius + playerRadius * 0.6f)) {
        if (player.velocity.y <= 0.0f &&
            playerBottom <= col.maxY + 0.12f) {
          player.position.y = col.maxY + playerHalfHeight;
          player.velocity.y = 0.0f;
          player.isGrounded = true;
        }
      }
      continue;
    }

    const float dx = player.position.x - col.center.x;
    const float dz = player.position.z - col.center.z;
    const float minDist = col.radius + playerRadius;
    const float distSq = dx * dx + dz * dz;

    if (distSq < minDist * minDist) {
      const float dist = std::sqrt(distSq);
      if (dist > 0.0001f) {
        const float push = (minDist - dist) / dist;
        player.position.x += dx * push;
        player.position.z += dz * push;
      } else {
        player.position.z += minDist;
      }
    }
  }
}

bool EnvironmentSystem::Raycast(Vector3 start, Vector3 end, float radius,
                                Vector3 &outHitPos,
                                Vector3 &outHitNormal) const {
  const Vector3 seg = Vector3Subtract(end, start);
  const float segLenSq = Vector3LengthSqr(seg);
  if (segLenSq < 1e-8f) return false;

  float bestT = 2.0f;
  Vector3 bestPos = {};
  Vector3 bestNormal = {0.0f, 1.0f, 0.0f};

  for (const EnvCollider &col : colliders_) {
    const float r = col.radius + radius;
    const float minY = col.minY - radius;
    const float maxY = col.maxY + radius;

    // Quick vertical slab clip
    float tEnter = 0.0f;
    float tExit = 1.0f;
    if (std::fabs(seg.y) < 1e-6f) {
      if (start.y < minY || start.y > maxY) continue;
    } else {
      float ty0 = (minY - start.y) / seg.y;
      float ty1 = (maxY - start.y) / seg.y;
      if (ty0 > ty1) std::swap(ty0, ty1);
      tEnter = std::max(tEnter, ty0);
      tExit = std::min(tExit, ty1);
      if (tEnter > tExit) continue;
    }

    // 2D XZ circle intersection against (col.center.x, col.center.z, r)
    const float ox = start.x - col.center.x;
    const float oz = start.z - col.center.z;
    const float a = seg.x * seg.x + seg.z * seg.z;
    if (a < 1e-8f) {
      if (ox * ox + oz * oz <= r * r && tEnter < bestT) {
        bestT = tEnter;
        bestPos = Vector3Add(start, Vector3Scale(seg, tEnter));
        bestNormal = (seg.y >= 0.0f) ? Vector3{0.0f, -1.0f, 0.0f} : Vector3{0.0f, 1.0f, 0.0f};
      }
      continue;
    }

    const float b = 2.0f * (ox * seg.x + oz * seg.z);
    const float c = ox * ox + oz * oz - r * r;
    const float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) continue;

    const float sqrtD = std::sqrt(disc);
    const float tc0 = (-b - sqrtD) / (2.0f * a);
    const float tc1 = (-b + sqrtD) / (2.0f * a);
    const float hitEnter = std::max(tEnter, tc0);
    const float hitExit = std::min(tExit, tc1);
    if (hitEnter > hitExit || hitEnter < 0.0f || hitEnter > 1.0f) continue;

    if (hitEnter < bestT) {
      bestT = hitEnter;
      bestPos = Vector3Add(start, Vector3Scale(seg, hitEnter));
      if (hitEnter == tEnter && tc0 < tEnter) {
        bestNormal = (seg.y >= 0.0f) ? Vector3{0.0f, -1.0f, 0.0f} : Vector3{0.0f, 1.0f, 0.0f};
      } else {
        Vector3 radial = {bestPos.x - col.center.x, 0.0f, bestPos.z - col.center.z};
        const float rLen = Vector3Length(radial);
        bestNormal = (rLen > 1e-4f) ? Vector3Scale(radial, 1.0f / rLen) : Vector3{0.0f, 1.0f, 0.0f};
      }
    }
  }

  if (bestT <= 1.0f) {
    outHitPos = bestPos;
    outHitNormal = bestNormal;
    return true;
  }
  return false;
}
