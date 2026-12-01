#include "Renderer.hpp"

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
                           const ProjectileSystem *projectiles) {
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
    if (debugMode) {
      DrawCube(obstaclePosition, 2.0f, 2.0f, 2.0f, WHITE);
    }
    EndShaderMode();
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
  if (projectiles != nullptr) {
    if (sceneUseNormalMapLoc_ != -1) {
      const int useNorm = 0;
      SetShaderValue(sceneShader_, sceneUseNormalMapLoc_, &useNorm, SHADER_UNIFORM_INT);
    }
    projectiles->DrawTargets(sceneShader_, false);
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
  if (projectiles != nullptr) {
    projectiles->DrawCrosshair(GetScreenWidth(), GetScreenHeight());
  }
  DrawText("XENORA-7  |  FORGOTTEN VALLEY", 21, 19, 17, Color{10, 12, 22, 170});
  DrawText("XENORA-7  |  FORGOTTEN VALLEY", 20, 18, 17, Color{216, 224, 242, 225});

  if (debugMode) {
    const char *animStateName =
        (character != nullptr && character->loaded) ? character->GetStateName() : "Proxy";
    const int bolts = (projectiles != nullptr) ? projectiles->GetActiveBoltCount() : 0;
    const int hits = (projectiles != nullptr) ? projectiles->GetTotalHits() : 0;
    const int tgts = (projectiles != nullptr) ? projectiles->GetActiveTargetCount() : 0;
    DrawText("GESTUREVERSE 3D - DEBUG MODE (F3)", 20, 44, 18, Color{120, 210, 255, 245});
    DrawText(TextFormat(
                 "Anim: %s | Grounded: %s | Sprint: %s | VelY: %.2f | Bolts: %d | Hits: %d | Targets: %d/5 | Props: %d",
                 animStateName,
                 player.isGrounded ? "YES" : "NO",
                 player.isSprinting ? "ON" : "OFF", player.velocity.y,
                 bolts, hits, tgts,
                 environment.GetTotalInstances()),
             20, 70, 15, Color{220, 232, 248, 240});
  }

  DrawText(
      "WASD: Move | Shift: Sprint | Left Ctrl: Slide | Space: Jump | LMB: Fire | R: Reset Targets | F3: Debug",
      21, 619, 14, Color{8, 10, 18, 180});
  DrawText(
      "WASD: Move | Shift: Sprint | Left Ctrl: Slide | Space: Jump | LMB: Fire | R: Reset Targets | F3: Debug",
      20, 618, 14, Color{225, 230, 244, 210});

  EndDrawing();
}
