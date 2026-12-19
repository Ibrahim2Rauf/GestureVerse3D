#include "Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "raymath.h"
#include "rlgl.h"

namespace {

constexpr Color kSkyColor = {78, 72, 108, 255};
constexpr int kShadowTextureSlot = 7;
constexpr float kShadowOrthoExtent = 68.0f;

const char *kFallbackShadowDepthVs = R"glsl(
#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
void main() {
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)glsl";

const char *kFallbackShadowDepthFs = R"glsl(
#version 330
out vec4 finalColor;
void main() {
    finalColor = vec4(1.0);
}
)glsl";

const char *kFallbackPostProcessVs = R"glsl(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 fragTexCoord;
out vec4 fragColor;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)glsl";

const char *kFallbackPostProcessFs = R"glsl(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;
void main() {
    vec3 color = texture(texture0, fragTexCoord).rgb;
    vec2 centered = fragTexCoord - vec2(0.5);
    color *= clamp(1.0 - dot(centered, centered) * 0.25, 0.82, 1.0);
    finalColor = vec4(color, 1.0) * colDiffuse * fragColor;
}
)glsl";

RenderTexture2D LoadShadowmapRenderTexture(int width, int height) {
  RenderTexture2D target = {0};
  target.id = rlLoadFramebuffer();
  if (target.id == 0) return target;

  rlEnableFramebuffer(target.id);

  // Attach color buffer alongside depth texture so FBO is complete across all GL 3.3 drivers.
  target.texture.id =
      rlLoadTexture(nullptr, width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
  target.texture.width = width;
  target.texture.height = height;
  target.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
  target.texture.mipmaps = 1;
  rlFramebufferAttach(target.id, target.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0,
                      RL_ATTACHMENT_TEXTURE2D, 0);

  target.depth.id = rlLoadTextureDepth(width, height, false);
  target.depth.width = width;
  target.depth.height = height;
  target.depth.format = 19;
  target.depth.mipmaps = 1;
  rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH,
                      RL_ATTACHMENT_TEXTURE2D, 0);

  rlTextureParameters(target.depth.id, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
  rlTextureParameters(target.depth.id, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);

  if (rlFramebufferComplete(target.id)) {
    TraceLog(LOG_INFO, "FBO: [ID %i] Shadowmap framebuffer (%dx%d) complete",
             target.id, width, height);
  } else {
    TraceLog(LOG_WARNING, "FBO: [ID %i] Shadowmap framebuffer incomplete",
             target.id);
    UnloadRenderTexture(target);
    target = {0};
  }

  rlDisableFramebuffer();
  return target;
}

const char *kFallbackSkyboxVs = R"glsl(
#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 fragDir;
void main() {
    fragDir = vertexPosition;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)glsl";

const char *kFallbackSkyboxFs = R"glsl(
#version 330
in vec3 fragDir;
uniform vec3 horizonColor;
out vec4 finalColor;
void main() {
    float up = clamp(normalize(fragDir).y, 0.0, 1.0);
    vec3 sky = mix(horizonColor, vec3(0.24, 0.28, 0.42), smoothstep(0.0, 0.75, up));
    finalColor = vec4(sky, 1.0);
}
)glsl";

const char *kFallbackLightingVs = R"glsl(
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

const char *kFallbackLightingFs = R"glsl(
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

Shader LoadShaderWithFallback(const char *vsRelPath, const char *fsRelPath,
                              const char *fallbackVs, const char *fallbackFs) {
  namespace fs = std::filesystem;
  const std::string vsPath = ResolveProjectPath(vsRelPath);
  const std::string fsPath = ResolveProjectPath(fsRelPath);

  if (fs::exists(vsPath) && fs::exists(fsPath)) {
    Shader shader = LoadShader(vsPath.c_str(), fsPath.c_str());
    if (IsShaderValid(shader) && shader.id != rlGetShaderIdDefault()) {
      TraceLog(LOG_INFO, "RENDERER: Loaded external shader (%s, %s)",
               vsPath.c_str(), fsPath.c_str());
      return shader;
    }
    if (shader.id != rlGetShaderIdDefault()) {
      UnloadShader(shader);
    }
    TraceLog(LOG_WARNING,
             "RENDERER: External shader compile failed (%s, %s), using fallback",
             vsPath.c_str(), fsPath.c_str());
  } else {
    TraceLog(LOG_WARNING,
             "RENDERER: External shader missing (%s, %s), using fallback",
             vsPath.c_str(), fsPath.c_str());
  }

  return LoadShaderFromMemory(fallbackVs, fallbackFs);
}

}  // namespace

bool Renderer::Init(const GraphicsSettings &settings) {
  settings_ = settings;

  sceneShader_ = LoadShaderWithFallback("assets/shaders/scene.vs",
                                        "assets/shaders/scene.fs",
                                        kFallbackLightingVs,
                                        kFallbackLightingFs);
  ownsSceneShader_ =
      IsShaderValid(sceneShader_) && sceneShader_.id != rlGetShaderIdDefault();
  sceneShader_.locs[SHADER_LOC_VECTOR_VIEW] =
      GetShaderLocation(sceneShader_, "viewPos");
  sceneShader_.locs[SHADER_LOC_MAP_ALBEDO] =
      GetShaderLocation(sceneShader_, "texture0");
  sceneShader_.locs[SHADER_LOC_MAP_NORMAL] =
      GetShaderLocation(sceneShader_, "normalMap");
  sceneUseNormalMapLoc_ = GetShaderLocation(sceneShader_, "useNormalMap");

  lightDir_ = Vector3Normalize({0.64f, 0.36f, -0.68f});
  const float lightColor[3] = {1.02f, 0.74f, 0.50f};
  const float ambientColor[3] = {0.22f, 0.22f, 0.36f};
  const float fogColor[3] = {
      static_cast<float>(kSkyColor.r) / 255.0f,
      static_cast<float>(kSkyColor.g) / 255.0f,
      static_cast<float>(kSkyColor.b) / 255.0f,
  };

  auto configureLitShader = [&](Shader &shader, int shadowRes,
                                int shadowsEnabled) {
    shader.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(shader, "viewPos");
    SetShaderValue(shader, GetShaderLocation(shader, "lightDir"), &lightDir_,
                   SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "lightColor"), lightColor,
                   SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "ambientColor"),
                   ambientColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "fogColor"), fogColor,
                   SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "shadowMapResolution"),
                   &shadowRes, SHADER_UNIFORM_INT);
    SetShaderValue(shader, GetShaderLocation(shader, "shadowsEnabled"),
                   &shadowsEnabled, SHADER_UNIFORM_INT);
    if (const int slotLoc = GetShaderLocation(shader, "shadowMap");
        slotLoc != -1) {
      const int shadowSlot = kShadowTextureSlot;
      SetShaderValue(shader, slotLoc, &shadowSlot, SHADER_UNIFORM_INT);
    }
  };

  auto cacheLocs = [](Shader shader) {
    LitShaderLocs locs;
    locs.viewPos = shader.locs[SHADER_LOC_VECTOR_VIEW];
    locs.lightVp = GetShaderLocation(shader, "lightVP");
    locs.shadowMap = GetShaderLocation(shader, "shadowMap");
    locs.shadowRes = GetShaderLocation(shader, "shadowMapResolution");
    locs.shadowsEnabled = GetShaderLocation(shader, "shadowsEnabled");
    return locs;
  };

  // Skybox dome / alien horizon
  skyboxShader_ = LoadShaderWithFallback("assets/shaders/skybox.vs",
                                         "assets/shaders/skybox.fs",
                                         kFallbackSkyboxVs, kFallbackSkyboxFs);
  SetShaderValue(skyboxShader_, GetShaderLocation(skyboxShader_, "sunDir"),
                 &lightDir_, SHADER_UNIFORM_VEC3);
  SetShaderValue(skyboxShader_, GetShaderLocation(skyboxShader_, "horizonColor"),
                 fogColor, SHADER_UNIFORM_VEC3);

  skyboxMesh_ = GenMeshCube(1.0f, 1.0f, 1.0f);
  skyboxMaterial_ = LoadMaterialDefault();
  skyboxMaterial_.shader = skyboxShader_;
  ownsSkybox_ = true;

  // Directional shadow map pass
  if (settings_.enableShadows) {
    shadowDepthShader_ = LoadShaderWithFallback(
        "assets/shaders/shadow_depth.vs", "assets/shaders/shadow_depth.fs",
        kFallbackShadowDepthVs, kFallbackShadowDepthFs);
    shadowInstancedShader_ = LoadShaderWithFallback(
        "assets/shaders/shadow_depth_instanced.vs",
        "assets/shaders/shadow_depth.fs", kFallbackShadowDepthVs,
        kFallbackShadowDepthFs);
    shadowInstancedShader_.locs[SHADER_LOC_VERTEX_INSTANCETRANSFORM] =
        GetShaderLocationAttrib(shadowInstancedShader_, "instanceTransform");
    shadowDepthMaterial_ = LoadMaterialDefault();
    shadowDepthMaterial_.shader = shadowDepthShader_;
    shadowMap_ = LoadShadowmapRenderTexture(settings_.shadowMapSize,
                                            settings_.shadowMapSize);
    ownsShadowMap_ = (shadowMap_.id > 0);
  }

  const int shadowRes = ownsShadowMap_ ? settings_.shadowMapSize : 0;
  const int shadowsEnabled = ownsShadowMap_ ? 1 : 0;

  configureLitShader(sceneShader_, shadowRes, shadowsEnabled);
  sceneLocs_ = cacheLocs(sceneShader_);
  sceneCrystalLightsLoc_ = GetShaderLocation(sceneShader_, "crystalLights");
  sceneCrystalCountLoc_ = GetShaderLocation(sceneShader_, "crystalLightCount");

  terrainShader_ = LoadShaderWithFallback(
      "assets/shaders/terrain.vs", "assets/shaders/terrain.fs",
      kFallbackLightingVs, kFallbackLightingFs);
  ownsTerrainShader_ =
      IsShaderValid(terrainShader_) && terrainShader_.id != rlGetShaderIdDefault();
  configureLitShader(terrainShader_, shadowRes, shadowsEnabled);
  terrainLocs_ = cacheLocs(terrainShader_);
  terrainCrystalLightsLoc_ = GetShaderLocation(terrainShader_, "crystalLights");
  terrainCrystalCountLoc_ = GetShaderLocation(terrainShader_, "crystalLightCount");

  propInstancedShader_ = LoadShaderWithFallback(
      "assets/shaders/prop_instanced.vs", "assets/shaders/prop_instanced.fs",
      kFallbackLightingVs, kFallbackLightingFs);
  propInstancedShader_.locs[SHADER_LOC_VERTEX_INSTANCETRANSFORM] =
      GetShaderLocationAttrib(propInstancedShader_, "instanceTransform");
  ownsPropShaders_ = IsShaderValid(propInstancedShader_) &&
                     propInstancedShader_.id != rlGetShaderIdDefault();
  configureLitShader(propInstancedShader_, shadowRes, shadowsEnabled);
  propLocs_ = cacheLocs(propInstancedShader_);
  propCrystalLightsLoc_ = GetShaderLocation(propInstancedShader_, "crystalLights");
  propCrystalCountLoc_ = GetShaderLocation(propInstancedShader_, "crystalLightCount");
  propTimeLoc_ = GetShaderLocation(propInstancedShader_, "uTime");

  // Post-processing offscreen target and shader
  if (settings_.enablePostProcess) {
    sceneTarget_ = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());
    if (sceneTarget_.id > 0) {
      postProcessShader_ = LoadShaderWithFallback(
          "assets/shaders/postprocess.vs", "assets/shaders/postprocess.fs",
          kFallbackPostProcessVs, kFallbackPostProcessFs);
      const float resolution[2] = {static_cast<float>(GetScreenWidth()),
                                   static_cast<float>(GetScreenHeight())};
      const int bloomFlag = settings_.enableBloom ? 1 : 0;
      SetShaderValue(postProcessShader_,
                     GetShaderLocation(postProcessShader_, "resolution"),
                     resolution, SHADER_UNIFORM_VEC2);
      SetShaderValue(postProcessShader_,
                     GetShaderLocation(postProcessShader_, "bloomEnabled"),
                     &bloomFlag, SHADER_UNIFORM_INT);
      ownsPostProcess_ = IsShaderValid(postProcessShader_);
      if (!ownsPostProcess_) {
        UnloadRenderTexture(sceneTarget_);
      }
    }
  }

  return ownsSceneShader_;
}

void Renderer::Unload() {
  if (ownsPostProcess_) {
    UnloadRenderTexture(sceneTarget_);
    if (postProcessShader_.id > 0 &&
        postProcessShader_.id != rlGetShaderIdDefault()) {
      UnloadShader(postProcessShader_);
    }
    ownsPostProcess_ = false;
  }
  if (ownsShadowMap_) {
    UnloadRenderTexture(shadowMap_);
    ownsShadowMap_ = false;
  }
  if (shadowDepthMaterial_.maps != nullptr) {
    shadowDepthMaterial_.shader = shadowDepthShader_;
    UnloadMaterial(shadowDepthMaterial_);
  } else if (shadowDepthShader_.id > 0 &&
             shadowDepthShader_.id != rlGetShaderIdDefault()) {
    UnloadShader(shadowDepthShader_);
  }
  if (ownsSkybox_) {
    UnloadMesh(skyboxMesh_);
    if (skyboxShader_.id != rlGetShaderIdDefault()) {
      skyboxMaterial_.shader = skyboxShader_;
    }
    UnloadMaterial(skyboxMaterial_);
    ownsSkybox_ = false;
  }
  if (ownsPropShaders_) {
    UnloadShader(propInstancedShader_);
    ownsPropShaders_ = false;
  }
  if (shadowInstancedShader_.id > 0 &&
      shadowInstancedShader_.id != rlGetShaderIdDefault()) {
    UnloadShader(shadowInstancedShader_);
  }
  if (ownsTerrainShader_) {
    UnloadShader(terrainShader_);
    ownsTerrainShader_ = false;
  }
  if (ownsSceneShader_) {
    UnloadShader(sceneShader_);
    ownsSceneShader_ = false;
  }
}

void Renderer::RenderFrame(const Camera3D &camera, const TerrainSystem &terrain,
                           const EnvironmentSystem &environment,
                           const PlayerState &player,
                           Vector3 obstaclePosition, bool debugMode,
                           const PlayerCharacter *character,
                           const PrimaryWeapon *weapon,
                           const ProjectileSystem *projectiles,
                           const XenoraPredator *predator,
                           const std::vector<XenoraPredator> *enemies,
                           const std::function<void()> &extra3D,
                           const std::function<void()> &extra2D) {
  SetShaderValue(sceneShader_, sceneLocs_.viewPos, &camera.position,
                 SHADER_UNIFORM_VEC3);
  SetShaderValue(terrainShader_, terrainLocs_.viewPos, &camera.position,
                 SHADER_UNIFORM_VEC3);
  SetShaderValue(propInstancedShader_, propLocs_.viewPos, &camera.position,
                 SHADER_UNIFORM_VEC3);
  if (propTimeLoc_ != -1) {
    const float elapsed = static_cast<float>(GetTime());
    SetShaderValue(propInstancedShader_, propTimeLoc_, &elapsed,
                   SHADER_UNIFORM_FLOAT);
  }

  // Upload local cyan crystal energy bounce lights once per frame
  const auto &cLights = environment.GetCrystalLights();
  const int cCount = static_cast<int>(cLights.size() < 16 ? cLights.size() : 16);
  Vector4 packedLights[16] = {};
  for (int i = 0; i < cCount; ++i) {
    packedLights[i] = {cLights[i].position.x, cLights[i].position.y,
                       cLights[i].position.z, cLights[i].radius};
  }
  if (sceneCrystalCountLoc_ != -1) {
    SetShaderValue(sceneShader_, sceneCrystalCountLoc_, &cCount,
                   SHADER_UNIFORM_INT);
    if (cCount > 0 && sceneCrystalLightsLoc_ != -1) {
      SetShaderValueV(sceneShader_, sceneCrystalLightsLoc_, packedLights,
                      SHADER_UNIFORM_VEC4, cCount);
    }
  }
  if (terrainCrystalCountLoc_ != -1) {
    SetShaderValue(terrainShader_, terrainCrystalCountLoc_, &cCount,
                   SHADER_UNIFORM_INT);
    if (cCount > 0 && terrainCrystalLightsLoc_ != -1) {
      SetShaderValueV(terrainShader_, terrainCrystalLightsLoc_, packedLights,
                      SHADER_UNIFORM_VEC4, cCount);
    }
  }
  if (propCrystalCountLoc_ != -1) {
    SetShaderValue(propInstancedShader_, propCrystalCountLoc_, &cCount,
                   SHADER_UNIFORM_INT);
    if (cCount > 0 && propCrystalLightsLoc_ != -1) {
      SetShaderValueV(propInstancedShader_, propCrystalLightsLoc_, packedLights,
                      SHADER_UNIFORM_VEC4, cCount);
    }
  }

  // 1. Directional Shadow Map Pass
  if (ownsShadowMap_) {
    Camera3D lightCam = {0};
    lightCam.target = {player.position.x, player.position.y, player.position.z};
    lightCam.position =
        Vector3Add(lightCam.target, Vector3Scale(lightDir_, 50.0f));
    lightCam.up = {0.0f, 1.0f, 0.0f};
    lightCam.fovy = kShadowOrthoExtent;
    lightCam.projection = CAMERA_ORTHOGRAPHIC;

    Matrix lightVP = MatrixIdentity();
    rlSetClipPlanes(1.0, 120.0);
    BeginTextureMode(shadowMap_);
    ClearBackground(WHITE);
    BeginMode3D(lightCam);
    lightVP = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    terrain.DrawGeometryOnly(shadowDepthMaterial_);
    environment.DrawDepth(shadowInstancedShader_);
    BeginShaderMode(shadowDepthShader_);
    if (character != nullptr && character->loaded) {
      character->Draw(player, shadowDepthShader_, true);
      if (weapon != nullptr && weapon->loaded) {
        weapon->Draw(*character, player, shadowDepthShader_, true);
      }
    } else {
      DrawPlayerSolid(player, WHITE);
    }
    if (projectiles != nullptr) {
      projectiles->DrawTargets(shadowDepthShader_, true);
    }
    if (enemies != nullptr) {
      for (const XenoraPredator &en : *enemies) {
        if (en.IsLoaded()) en.Draw(shadowDepthShader_, true);
      }
    } else if (predator != nullptr && predator->IsLoaded()) {
      predator->Draw(shadowDepthShader_, true);
    }
    if (debugMode) {
      DrawCube(obstaclePosition, 2.0f, 2.0f, 2.0f, WHITE);
    }
    EndShaderMode();
    if (extra3D) {
    extra3D();
  }
  EndMode3D();
    EndTextureMode();
    rlSetClipPlanes(0.05, 4000.0);

    if (sceneLocs_.lightVp != -1) {
      SetShaderValueMatrix(sceneShader_, sceneLocs_.lightVp, lightVP);
    }
    if (terrainLocs_.lightVp != -1) {
      SetShaderValueMatrix(terrainShader_, terrainLocs_.lightVp, lightVP);
    }
    if (propLocs_.lightVp != -1) {
      SetShaderValueMatrix(propInstancedShader_, propLocs_.lightVp, lightVP);
    }
  }

  if (ownsPostProcess_) {
    BeginTextureMode(sceneTarget_);
  } else {
    BeginDrawing();
  }
  ClearBackground(kSkyColor);

  BeginMode3D(camera);

  // 2. Skybox & alien horizon
  if (ownsSkybox_) {
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    const Matrix skyTransform = MatrixMultiply(
        MatrixScale(50.0f, 50.0f, 50.0f),
        MatrixTranslate(camera.position.x, camera.position.y, camera.position.z));
    DrawMesh(skyboxMesh_, skyboxMaterial_, skyTransform);
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
  }

  // Bind shadow depth texture on a dedicated slot outside rlgl batch slots 0..3
  if (ownsShadowMap_) {
    const int shadowSlot = kShadowTextureSlot;
    rlActiveTextureSlot(shadowSlot);
    rlEnableTexture(shadowMap_.depth.id);
    rlActiveTextureSlot(0);
    if (sceneLocs_.shadowMap != -1) {
      SetShaderValue(sceneShader_, sceneLocs_.shadowMap, &shadowSlot,
                     SHADER_UNIFORM_INT);
    }
    if (terrainLocs_.shadowMap != -1) {
      SetShaderValue(terrainShader_, terrainLocs_.shadowMap, &shadowSlot,
                     SHADER_UNIFORM_INT);
    }
    if (propLocs_.shadowMap != -1) {
      SetShaderValue(propInstancedShader_, propLocs_.shadowMap, &shadowSlot,
                     SHADER_UNIFORM_INT);
    }
  }

  // 3. Lit 3D world geometry & instanced Phase C environment kit
  terrain.Draw();
  environment.Draw(propInstancedShader_);

  BeginShaderMode(sceneShader_);
  if (character != nullptr && character->loaded) {
    if (sceneUseNormalMapLoc_ != -1) {
      const int useNorm = 1;
      SetShaderValue(sceneShader_, sceneUseNormalMapLoc_, &useNorm, SHADER_UNIFORM_INT);
    }
    character->Draw(player, sceneShader_, false);
    if (weapon != nullptr && weapon->loaded) {
      weapon->Draw(*character, player, sceneShader_, false);
    }
  } else {
    if (sceneUseNormalMapLoc_ != -1) {
      const int useNorm = 0;
      SetShaderValue(sceneShader_, sceneUseNormalMapLoc_, &useNorm, SHADER_UNIFORM_INT);
    }
    DrawPlayerSolid(player, BLUE);
  }
  if (player.isShieldActive) {
    const Vector3 shieldCenter = {player.position.x, player.position.y + 1.0f, player.position.z};
    DrawSphere(shieldCenter, 1.15f, Color{40, 215, 255, 55});
    DrawSphereWires(shieldCenter, 1.18f, 12, 16, Color{120, 245, 255, 160});
  }
  if (projectiles != nullptr) {
    if (sceneUseNormalMapLoc_ != -1) {
      const int useNorm = 0;
      SetShaderValue(sceneShader_, sceneUseNormalMapLoc_, &useNorm, SHADER_UNIFORM_INT);
    }
    projectiles->DrawTargets(sceneShader_, false);
  }
  if (enemies != nullptr) {
    if (sceneUseNormalMapLoc_ != -1) {
      const int useNorm = 1;
      SetShaderValue(sceneShader_, sceneUseNormalMapLoc_, &useNorm, SHADER_UNIFORM_INT);
    }
    for (const XenoraPredator &en : *enemies) {
      if (en.IsLoaded()) en.Draw(sceneShader_, false);
    }
  } else if (predator != nullptr && predator->IsLoaded()) {
    if (sceneUseNormalMapLoc_ != -1) {
      const int useNorm = 1;
      SetShaderValue(sceneShader_, sceneUseNormalMapLoc_, &useNorm, SHADER_UNIFORM_INT);
    }
    predator->Draw(sceneShader_, false);
  }
  if (debugMode) {
    if (sceneUseNormalMapLoc_ != -1) {
      const int useNorm = 0;
      SetShaderValue(sceneShader_, sceneUseNormalMapLoc_, &useNorm, SHADER_UNIFORM_INT);
    }
    DrawCube(obstaclePosition, 2.0f, 2.0f, 2.0f, RED);
  }
  EndShaderMode();

  if (ownsShadowMap_) {
    rlActiveTextureSlot(kShadowTextureSlot);
    rlDisableTexture();
    rlActiveTextureSlot(0);
  }

  if (projectiles != nullptr) {
    projectiles->DrawVFX();
  }

  if (debugMode) {
    DrawPlayerWireframe(player, DARKBLUE);
    DrawCubeWires(obstaclePosition, 2.004f, 2.004f, 2.004f, BLACK);
  }

  if (extra3D) {
    extra3D();
  }
  EndMode3D();

  // 4. Composite post-processing pass onto backbuffer, then draw crisp HUD
  if (ownsPostProcess_) {
    EndTextureMode();

    BeginDrawing();
    ClearBackground(BLACK);
    BeginShaderMode(postProcessShader_);
    const Rectangle srcRect = {
        0.0f,
        0.0f,
        static_cast<float>(sceneTarget_.texture.width),
        -static_cast<float>(sceneTarget_.texture.height),
    };
    DrawTextureRec(sceneTarget_.texture, srcRect, {0.0f, 0.0f}, WHITE);
    EndShaderMode();
  }

  // Clean unobtrusive HUD in normal view; full debug telemetry & test cube toggled with F3
  const int scrW = GetScreenWidth();
  const int scrH = GetScreenHeight();

  // Player damage edge vignette flash
  if (player.damageFlashTimer > 0.0f) {
    const float alpha = std::clamp(player.damageFlashTimer / 0.45f, 0.0f, 1.0f);
    const unsigned char aEdge = static_cast<unsigned char>(135.0f * alpha);
    const Color dmgCol = {220, 35, 45, aEdge};
    DrawRectangleGradientV(0, 0, scrW, 64, dmgCol, Color{220, 35, 45, 0});
    DrawRectangleGradientV(0, scrH - 64, scrW, 64, Color{220, 35, 45, 0}, dmgCol);
    DrawRectangleGradientH(0, 0, 56, scrH, dmgCol, Color{220, 35, 45, 0});
    DrawRectangleGradientH(scrW - 56, 0, 56, scrH, Color{220, 35, 45, 0}, dmgCol);
  }

  if (projectiles != nullptr) {
    projectiles->DrawDamageNumbers(camera);
    if (!player.isDead) {
      const float adsBlend = (weapon != nullptr) ? weapon->adsBlend : 0.0f;
      projectiles->DrawCrosshair(scrW, scrH, adsBlend);
    }
  }
  DrawText("XENORA-7  |  FORGOTTEN VALLEY", 21, 19, 17, Color{10, 12, 22, 170});
  DrawText("XENORA-7  |  FORGOTTEN VALLEY", 20, 18, 17, Color{216, 224, 242, 225});

  // Top-left sci-fi player armor/health bar
  {
    const float hpFrac = std::clamp(player.health / std::max(1.0f, player.maxHealth), 0.0f, 1.0f);
    const int barX = 20;
    const int barY = 44;
    const int barW = 210;
    const int barH = 12;
    DrawRectangle(barX - 1, barY - 1, barW + 2, barH + 2, Color{10, 14, 24, 190});
    DrawRectangleLines(barX - 1, barY - 1, barW + 2, barH + 2, Color{95, 190, 235, 160});
    const Color hpCol = (hpFrac > 0.5f)
                            ? Color{65, 220, 255, 230}
                            : ((hpFrac > 0.25f) ? Color{250, 190, 60, 235} : Color{240, 65, 75, 240});
    DrawRectangle(barX, barY, static_cast<int>(barW * hpFrac), barH, hpCol);
    DrawText(TextFormat("APEX ARMOR  %d / %d",
                        static_cast<int>(std::ceil(player.health)),
                        static_cast<int>(player.maxHealth)),
             barX, barY + 16, 13, Color{205, 226, 248, 220});
  }

  // Top-center active enemy encounter bar (picks closest alerted/damaged enemy)
  const XenoraPredator *hudEnemy = predator;
  if (enemies != nullptr && !enemies->empty()) {
    float bestDist = 1e9f;
    for (const XenoraPredator &en : *enemies) {
      if (!en.IsLoaded()) continue;
      const float d = Vector3Distance(player.position, en.GetPosition());
      const bool cand = (en.IsAlive() && (en.IsAlerted() || d < 34.0f ||
                                          en.GetHealth() < en.GetMaxHealth())) ||
                        (en.GetDeathBannerTimer() > 0.0f);
      if (cand && d < bestDist) {
        bestDist = d;
        hudEnemy = &en;
      }
    }
  }
  if (hudEnemy != nullptr && hudEnemy->IsLoaded()) {
    const float dist = Vector3Distance(player.position, hudEnemy->GetPosition());
    const bool showEnemyHud =
        (hudEnemy->IsAlive() && (hudEnemy->IsAlerted() || dist < 34.0f ||
                                 hudEnemy->GetHealth() < hudEnemy->GetMaxHealth())) ||
        (hudEnemy->GetDeathBannerTimer() > 0.0f);
    if (showEnemyHud) {
      const int eBarW = 280;
      const int eBarH = 11;
      const int eBarX = (scrW - eBarW) / 2;
      const int eBarY = 42;
      const float eFrac =
          std::clamp(hudEnemy->GetHealth() / std::max(1.0f, hudEnemy->GetMaxHealth()), 0.0f, 1.0f);
      const char *statusLabel = "STALKING";
      Color statusCol = {140, 205, 245, 235};
      if (!hudEnemy->IsAlive()) {
        statusLabel = "ELIMINATED";
        statusCol = {110, 240, 185, 245};
      } else if (hudEnemy->GetAIState() == PredatorAIState::Alert) {
        statusLabel = "ALERT!";
        statusCol = {255, 195, 75, 255};
      } else if (hudEnemy->GetAIState() == PredatorAIState::Chase ||
                 hudEnemy->GetAIState() == PredatorAIState::Attack) {
        statusLabel = "HOSTILE";
        statusCol = {255, 85, 95, 255};
      } else if (hudEnemy->GetAIState() == PredatorAIState::Investigate) {
        statusLabel = "SEARCHING";
        statusCol = {245, 210, 105, 240};
      }
      DrawText(hudEnemy->GetEnemyTypeName(), eBarX, eBarY - 19, 15, Color{230, 236, 250, 235});
      DrawText(statusLabel, eBarX + eBarW - MeasureText(statusLabel, 14), eBarY - 18, 14, statusCol);
      DrawRectangle(eBarX - 1, eBarY - 1, eBarW + 2, eBarH + 2, Color{12, 12, 20, 200});
      DrawRectangleLines(eBarX - 1, eBarY - 1, eBarW + 2, eBarH + 2, Color{220, 95, 110, 175});
      DrawRectangle(eBarX, eBarY, static_cast<int>(eBarW * eFrac), eBarH,
                    hudEnemy->IsAlive() ? Color{235, 68, 86, 235} : Color{70, 165, 130, 210});
    }
  }

  if (debugMode) {
    const char *animStateName =
        (character != nullptr && character->loaded) ? character->GetStateName() : "Proxy";
    const int bolts = (projectiles != nullptr) ? projectiles->GetActiveBoltCount() : 0;
    const int hits = (projectiles != nullptr) ? projectiles->GetTotalHits() : 0;
    const int tgts = (projectiles != nullptr) ? projectiles->GetActiveTargetCount() : 0;
    const float rec = (weapon != nullptr) ? weapon->recoilOffset : 0.0f;
    const char *predState =
        (predator != nullptr && predator->IsLoaded()) ? predator->GetAIStateName() : "None";
    const int predHp =
        (predator != nullptr && predator->IsLoaded()) ? static_cast<int>(predator->GetHealth()) : 0;
    DrawText("GESTUREVERSE 3D - DEBUG MODE (F3)", 20, 78, 18, Color{120, 210, 255, 245});
    DrawText(TextFormat(
                 "Anim: %s | ADS: %s | Recoil: %.3f | Bolts: %d | Hits: %d | Targets: %d/5 | Predator: %s (%d HP) | FOV: %.1f",
                 animStateName,
                 player.isAiming ? "ON" : "OFF",
                 rec,
                 bolts, hits, tgts,
                 predState, predHp,
                 camera.fovy),
             20, 102, 15, Color{220, 232, 248, 240});
  }

  if (player.isDead) {
    DrawRectangle(0, scrH / 2 - 58, scrW, 116, Color{8, 10, 18, 205});
    const char *deadTitle = "CRITICAL ARMOR FAILURE";
    const char *deadSub = "Press [R] or [ENTER] to redeploy";
    DrawText(deadTitle, (scrW - MeasureText(deadTitle, 30)) / 2, scrH / 2 - 32, 30,
             Color{255, 85, 95, 255});
    DrawText(deadSub, (scrW - MeasureText(deadSub, 18)) / 2, scrH / 2 + 12, 18,
             Color{225, 232, 246, 235});
  }

  const char *footerText =
      (player.equippedWeapon == EquippedWeapon::Sword)
          ? "WASD: Move | Shift: Sprint | Ctrl: Slide | Space: Jump | LMB: Light | RMB: Heavy | 1/2/Q: Weapon | Tab: Loadout | F3: Debug"
          : "WASD: Move | Shift: Sprint | Ctrl: Slide | Space: Jump | RMB: Aim | LMB: Fire | 1/2/Q: Weapon | Tab: Loadout | F3: Debug";
  DrawText(footerText, 21, scrH - 29, 13, Color{8, 10, 18, 180});
  DrawText(footerText, 20, scrH - 30, 13, Color{225, 230, 244, 210});

  // Bottom-right active weapon & ultimate badge
  {
    const bool isSword = (player.equippedWeapon == EquippedWeapon::Sword);
    const char *wLabel = isSword ? "[2] ENERGY SWORD" : "[1] ENERGY RIFLE";
    const int wW = MeasureText(wLabel, 15);
    const int bx = scrW - wW - 36;
    const int by = scrH - 58;
    DrawRectangle(bx - 10, by - 6, wW + 20, 26, Color{10, 14, 24, 190});
    DrawRectangleLines(bx - 10, by - 6, wW + 20, 26,
                       isSword ? Color{80, 235, 255, 210} : Color{110, 195, 240, 175});
    DrawText(wLabel, bx, by, 15, Color{220, 245, 255, 245});

    if (isSword) {
      const bool ultReady = (player.ultimateCooldown <= 0.0f);
      const char *uLabel =
          ultReady ? "[F] FLAME ULTIMATE: READY"
                   : TextFormat("[F] ULTIMATE: %.1fs", player.ultimateCooldown);
      const int uW = MeasureText(uLabel, 13);
      const int ux = scrW - uW - 36;
      const int uy = by - 28;
      DrawRectangle(ux - 8, uy - 4, uW + 16, 22, Color{18, 12, 10, 190});
      DrawRectangleLines(ux - 8, uy - 4, uW + 16, 22,
                         ultReady ? Color{255, 145, 45, 230} : Color{130, 95, 75, 160});
      DrawText(uLabel, ux, uy, 13,
               ultReady ? Color{255, 195, 85, 250} : Color{185, 165, 145, 200});
    }
  }

  if (extra2D) {
    extra2D();
  }
  EndDrawing();
}
