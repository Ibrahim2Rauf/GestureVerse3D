#include <cmath>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

namespace {

constexpr float kValleyWidth = 96.0f;
constexpr float kValleyLength = 140.0f;
constexpr float kValleyZCenter = -25.0f;
constexpr int kValleyCellsX = 48;
constexpr int kValleyCellsZ = 64;
constexpr float kPlayerMinX = -43.0f;
constexpr float kPlayerMaxX = 43.0f;
constexpr float kPlayerMinZ = -88.0f;
constexpr float kPlayerMaxZ = 38.0f;
constexpr Color kSkyColor = {196, 144, 114, 255};
constexpr float kPlayerMoveSpeed = 5.0f;
constexpr float kPlayerAcceleration = 25.0f;
constexpr float kPlayerDeceleration = 20.0f;
constexpr float kPlayerTurnSpeed = 10.0f;
constexpr float kPlayerGroundY = 1.0f;
constexpr float kPlayerJumpSpeed = 7.5f;
constexpr float kGravity = 20.0f;
constexpr float kCameraDefaultDistance = 8.0f;
constexpr float kCameraMinDistance = 3.5f;
constexpr float kCameraMaxDistance = 18.0f;
constexpr float kCameraZoomStep = 1.0f;
constexpr float kCameraZoomSmoothness = 12.0f;
constexpr float kCameraHeight = 2.0f;
constexpr float kCameraTargetHeightOffset = 0.6f;
constexpr float kCameraFollowSmoothness = 10.0f;
constexpr float kCameraAutoAlignSpeed = 2.5f;
constexpr float kCameraAutoAlignDelay = 0.8f;
constexpr float kCameraMouseSensitivity = 0.0035f;
constexpr float kCameraDefaultPitch = 0.12f;
constexpr float kCameraMinPitch = -1.05f;
constexpr float kCameraMaxPitch = 1.15f;

const char *kLightingVs = R"glsl(
#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;

out vec3 fragPosition;
out vec4 fragColor;
out vec3 fragNormal;

void main() {
    fragPosition = vec3(matModel * vec4(vertexPosition, 1.0));
    fragColor = vertexColor;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)glsl";

const char *kLightingFs = R"glsl(
#version 330

in vec3 fragPosition;
in vec4 fragColor;
in vec3 fragNormal;

uniform vec4 colDiffuse;
uniform vec3 viewPos;
uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 ambientColor;
uniform vec3 fogColor;

out vec4 finalColor;

void main() {
    vec3 normal = normalize(fragNormal);
    vec3 lDir = normalize(lightDir);
    vec3 toView = viewPos - fragPosition;
    float viewDist = length(toView);
    vec3 vDir = toView / max(viewDist, 0.0001);

    float diff = max(dot(normal, lDir), 0.0);
    vec3 halfDir = normalize(lDir + vDir);
    float spec = pow(max(dot(normal, halfDir), 0.0), 24.0) * 0.08;

    vec3 baseColor = fragColor.rgb * colDiffuse.rgb;
    vec3 litColor = baseColor * (ambientColor + lightColor * diff) + lightColor * spec;

    float fogFactor = clamp((viewDist - 32.0) / 128.0, 0.0, 0.86);
    litColor = mix(litColor, fogColor, fogFactor);

    finalColor = vec4(litColor, fragColor.a * colDiffuse.a);
}
)glsl";

float SmoothStep01(float edge0, float edge1, float x) {
  const float t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float GetValleyPathCenterX(float z) {
  return 4.5f * std::sin(z * 0.042f) + 1.8f * std::cos(z * 0.085f) - 1.8f;
}

float GetValleyFloorHalfWidth(float z) {
  // Broad central plaza around z in [-22, +10], tapering into the distant path.
  const float plazaBoost =
      6.0f * SmoothStep01(-34.0f, -14.0f, z) * (1.0f - SmoothStep01(6.0f, 22.0f, z));
  return 9.5f + plazaBoost;
}

float GetValleyTerrainHeight(float x, float z) {
  const float pathX = GetValleyPathCenterX(z);
  const float distFromPath = std::fabs(x - pathX);
  const float halfFloor = GetValleyFloorHalfWidth(z);

  // Smooth flat pad around spawn (0, 0) and obstacle (4, 0)
  const float dxSpawn = x - 2.0f;
  const float dzSpawn = z;
  const float spawnDist = std::sqrt(dxSpawn * dxSpawn + dzSpawn * dzSpawn);
  const float spawnMask = SmoothStep01(3.8f, 8.0f, spawnDist);

  // Subtle floor undulations outside the main pathway center
  const float pathSmoothMask = SmoothStep01(2.5f, halfFloor, distFromPath);
  const float floorWave =
      0.30f * std::sin(x * 0.19f) * std::cos(z * 0.17f) +
      0.16f * std::sin((x - z) * 0.31f) + 0.08f * std::cos(x * 0.43f);
  const float floorHeight = floorWave * spawnMask * (0.25f + 0.75f * pathSmoothMask);

  // Alternating mid-canyon spurs to create layered canyon silhouettes in the distance
  const float leftSpur =
      SmoothStep01(-24.0f, -38.0f, z) * (1.0f - SmoothStep01(-44.0f, -58.0f, z)) *
      (1.0f - SmoothStep01(pathX - 11.0f, pathX - 4.5f, x));
  const float rightSpur =
      SmoothStep01(-48.0f, -62.0f, z) * (1.0f - SmoothStep01(-68.0f, -84.0f, z)) *
      SmoothStep01(pathX + 4.5f, pathX + 11.0f, x);
  const float spurHeight = 5.5f * leftSpur + 6.5f * rightSpur;

  // Flanking rocky cliffs, terraced ridges, and asymmetric canyon walls
  const float sideWall = SmoothStep01(halfFloor, halfFloor + 21.0f, distFromPath);
  const float rightBoldness = (x > pathX) ? 1.20f : 0.96f;
  const float ridgeVariation =
      0.55f + 0.45f * (0.58f * std::sin(x * 0.14f + z * 0.09f) +
                       0.42f * std::cos(x * 0.24f - z * 0.16f));
  const float rawCliff = sideWall * rightBoldness * (13.0f + 8.5f * ridgeVariation);
  const float terraceStep = 3.4f;
  const float steppedCliff = std::floor(rawCliff / terraceStep) * terraceStep;
  const float cliffHeight = rawCliff * 0.70f + steppedCliff * 0.30f;

  // Gently close the rear boundary behind the starting view (+Z)
  const float rearRise = SmoothStep01(16.0f, 40.0f, z) *
                         (9.0f + 2.5f * std::sin(x * 0.18f));

  return floorHeight + spurHeight + cliffHeight + rearRise;
}

unsigned char ClampByte(int value) {
  if (value < 0) return 0;
  if (value > 255) return 255;
  return static_cast<unsigned char>(value);
}

Color GetValleyFacetColor(Vector3 center, Vector3 normal, int facetHash) {
  const float pathX = GetValleyPathCenterX(center.z);
  const float distFromPath = std::fabs(center.x - pathX);
  const float pathBlend = 1.0f - SmoothStep01(3.5f, 7.5f, distFromPath);

  Color base = {104, 72, 60, 255};  // Muted warm umber-brown valley floor
  if (normal.y < 0.76f) {
    base = {76, 36, 30, 255};  // Deep rust-maroon steep canyon cliff faces
  } else if (center.y >= 6.5f) {
    base = {102, 54, 46, 255};  // Weathered dark rust-red upper bluffs
  } else if (center.y >= 2.0f) {
    // Subtle muted dusty plum-mauve shelf accents on left ledges, terracotta on right
    base = (center.x < pathX && (facetHash & 3) == 0)
               ? Color{114, 80, 88, 255}
               : Color{112, 62, 50, 255};
  } else if (pathBlend > 0.30f) {
    base = {128, 98, 80, 255};  // Broad dusty sandy-taupe canyon pathway
  }

  const int jitter = (facetHash & 7) - 3;
  return Color{
      ClampByte(base.r + jitter * 2),
      ClampByte(base.g + jitter * 2),
      ClampByte(base.b + jitter * 2),
      255,
  };
}

Mesh CreateForgottenValleyMesh(float width, float length, float zCenter,
                               int cellsX, int cellsZ) {
  const int triangleCount = cellsX * cellsZ * 2;
  const int vertexCount = triangleCount * 3;

  Mesh mesh = {};
  mesh.vertexCount = vertexCount;
  mesh.triangleCount = triangleCount;
  mesh.vertices = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.normals = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.colors =
      static_cast<unsigned char *>(MemAlloc(vertexCount * 4 * sizeof(unsigned char)));
  mesh.texcoords = static_cast<float *>(MemAlloc(vertexCount * 2 * sizeof(float)));

  const float startX = -width * 0.5f;
  const float startZ = zCenter - length * 0.5f;
  const float cellSizeX = width / static_cast<float>(cellsX);
  const float cellSizeZ = length / static_cast<float>(cellsZ);
  int vIndex = 0;

  auto pushTriangle = [&](Vector3 a, Vector3 b, Vector3 c, int facetHash) {
    const Vector3 edge1 = Vector3Subtract(b, a);
    const Vector3 edge2 = Vector3Subtract(c, a);
    const Vector3 normal = Vector3Normalize(Vector3CrossProduct(edge1, edge2));
    const Vector3 center = {
        (a.x + b.x + c.x) / 3.0f,
        (a.y + b.y + c.y) / 3.0f,
        (a.z + b.z + c.z) / 3.0f,
    };
    const Color color = GetValleyFacetColor(center, normal, facetHash);

    const Vector3 verts[3] = {a, b, c};
    for (int i = 0; i < 3; ++i) {
      mesh.vertices[vIndex * 3 + 0] = verts[i].x;
      mesh.vertices[vIndex * 3 + 1] = verts[i].y;
      mesh.vertices[vIndex * 3 + 2] = verts[i].z;

      mesh.normals[vIndex * 3 + 0] = normal.x;
      mesh.normals[vIndex * 3 + 1] = normal.y;
      mesh.normals[vIndex * 3 + 2] = normal.z;

      mesh.colors[vIndex * 4 + 0] = color.r;
      mesh.colors[vIndex * 4 + 1] = color.g;
      mesh.colors[vIndex * 4 + 2] = color.b;
      mesh.colors[vIndex * 4 + 3] = color.a;

      mesh.texcoords[vIndex * 2 + 0] = 0.0f;
      mesh.texcoords[vIndex * 2 + 1] = 0.0f;
      ++vIndex;
    }
  };

  for (int iz = 0; iz < cellsZ; ++iz) {
    const float z0 = startZ + static_cast<float>(iz) * cellSizeZ;
    const float z1 = z0 + cellSizeZ;

    for (int ix = 0; ix < cellsX; ++ix) {
      const float x0 = startX + static_cast<float>(ix) * cellSizeX;
      const float x1 = x0 + cellSizeX;

      const Vector3 p00 = {x0, GetValleyTerrainHeight(x0, z0), z0};
      const Vector3 p10 = {x1, GetValleyTerrainHeight(x1, z0), z0};
      const Vector3 p01 = {x0, GetValleyTerrainHeight(x0, z1), z1};
      const Vector3 p11 = {x1, GetValleyTerrainHeight(x1, z1), z1};

      const int baseHash = ix * 73856093 ^ iz * 19349663;
      if ((ix + iz) % 2 == 0) {
        pushTriangle(p00, p01, p11, baseHash);
        pushTriangle(p00, p11, p10, baseHash + 3);
      } else {
        pushTriangle(p00, p01, p10, baseHash);
        pushTriangle(p10, p01, p11, baseHash + 3);
      }
    }
  }

  UploadMesh(&mesh, false);
  return mesh;
}

Mesh CreateDistantMountainsMesh() {
  struct PeakSpec {
    float x;
    float z;
    float radiusX;
    float radiusZ;
    float height;
    Color color;
  };

  // Ring of distant low-poly canyon silhouettes fading into warm amber mist.
  const PeakSpec peaks[] = {
      {-88.0f, -120.0f, 34.0f, 28.0f, 34.0f, {136, 94, 78, 255}},
      {-52.0f, -135.0f, 32.0f, 26.0f, 42.0f, {146, 104, 86, 255}},
      {-16.0f, -145.0f, 36.0f, 28.0f, 28.0f, {158, 116, 96, 255}},
      {22.0f, -140.0f, 34.0f, 28.0f, 40.0f, {144, 102, 84, 255}},
      {60.0f, -128.0f, 34.0f, 26.0f, 37.0f, {138, 96, 80, 255}},
      {94.0f, -112.0f, 32.0f, 28.0f, 32.0f, {128, 86, 72, 255}},
      {-102.0f, -72.0f, 28.0f, 32.0f, 28.0f, {124, 80, 68, 255}},
      {102.0f, -68.0f, 28.0f, 32.0f, 30.0f, {126, 82, 70, 255}},
      {-98.0f, -20.0f, 28.0f, 34.0f, 25.0f, {118, 76, 66, 255}},
      {98.0f, -18.0f, 28.0f, 34.0f, 26.0f, {120, 78, 68, 255}},
      {-84.0f, 38.0f, 32.0f, 28.0f, 24.0f, {116, 74, 64, 255}},
      {-28.0f, 74.0f, 38.0f, 26.0f, 26.0f, {128, 86, 74, 255}},
      {34.0f, 74.0f, 38.0f, 26.0f, 28.0f, {124, 82, 70, 255}},
      {86.0f, 36.0f, 32.0f, 28.0f, 24.0f, {116, 74, 64, 255}},
  };

  constexpr int kPeakCount = static_cast<int>(sizeof(peaks) / sizeof(peaks[0]));
  constexpr int kSidesPerPeak = 5;
  const int triangleCount = kPeakCount * kSidesPerPeak;
  const int vertexCount = triangleCount * 3;

  Mesh mesh = {};
  mesh.vertexCount = vertexCount;
  mesh.triangleCount = triangleCount;
  mesh.vertices = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.normals = static_cast<float *>(MemAlloc(vertexCount * 3 * sizeof(float)));
  mesh.colors =
      static_cast<unsigned char *>(MemAlloc(vertexCount * 4 * sizeof(unsigned char)));
  mesh.texcoords = static_cast<float *>(MemAlloc(vertexCount * 2 * sizeof(float)));

  int vIndex = 0;
  for (int p = 0; p < kPeakCount; ++p) {
    const PeakSpec &pk = peaks[p];
    const Vector3 apex = {pk.x + (p % 2 == 0 ? 3.5f : -3.5f), pk.height, pk.z};

    for (int s = 0; s < kSidesPerPeak; ++s) {
      const float a0 = (2.0f * PI * static_cast<float>(s)) / kSidesPerPeak;
      const float a1 =
          (2.0f * PI * static_cast<float>((s + 1) % kSidesPerPeak)) / kSidesPerPeak;

      const Vector3 b0 = {pk.x + std::cos(a0) * pk.radiusX, -2.0f,
                          pk.z + std::sin(a0) * pk.radiusZ};
      const Vector3 b1 = {pk.x + std::cos(a1) * pk.radiusX, -2.0f,
                          pk.z + std::sin(a1) * pk.radiusZ};

      // Wind CCW outward from peak center
      const Vector3 edge1 = Vector3Subtract(b1, apex);
      const Vector3 edge2 = Vector3Subtract(b0, apex);
      const Vector3 normal = Vector3Normalize(Vector3CrossProduct(edge1, edge2));

      const int shade = ((p * 5 + s) & 3) * 3 - 4;
      const Color col = {
          ClampByte(pk.color.r + shade),
          ClampByte(pk.color.g + shade),
          ClampByte(pk.color.b + shade),
          255,
      };

      const Vector3 verts[3] = {apex, b1, b0};
      for (int i = 0; i < 3; ++i) {
        mesh.vertices[vIndex * 3 + 0] = verts[i].x;
        mesh.vertices[vIndex * 3 + 1] = verts[i].y;
        mesh.vertices[vIndex * 3 + 2] = verts[i].z;

        mesh.normals[vIndex * 3 + 0] = normal.x;
        mesh.normals[vIndex * 3 + 1] = normal.y;
        mesh.normals[vIndex * 3 + 2] = normal.z;

        mesh.colors[vIndex * 4 + 0] = col.r;
        mesh.colors[vIndex * 4 + 1] = col.g;
        mesh.colors[vIndex * 4 + 2] = col.b;
        mesh.colors[vIndex * 4 + 3] = col.a;

        mesh.texcoords[vIndex * 2 + 0] = 0.0f;
        mesh.texcoords[vIndex * 2 + 1] = 0.0f;
        ++vIndex;
      }
    }
  }

  UploadMesh(&mesh, false);
  return mesh;
}

Shader CreateBasicLightingShader() {
  Shader shader = LoadShaderFromMemory(kLightingVs, kLightingFs);
  shader.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(shader, "viewPos");

  const Vector3 lightDir = Vector3Normalize({-0.45f, 0.78f, 0.45f});
  const float lightColor[3] = {1.00f, 0.86f, 0.72f};
  const float ambientColor[3] = {0.30f, 0.22f, 0.24f};
  const float fogColor[3] = {
      static_cast<float>(kSkyColor.r) / 255.0f,
      static_cast<float>(kSkyColor.g) / 255.0f,
      static_cast<float>(kSkyColor.b) / 255.0f,
  };

  SetShaderValue(shader, GetShaderLocation(shader, "lightDir"), &lightDir,
                 SHADER_UNIFORM_VEC3);
  SetShaderValue(shader, GetShaderLocation(shader, "lightColor"), lightColor,
                 SHADER_UNIFORM_VEC3);
  SetShaderValue(shader, GetShaderLocation(shader, "ambientColor"), ambientColor,
                 SHADER_UNIFORM_VEC3);
  SetShaderValue(shader, GetShaderLocation(shader, "fogColor"), fogColor,
                 SHADER_UNIFORM_VEC3);

  return shader;
}

struct PlayerState {
  Vector3 position;
  Vector3 velocity;
  float yaw;
  float targetYaw;
  bool isGrounded;
};

float WrapAnglePi(float angle) {
  while (angle > PI) angle -= 2.0f * PI;
  while (angle < -PI) angle += 2.0f * PI;
  return angle;
}

void UpdatePlayerMovement(PlayerState &player, float cameraYaw, float dt) {
  float forwardInput = 0.0f;
  float rightInput = 0.0f;
  if (IsKeyDown(KEY_W)) forwardInput += 1.0f;
  if (IsKeyDown(KEY_S)) forwardInput -= 1.0f;
  if (IsKeyDown(KEY_D)) rightInput += 1.0f;
  if (IsKeyDown(KEY_A)) rightInput -= 1.0f;

  // Map WASD to horizontal forward/right axes relative to camera orientation
  const Vector3 forward = {std::sin(cameraYaw), 0.0f, std::cos(cameraYaw)};
  const Vector3 right = {-std::cos(cameraYaw), 0.0f, std::sin(cameraYaw)};

  Vector3 inputDir = {
      forward.x * forwardInput + right.x * rightInput,
      0.0f,
      forward.z * forwardInput + right.z * rightInput,
  };

  Vector3 targetVelocity = {0.0f, 0.0f, 0.0f};
  const float inputLenSq = inputDir.x * inputDir.x + inputDir.z * inputDir.z;
  const bool hasInput = inputLenSq > 0.0f;

  if (hasInput) {
    const float invLen = 1.0f / std::sqrt(inputLenSq);
    inputDir.x *= invLen;
    inputDir.z *= invLen;
    targetVelocity.x = inputDir.x * kPlayerMoveSpeed;
    targetVelocity.z = inputDir.z * kPlayerMoveSpeed;
    player.targetYaw = std::atan2(inputDir.x, inputDir.z);
  }

  // Smooth acceleration and deceleration on the XZ plane
  const float accelRate =
      hasInput ? kPlayerAcceleration : kPlayerDeceleration;
  const float dvx = targetVelocity.x - player.velocity.x;
  const float dvz = targetVelocity.z - player.velocity.z;
  const float dvLenSq = dvx * dvx + dvz * dvz;
  const float maxDelta = accelRate * dt;

  if (dvLenSq <= maxDelta * maxDelta) {
    player.velocity.x = targetVelocity.x;
    player.velocity.z = targetVelocity.z;
  } else {
    const float dvInvLen = 1.0f / std::sqrt(dvLenSq);
    player.velocity.x += dvx * dvInvLen * maxDelta;
    player.velocity.z += dvz * dvInvLen * maxDelta;
  }

  player.position.x =
      Clamp(player.position.x + player.velocity.x * dt, kPlayerMinX, kPlayerMaxX);
  player.position.z =
      Clamp(player.position.z + player.velocity.z * dt, kPlayerMinZ, kPlayerMaxZ);

  // Jump on initial Space press only when grounded
  if (player.isGrounded && IsKeyPressed(KEY_SPACE)) {
    player.velocity.y = kPlayerJumpSpeed;
    player.isGrounded = false;
  }

  // Apply gravity and resolve terrain ground landing
  const bool wasGrounded = player.isGrounded;
  player.velocity.y -= kGravity * dt;
  player.position.y += player.velocity.y * dt;

  const float groundY =
      GetValleyTerrainHeight(player.position.x, player.position.z) +
      kPlayerGroundY;
  const float slopeSnap = (wasGrounded && player.velocity.y <= 0.0f) ? 0.12f : 0.0f;
  if (player.position.y <= groundY + slopeSnap) {
    player.position.y = groundY;
    player.velocity.y = 0.0f;
    player.isGrounded = true;
  } else {
    player.isGrounded = false;
  }

  // Smooth rotation toward movement direction
  const float angleDiff = WrapAnglePi(player.targetYaw - player.yaw);
  if (std::fabs(angleDiff) < 0.001f) {
    player.yaw = player.targetYaw;
  } else {
    const float turnFactor = 1.0f - std::exp(-kPlayerTurnSpeed * dt);
    player.yaw = WrapAnglePi(player.yaw + angleDiff * turnFactor);
  }
}

struct ThirdPersonCameraState {
  Vector3 followPos;
  float yaw;
  float pitch;
  float distance;
  float targetDistance;
  float autoAlignCooldown;
};

void UpdateThirdPersonCamera(ThirdPersonCameraState &camState, Camera3D &camera,
                             const PlayerState &player, float dt) {
  const float wheelMove = GetMouseWheelMove();
  if (wheelMove != 0.0f) {
    camState.targetDistance =
        Clamp(camState.targetDistance - wheelMove * kCameraZoomStep,
              kCameraMinDistance, kCameraMaxDistance);
  }
  const float zoomFactor = 1.0f - std::exp(-kCameraZoomSmoothness * dt);
  camState.distance += (camState.targetDistance - camState.distance) * zoomFactor;

  const Vector2 mouseDelta = GetMouseDelta();
  const bool mouseMoved =
      (std::fabs(mouseDelta.x) > 0.0f) || (std::fabs(mouseDelta.y) > 0.0f);

  if (mouseMoved) {
    camState.yaw =
        WrapAnglePi(camState.yaw - mouseDelta.x * kCameraMouseSensitivity);
    camState.pitch = Clamp(camState.pitch + mouseDelta.y * kCameraMouseSensitivity,
                           kCameraMinPitch, kCameraMaxPitch);
    camState.autoAlignCooldown = kCameraAutoAlignDelay;
  } else {
    camState.autoAlignCooldown = std::fmax(0.0f, camState.autoAlignCooldown - dt);
    const float speedSq = player.velocity.x * player.velocity.x +
                          player.velocity.z * player.velocity.z;
    if (camState.autoAlignCooldown <= 0.0f && speedSq > 0.05f) {
      const float targetYawDiff =
          std::fabs(WrapAnglePi(player.targetYaw - camState.yaw));
      if (targetYawDiff < PI * 0.45f) {
        const float yawDiff = WrapAnglePi(player.yaw - camState.yaw);
        const float alignFactor = 1.0f - std::exp(-kCameraAutoAlignSpeed * dt);
        camState.yaw = WrapAnglePi(camState.yaw + yawDiff * alignFactor);
      }
    }
  }

  const Vector3 targetFollowPos = {
      player.position.x,
      player.position.y + kCameraTargetHeightOffset,
      player.position.z,
  };
  const float followFactor = 1.0f - std::exp(-kCameraFollowSmoothness * dt);
  camState.followPos =
      Vector3Lerp(camState.followPos, targetFollowPos, followFactor);

  const float horizontalDist = camState.distance * std::cos(camState.pitch);
  const float heightBias =
      kCameraHeight * SmoothStep01(-0.35f, 0.15f, camState.pitch);
  const float verticalOffset =
      heightBias + camState.distance * std::sin(camState.pitch);

  Vector3 desiredPos = {
      camState.followPos.x - std::sin(camState.yaw) * horizontalDist,
      camState.followPos.y + verticalOffset,
      camState.followPos.z - std::cos(camState.yaw) * horizontalDist,
  };

  // Prevent camera from clipping under terrain while still letting player look up at the sky
  const float minCamY =
      GetValleyTerrainHeight(desiredPos.x, desiredPos.z) + 0.45f;
  const float terrainLift = std::fmax(0.0f, minCamY - desiredPos.y);
  desiredPos.y += terrainLift;

  camera.target = {
      camState.followPos.x,
      camState.followPos.y + terrainLift,
      camState.followPos.z,
  };
  camera.position = desiredPos;
}

}  // namespace

int main() {
  // Create game window
  const int screenWidth = 1000;
  const int screenHeight = 650;

  InitWindow(screenWidth, screenHeight, "GestureVerse 3D - The Lost Planet");

  SetTargetFPS(60);

  // Temporary player state (facing forward toward -Z)
  PlayerState player = {
      {0.0f, kPlayerGroundY, 0.0f},
      {0.0f, 0.0f, 0.0f},
      PI,
      PI,
      true,
  };

  // Dedicated third-person follow camera
  ThirdPersonCameraState camState = {
      {player.position.x, player.position.y + kCameraTargetHeightOffset,
       player.position.z},
      player.yaw,
      kCameraDefaultPitch,
      kCameraDefaultDistance,
      kCameraDefaultDistance,
      0.0f,
  };

  Camera3D camera = {0};
  camera.up = {0.0f, 1.0f, 0.0f};
  camera.fovy = 45.0f;
  camera.projection = CAMERA_PERSPECTIVE;
  UpdateThirdPersonCamera(camState, camera, player, 0.0f);

  DisableCursor();

  // Lightweight Forgotten Valley terrain, distant silhouettes, and lighting
  Shader lightingShader = CreateBasicLightingShader();
  Mesh terrainMesh = CreateForgottenValleyMesh(
      kValleyWidth, kValleyLength, kValleyZCenter, kValleyCellsX, kValleyCellsZ);
  Mesh mountainMesh = CreateDistantMountainsMesh();
  Material terrainMaterial = LoadMaterialDefault();
  terrainMaterial.shader = lightingShader;

  // Obstacle position
  Vector3 obstaclePosition = {4.0f, 1.0f, 0.0f};

  // Main game loop
  while (!WindowShouldClose()) {
    // Update
    const float dt = GetFrameTime();
    UpdatePlayerMovement(player, camState.yaw, dt);
    UpdateThirdPersonCamera(camState, camera, player, dt);
    SetShaderValue(lightingShader, lightingShader.locs[SHADER_LOC_VECTOR_VIEW],
                   &camera.position, SHADER_UNIFORM_VEC3);

    BeginDrawing();

    ClearBackground(kSkyColor);

    // Draw 3D world
    BeginMode3D(camera);

    // Forgotten Valley terrain and distant mountain silhouettes (2 draw calls)
    DrawMesh(terrainMesh, terrainMaterial, MatrixIdentity());
    DrawMesh(mountainMesh, terrainMaterial, MatrixIdentity());

    // Lit 3D placeholder objects
    BeginShaderMode(lightingShader);
    rlPushMatrix();
    rlTranslatef(player.position.x, player.position.y, player.position.z);
    rlRotatef(player.yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
    DrawCube({0.0f, 0.0f, 0.0f}, 1.0f, 2.0f, 1.0f, BLUE);
    rlPopMatrix();

    DrawCube(obstaclePosition, 2.0f, 2.0f, 2.0f, RED);
    EndShaderMode();

    // Unlit crisp outlines
    rlPushMatrix();
    rlTranslatef(player.position.x, player.position.y, player.position.z);
    rlRotatef(player.yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
    DrawCubeWires({0.0f, 0.0f, 0.0f}, 1.0f, 2.0f, 1.0f, DARKBLUE);
    rlPopMatrix();

    DrawCubeWires(obstaclePosition, 2.0f, 2.0f, 2.0f, BLACK);

    EndMode3D();

    // HUD
    DrawText("GESTUREVERSE 3D", 20, 20, 30, DARKBLUE);
    DrawText("XENORA-7 | ZONE 1: FORGOTTEN VALLEY", 20, 60, 18, DARKGRAY);
    DrawText("3D Prototype | Commander Apex", 20, 100, 18, BLACK);
    DrawText(TextFormat("Debug | Grounded: %s | VelY: %.2f",
                        player.isGrounded ? "YES" : "NO", player.velocity.y),
             20, 140, 18, DARKBLUE);
    DrawText("WASD: Move | Space: Jump | Mouse: Rotate | Scroll: Zoom", 20, 570,
             18, RAYWHITE);

    EndDrawing();
  }

  UnloadMesh(mountainMesh);
  UnloadMesh(terrainMesh);
  UnloadMaterial(terrainMaterial);
  CloseWindow();

  return 0;
}
