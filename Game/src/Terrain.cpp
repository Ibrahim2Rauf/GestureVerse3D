#include "Terrain.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "TextureUtils.hpp"
#include "raymath.h"
#include "rlgl.h"

namespace {

float SmoothStep01(float edge0, float edge1, float x) {
  const float t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

unsigned char ToByte(float v) {
  const int iv = static_cast<int>(std::round(Clamp(v, 0.0f, 1.0f) * 255.0f));
  return static_cast<unsigned char>(std::clamp(iv, 0, 255));
}

float GetValleyPathCenterX(float z) {
  return 4.5f * std::sin(z * 0.024f) + 1.6f * std::cos(z * 0.052f) - 1.6f;
}

float GetValleyFloorHalfWidth(float z) {
  // Wide explorable Xenora-7 valley basin (56-88m wide), opening toward the northern vista.
  const float plazaBoost =
      6.0f * SmoothStep01(-34.0f, -10.0f, z) * (1.0f - SmoothStep01(10.0f, 30.0f, z));
  const float midBasinBoost =
      8.0f * SmoothStep01(-24.0f, -44.0f, z) * (1.0f - SmoothStep01(-76.0f, -94.0f, z));
  const float northVistaOpen = 14.0f * SmoothStep01(-82.0f, -124.0f, z);
  return 28.0f + plazaBoost + midBasinBoost + northVistaOpen;
}

float RidgeFbm(float x, float z) {
  const float n1 = 1.0f - std::fabs(std::sin(x * 0.052f + z * 0.038f));
  const float n2 = 1.0f - std::fabs(std::cos(x * 0.115f - z * 0.088f));
  const float n3 = 0.5f + 0.5f * std::sin(x * 0.22f + z * 0.19f);
  return n1 * 0.55f + n2 * 0.30f + n3 * 0.15f;
}

Vector3 ComputeSmoothHeightNormal(float x, float z) {
  constexpr float eps = 0.45f;
  const float hL = GetValleyTerrainHeight(x - eps, z);
  const float hR = GetValleyTerrainHeight(x + eps, z);
  const float hD = GetValleyTerrainHeight(x, z - eps);
  const float hU = GetValleyTerrainHeight(x, z + eps);
  return Vector3Normalize({hL - hR, 2.0f * eps, hD - hU});
}

void ComputeValleySplatWeights(float x, float z, float y, Vector3 normal,
                               float &outSand, float &outSoil, float &outCliff,
                               float &outAo) {
  const float pathX = GetValleyPathCenterX(z);
  const float distMain = std::fabs(x - pathX);
  // Secondary western terrace & eastern crystal basin trails
  const float distWestTrail = std::fabs(x - (-22.0f + 3.0f * std::sin(z * 0.05f)));
  const float distEastTrail = std::fabs(x - (21.0f - 2.5f * std::cos(z * 0.045f)));
  const float trailDist = std::fmin(distMain, std::fmin(distWestTrail * 1.15f, distEastTrail * 1.15f));

  // Exposed bedrock patches emerge naturally on steeper slopes, terraces, and high ridges
  const float slope = 1.0f - Clamp(normal.y, 0.0f, 1.0f);
  const float rockBySlope = SmoothStep01(0.06f, 0.22f, slope);
  const float rockByHeight = SmoothStep01(3.0f, 8.0f, y);
  const float bedrockNoise = 0.5f + 0.5f * std::sin(x * 0.13f + z * 0.11f) * std::cos(x * 0.07f - z * 0.15f);
  const float flatBedrock = SmoothStep01(0.68f, 0.90f, bedrockNoise) * SmoothStep01(0.45f, 1.8f, y);
  outCliff = Clamp(std::fmax(std::fmax(rockBySlope, rockByHeight * 0.85f), flatBedrock * 0.72f), 0.0f, 1.0f);

  // Dusty sand occupies worn paths & low basin bowls; gravelly soil borders dunes & rock skirts
  const float pathMask = 1.0f - SmoothStep01(3.8f, 13.5f, trailDist);
  const float duneMask = SmoothStep01(0.28f, 0.68f, 0.5f + 0.5f * std::sin(x * 0.09f - z * 0.08f));
  const float lowFloorMask = 1.0f - SmoothStep01(1.4f, 5.2f, y);
  const float sandRaw = Clamp(pathMask * 0.82f + duneMask * 0.35f, 0.0f, 1.0f) * lowFloorMask * (1.0f - outCliff);
  const float soilRaw = (1.0f - sandRaw) * (1.0f - outCliff);

  const float sum = std::fmax(sandRaw + soilRaw + outCliff, 0.0001f);
  outSand = sandRaw / sum;
  outSoil = soilRaw / sum;
  outCliff = outCliff / sum;

  // Macro AO darkens depressions and steep rock bases
  const float baseDarkening = SmoothStep01(-0.8f, 5.0f, y);
  outAo = Clamp(0.70f + 0.30f * normal.y * (0.62f + 0.38f * baseDarkening),
                0.50f, 1.0f);
}

Mesh CreateForgottenValleyMesh(float width, float length, float zCenter,
                               int cellsX, int cellsZ) {
  const int vertsX = cellsX + 1;
  const int vertsZ = cellsZ + 1;
  const int vertexCount = vertsX * vertsZ;
  const int triangleCount = cellsX * cellsZ * 2;
  const int indexCount = triangleCount * 3;

  Mesh mesh = {};
  mesh.vertexCount = vertexCount;
  mesh.triangleCount = triangleCount;
  mesh.vertices = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.normals = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.tangents = static_cast<float *>(MemAlloc(vertexCount * 4 * sizeof(float)));
  mesh.colors =
      static_cast<unsigned char *>(MemAlloc(vertexCount * 4 * sizeof(unsigned char)));
  mesh.texcoords = static_cast<float *>(MemAlloc(vertexCount * 2 * sizeof(float)));
  mesh.indices =
      static_cast<unsigned short *>(MemAlloc(indexCount * sizeof(unsigned short)));

  const float startX = -width * 0.5f;
  const float startZ = zCenter - length * 0.5f;
  const float cellSizeX = width / static_cast<float>(cellsX);
  const float cellSizeZ = length / static_cast<float>(cellsZ);

  for (int iz = 0; iz < vertsZ; ++iz) {
    const float z = startZ + static_cast<float>(iz) * cellSizeZ;
    for (int ix = 0; ix < vertsX; ++ix) {
      const float x = startX + static_cast<float>(ix) * cellSizeX;
      const float y = GetValleyTerrainHeight(x, z);
      const Vector3 normal = ComputeSmoothHeightNormal(x, z);

      // Analytical tangent along +X for clean normal mapping
      const float hL = GetValleyTerrainHeight(x - 0.35f, z);
      const float hR = GetValleyTerrainHeight(x + 0.35f, z);
      const Vector3 tangent = Vector3Normalize({0.70f, hR - hL, 0.0f});

      float wSand = 0.0f, wSoil = 0.0f, wCliff = 0.0f, ao = 1.0f;
      ComputeValleySplatWeights(x, z, y, normal, wSand, wSoil, wCliff, ao);

      const int v = iz * vertsX + ix;
      mesh.vertices[v * 3 + 0] = x;
      mesh.vertices[v * 3 + 1] = y;
      mesh.vertices[v * 3 + 2] = z;

      mesh.normals[v * 3 + 0] = normal.x;
      mesh.normals[v * 3 + 1] = normal.y;
      mesh.normals[v * 3 + 2] = normal.z;

      mesh.tangents[v * 4 + 0] = tangent.x;
      mesh.tangents[v * 4 + 1] = tangent.y;
      mesh.tangents[v * 4 + 2] = tangent.z;
      mesh.tangents[v * 4 + 3] = 1.0f;

      mesh.colors[v * 4 + 0] = ToByte(wSand);
      mesh.colors[v * 4 + 1] = ToByte(wSoil);
      mesh.colors[v * 4 + 2] = ToByte(wCliff);
      mesh.colors[v * 4 + 3] = ToByte(ao);

      mesh.texcoords[v * 2 + 0] = x * 0.16f;
      mesh.texcoords[v * 2 + 1] = z * 0.16f;
    }
  }

  int idx = 0;
  for (int iz = 0; iz < cellsZ; ++iz) {
    for (int ix = 0; ix < cellsX; ++ix) {
      const unsigned short i00 = static_cast<unsigned short>(iz * vertsX + ix);
      const unsigned short i10 = static_cast<unsigned short>(i00 + 1);
      const unsigned short i01 = static_cast<unsigned short>((iz + 1) * vertsX + ix);
      const unsigned short i11 = static_cast<unsigned short>(i01 + 1);

      if ((ix + iz) % 2 == 0) {
        mesh.indices[idx++] = i00;
        mesh.indices[idx++] = i01;
        mesh.indices[idx++] = i11;

        mesh.indices[idx++] = i00;
        mesh.indices[idx++] = i11;
        mesh.indices[idx++] = i10;
      } else {
        mesh.indices[idx++] = i00;
        mesh.indices[idx++] = i01;
        mesh.indices[idx++] = i10;

        mesh.indices[idx++] = i10;
        mesh.indices[idx++] = i01;
        mesh.indices[idx++] = i11;
      }
    }
  }

  UploadMesh(&mesh, false);
  return mesh;
}

Mesh CreateDistantMountainsMesh() {
  // Smooth indexed multi-layer mountain ridge rings framing the valley horizon.
  struct RidgeLayer {
    float innerRadius;
    float outerRadius;
    float maxHeight;
    float freqA;
    float freqB;
    float phase;
  };

  const RidgeLayer layers[] = {
      {104.0f, 168.0f, 44.0f, 5.0f, 11.0f, 0.4f},
      {156.0f, 232.0f, 68.0f, 7.0f, 15.0f, 1.9f},
      {220.0f, 310.0f, 96.0f, 4.0f, 13.0f, 3.3f},
  };

  constexpr int kLayers = static_cast<int>(sizeof(layers) / sizeof(layers[0]));
  constexpr int kSegs = 144;
  constexpr int kProfilePts = 5;  // Base-inner -> slope -> ridge crest -> slope -> base-outer
  const int vertsPerLayer = (kSegs + 1) * kProfilePts;
  const int vertexCount = kLayers * vertsPerLayer;
  const int triangleCount = kLayers * kSegs * (kProfilePts - 1) * 2;
  const int indexCount = triangleCount * 3;

  Mesh mesh = {};
  mesh.vertexCount = vertexCount;
  mesh.triangleCount = triangleCount;
  mesh.vertices = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.normals = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.tangents = static_cast<float *>(MemAlloc(vertexCount * 4 * sizeof(float)));
  mesh.colors =
      static_cast<unsigned char *>(MemAlloc(vertexCount * 4 * sizeof(unsigned char)));
  mesh.texcoords = static_cast<float *>(MemAlloc(vertexCount * 2 * sizeof(float)));
  mesh.indices =
      static_cast<unsigned short *>(MemAlloc(indexCount * sizeof(unsigned short)));

  const float profileR[kProfilePts] = {0.0f, 0.28f, 0.50f, 0.72f, 1.0f};
  const float profileH[kProfilePts] = {0.0f, 0.48f, 1.00f, 0.52f, 0.0f};

  auto ridgeHeight = [&](const RidgeLayer &L, float angle) {
    // Craggy sharp peaks framing the misty twilight vista (-Z)
    const float r1 = 1.0f - std::fabs(std::sin(angle * L.freqA + L.phase));
    const float r2 = 1.0f - std::fabs(std::cos(angle * L.freqB - L.phase * 0.7f));
    const float r3 = 0.5f + 0.5f * std::sin(angle * (L.freqB + 6.0f) + L.phase * 1.4f);
    const float peakCurve = std::pow(r1 * 0.58f + r2 * 0.30f + r3 * 0.12f, 1.25f);
    float h = L.maxHeight * (0.22f + 0.78f * peakCurve);
    const float vistaGap = std::cos(angle + PI * 0.5f);  // +1 directly ahead (-Z)
    if (L.innerRadius < 150.0f && vistaGap > 0.62f) {
      const float dip = SmoothStep01(0.62f, 0.96f, vistaGap);
      h *= (1.0f - 0.65f * dip);
    }
    return h;
  };

  int vCursor = 0;
  int iCursor = 0;

  for (int li = 0; li < kLayers; ++li) {
    const RidgeLayer &L = layers[li];
    const int layerBaseVertex = vCursor;

    for (int s = 0; s <= kSegs; ++s) {
      const float uFrac = static_cast<float>(s) / static_cast<float>(kSegs);
      const float angle = uFrac * 2.0f * PI;
      const float dirX = std::cos(angle);
      const float dirZ = std::sin(angle);
      const float peakH = ridgeHeight(L, angle);
      const float peakHNext = ridgeHeight(L, angle + 0.03f);
      const float peakHPrev = ridgeHeight(L, angle - 0.03f);

      for (int p = 0; p < kProfilePts; ++p) {
        const float r = Lerp(L.innerRadius, L.outerRadius, profileR[p]);
        const float x = dirX * r;
        const float z = -55.0f + dirZ * r;
        const float y = -4.0f + peakH * profileH[p];

        // Smooth ridge normal from radial slope & angular slope
        float radialSlope = 0.0f;
        if (p == 1) radialSlope = 0.55f;
        else if (p == 2) radialSlope = 0.0f;
        else if (p == 3) radialSlope = -0.55f;
        const float angularSlope = (peakHNext - peakHPrev) * profileH[p] * 0.15f;
        const Vector3 tangentAng = {-dirZ, angularSlope, dirX};
        const Vector3 normal = Vector3Normalize({
            -dirX * radialSlope - dirZ * angularSlope,
            1.0f,
            -dirZ * radialSlope + dirX * angularSlope,
        });

        mesh.vertices[vCursor * 3 + 0] = x;
        mesh.vertices[vCursor * 3 + 1] = y;
        mesh.vertices[vCursor * 3 + 2] = z;

        mesh.normals[vCursor * 3 + 0] = normal.x;
        mesh.normals[vCursor * 3 + 1] = normal.y;
        mesh.normals[vCursor * 3 + 2] = normal.z;

        const Vector3 tNorm = Vector3Normalize(tangentAng);
        mesh.tangents[vCursor * 4 + 0] = tNorm.x;
        mesh.tangents[vCursor * 4 + 1] = tNorm.y;
        mesh.tangents[vCursor * 4 + 2] = tNorm.z;
        mesh.tangents[vCursor * 4 + 3] = 1.0f;

        // Cliff-dominated blend weights for distant ridges
        mesh.colors[vCursor * 4 + 0] = ToByte(0.05f);
        mesh.colors[vCursor * 4 + 1] = ToByte(0.20f);
        mesh.colors[vCursor * 4 + 2] = ToByte(0.75f);
        mesh.colors[vCursor * 4 + 3] = ToByte(0.78f + 0.22f * profileH[p]);

        mesh.texcoords[vCursor * 2 + 0] = uFrac * 24.0f;
        mesh.texcoords[vCursor * 2 + 1] = profileR[p] * 4.0f;
        ++vCursor;
      }
    }

    for (int s = 0; s < kSegs; ++s) {
      for (int p = 0; p < kProfilePts - 1; ++p) {
        const unsigned short a =
            static_cast<unsigned short>(layerBaseVertex + s * kProfilePts + p);
        const unsigned short b = static_cast<unsigned short>(a + 1);
        const unsigned short c =
            static_cast<unsigned short>(layerBaseVertex + (s + 1) * kProfilePts + p);
        const unsigned short d = static_cast<unsigned short>(c + 1);

        mesh.indices[iCursor++] = a;
        mesh.indices[iCursor++] = d;
        mesh.indices[iCursor++] = b;

        mesh.indices[iCursor++] = a;
        mesh.indices[iCursor++] = c;
        mesh.indices[iCursor++] = d;
      }
    }
  }

  UploadMesh(&mesh, false);
  return mesh;
}

}  // namespace

float GetValleyTerrainHeight(float x, float z) {
  const float pathX = GetValleyPathCenterX(z);
  const float distFromPath = std::fabs(x - pathX);
  const float halfFloor = GetValleyFloorHalfWidth(z);

  // Gentle landing pad right around spawn (0, 0) so initial stance is clean & steady
  const float spawnDist = std::sqrt(x * x + z * z);
  const float spawnMask = SmoothStep01(3.5f, 9.0f, spawnDist);

  // Uneven rolling alien terrain: low dunes, shallow dry-wash depressions, and natural geological ridges
  const float pathSmoothMask = SmoothStep01(2.2f, 12.0f, distFromPath);
  const float floorDunes =
      0.62f * std::sin(x * 0.11f + std::cos(z * 0.08f) * 1.2f) * std::cos(z * 0.095f) +
      0.34f * std::sin((x - z) * 0.21f) +
      0.16f * std::cos(x * 0.36f + z * 0.29f);
  // Shallow winding eroded gully along side of valley floor
  const float washX = pathX + 7.5f * std::cos(z * 0.042f);
  const float washDip = -0.45f * (1.0f - SmoothStep01(1.5f, 7.5f, std::fabs(x - washX))) *
                        SmoothStep01(-10.0f, -26.0f, z) * (1.0f - SmoothStep01(-88.0f, -108.0f, z));
  const float floorHeight = (floorDunes * (0.38f + 0.62f * pathSmoothMask) + washDip) * spawnMask;

  // Traversable elevated Western Rocky Terrace (x in [-36, -15], z in [-26, -74])
  const float westTerrace =
      SmoothStep01(-12.0f, -20.0f, x) * (1.0f - SmoothStep01(-34.0f, -42.0f, x)) *
      SmoothStep01(-20.0f, -34.0f, z) * (1.0f - SmoothStep01(-66.0f, -82.0f, z));
  // Eastern sunken Crystal Crater & outer bench (x in [16, 40], z in [-28, -82])
  const float eastDx = x - 25.0f;
  const float eastDz = z - (-52.0f);
  const float eastR = std::sqrt(eastDx * eastDx + eastDz * eastDz);
  const float eastBench =
      SmoothStep01(10.0f, 18.0f, eastR) * (1.0f - SmoothStep01(20.0f, 30.0f, eastR)) * 1.85f -
      0.75f * (1.0f - SmoothStep01(2.0f, 11.0f, eastR));
  const float terraceHeight = 2.15f * westTerrace + eastBench * SmoothStep01(10.0f, 16.0f, x);

  // Alternating outer canyon spurs framing the wider perimeter
  const float leftSpur =
      SmoothStep01(-30.0f, -48.0f, z) * (1.0f - SmoothStep01(-56.0f, -78.0f, z)) *
      (1.0f - SmoothStep01(-38.0f, -28.0f, x));
  const float rightSpur =
      SmoothStep01(-58.0f, -78.0f, z) * (1.0f - SmoothStep01(-86.0f, -110.0f, z)) *
      SmoothStep01(28.0f, 38.0f, x);
  const float spurHeight = 5.8f * leftSpur + 6.5f * rightSpur;

  // Towering flanking sandstone canyon walls & sculpted outer bluffs
  const float sideWall = SmoothStep01(halfFloor, halfFloor + 30.0f, distFromPath);
  const float northDrop = 1.0f - 0.35f * SmoothStep01(-96.0f, -140.0f, z);
  const float rightBoldness = (x > pathX) ? 1.12f : 1.02f;
  const float ridgeShape = 0.50f + 0.50f * RidgeFbm(x, z);
  const float rawCliff = sideWall * rightBoldness * northDrop * (17.5f + 12.5f * ridgeShape);
  const float ledgeRipple = 0.90f * std::sin(rawCliff * 1.05f) * sideWall;
  const float cliffHeight = rawCliff + ledgeRipple;

  // Gently enclose the rear boundary behind the starting camera (+Z)
  const float rearRise = SmoothStep01(20.0f, 48.0f, z) *
                         (11.0f + 3.2f * std::sin(x * 0.14f));

  return floorHeight + terraceHeight + spurHeight + cliffHeight + rearRise;
}

void TerrainSystem::LoadPbrTextures(const GraphicsSettings &settings) {
  const int filterMode = (settings.preset == GraphicsPreset::High)
                             ? TEXTURE_FILTER_ANISOTROPIC_4X
                             : TEXTURE_FILTER_TRILINEAR;

  sandAlbedoRough_ = LoadPackedAlbedoRoughness(
      "assets/textures/terrain/sand_albedo.png",
      "assets/textures/terrain/sand_roughness.png", filterMode);
  sandNormal_ =
      LoadPbrNormalTexture("assets/textures/terrain/sand_normal.png", filterMode);

  soilAlbedoRough_ = LoadPackedAlbedoRoughness(
      "assets/textures/terrain/soil_albedo.png",
      "assets/textures/terrain/soil_roughness.png", filterMode);
  soilNormal_ =
      LoadPbrNormalTexture("assets/textures/terrain/soil_normal.png", filterMode);

  cliffAlbedoRough_ = LoadPackedAlbedoRoughness(
      "assets/textures/terrain/cliff_albedo.png",
      "assets/textures/terrain/cliff_roughness.png", filterMode);
  cliffNormal_ =
      LoadPbrNormalTexture("assets/textures/terrain/cliff_normal.png", filterMode);

  hasPbrTextures_ =
      (sandAlbedoRough_.id > 0 && sandNormal_.id > 0 &&
       soilAlbedoRough_.id > 0 && soilNormal_.id > 0 &&
       cliffAlbedoRough_.id > 0 && cliffNormal_.id > 0);

  if (hasPbrTextures_) {
    TraceLog(LOG_INFO, "TERRAIN: Loaded bundled 1024x1024 PBR texture sets");
  } else {
    TraceLog(LOG_WARNING,
             "TERRAIN: Missing PBR terrain textures, using fallback shading");
    UnloadPbrTextures();
  }
}

void TerrainSystem::UnloadPbrTextures() {
  if (sandAlbedoRough_.id > 0) UnloadTexture(sandAlbedoRough_);
  if (sandNormal_.id > 0) UnloadTexture(sandNormal_);
  if (soilAlbedoRough_.id > 0) UnloadTexture(soilAlbedoRough_);
  if (soilNormal_.id > 0) UnloadTexture(soilNormal_);
  if (cliffAlbedoRough_.id > 0) UnloadTexture(cliffAlbedoRough_);
  if (cliffNormal_.id > 0) UnloadTexture(cliffNormal_);
  sandAlbedoRough_ = {};
  sandNormal_ = {};
  soilAlbedoRough_ = {};
  soilNormal_ = {};
  cliffAlbedoRough_ = {};
  cliffNormal_ = {};
  hasPbrTextures_ = false;
}

bool TerrainSystem::Init(Shader shader, const GraphicsSettings &settings) {
  terrainMesh_ = CreateForgottenValleyMesh(
      TerrainConfig::kValleyWidth, TerrainConfig::kValleyLength,
      TerrainConfig::kValleyZCenter, TerrainConfig::kValleyCellsX,
      TerrainConfig::kValleyCellsZ);
  mountainMesh_ = CreateDistantMountainsMesh();
  material_ = LoadMaterialDefault();
  LoadPbrTextures(settings);
  SetShader(shader);
  initialized_ = true;
  return true;
}

void TerrainSystem::SetShader(Shader shader) {
  material_.shader = shader;
  hasPbrLoc_ = GetShaderLocation(shader, "hasPbrTextures");
  const int flag = hasPbrTextures_ ? 1 : 0;
  if (hasPbrLoc_ != -1) {
    SetShaderValue(shader, hasPbrLoc_, &flag, SHADER_UNIFORM_INT);
  }
  const char *samplerNames[6] = {
      "sandAlbedoRoughMap", "sandNormalMap",
      "soilAlbedoRoughMap", "soilNormalMap",
      "cliffAlbedoRoughMap", "cliffNormalMap",
  };
  for (int i = 0; i < 6; ++i) {
    const int loc = GetShaderLocation(shader, samplerNames[i]);
    if (loc != -1) {
      const int slot = i + 1;
      SetShaderValue(shader, loc, &slot, SHADER_UNIFORM_INT);
    }
  }
}

void TerrainSystem::Draw() const {
  if (!initialized_) return;
  if (hasPbrTextures_) {
    const unsigned int ids[6] = {
        sandAlbedoRough_.id, sandNormal_.id,
        soilAlbedoRough_.id, soilNormal_.id,
        cliffAlbedoRough_.id, cliffNormal_.id,
    };
    for (int i = 0; i < 6; ++i) {
      rlActiveTextureSlot(i + 1);
      rlEnableTexture(ids[i]);
    }
    rlActiveTextureSlot(0);
  }

  DrawMesh(terrainMesh_, material_, MatrixIdentity());
  DrawMesh(mountainMesh_, material_, MatrixIdentity());

  if (hasPbrTextures_) {
    for (int i = 0; i < 6; ++i) {
      rlActiveTextureSlot(i + 1);
      rlDisableTexture();
    }
    rlActiveTextureSlot(0);
  }
}

void TerrainSystem::DrawGeometryOnly(Material depthMaterial) const {
  if (!initialized_) return;
  DrawMesh(terrainMesh_, depthMaterial, MatrixIdentity());
}

void TerrainSystem::Unload() {
  if (!initialized_) return;
  UnloadPbrTextures();
  UnloadMesh(mountainMesh_);
  UnloadMesh(terrainMesh_);
  material_.shader.id = rlGetShaderIdDefault();
  UnloadMaterial(material_);
  initialized_ = false;
}
