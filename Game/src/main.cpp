#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "AudioSystem.hpp"
#include "CampaignSystem.hpp"
#include "EnvironmentAssets.hpp"
#include "GestureReceiver.hpp"
#include "GraphicsSettings.hpp"
#include "LoadoutScreen.hpp"
#include "Player.hpp"
#include "PlayerCharacter.hpp"
#include "ProjectileSystem.hpp"
#include "Renderer.hpp"
#include "SurvivorSystem.hpp"
#include "Terrain.hpp"
#include "ThirdPersonCamera.hpp"
#include "Weapon.hpp"
#include "XenoraPredator.hpp"
#include "raylib.h"
#include "raymath.h"

namespace {

int RunReviewCapture(const char *outDir, Renderer &renderer,
                     const TerrainSystem &terrain,
                     const EnvironmentSystem &environment,
                     PlayerCharacter &character, Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);

  struct ViewSpec {
    const char *filename;
    bool useThirdPerson;
    Vector3 playerPos;
    Vector3 camPos;
    Vector3 camTarget;
  };

  const float yMid = GetValleyTerrainHeight(-2.5f, -26.0f) + 1.0f;
  const float yWest = GetValleyTerrainHeight(-21.0f, -44.0f) + 1.0f;
  const float yEast = GetValleyTerrainHeight(17.5f, -46.0f) + 1.0f;
  const float yArch = GetValleyTerrainHeight(-4.5f, -38.0f) + 1.0f;
  const float yVista = GetValleyTerrainHeight(0.0f, -76.0f) + 1.0f;
  const float yGround = GetValleyTerrainHeight(2.0f, -12.0f) + 1.0f;

  const ViewSpec views[] = {
      {"phase_d2_1_spawn.png", true, {0.0f, 1.0f, 0.0f}, {}, {}},
      {"phase_d2_2_main_valley.png", true, {-2.5f, yMid, -26.0f}, {}, {}},
      {"phase_d2_3_side_path.png",
       false,
       {-21.0f, yWest, -44.0f},
       {-19.0f, yWest + 2.4f, -36.0f},
       {-26.5f, yWest + 1.8f, -56.0f}},
      {"phase_d2_4_crystal_area.png",
       false,
       {17.5f, yEast, -46.0f},
       {14.5f, yEast + 2.6f, -38.0f},
       {25.5f, yEast + 2.2f, -53.5f}},
      {"phase_d2_5_natural_arch.png",
       false,
       {-4.5f, yArch, -38.0f},
       {-1.8f, yArch + 2.5f, -32.0f},
       {-13.5f, yArch + 5.2f, -54.0f}},
      {"phase_d2_6_distant_vista.png",
       false,
       {0.0f, yVista, -76.0f},
       {0.0f, yVista + 3.0f, -68.0f},
       {0.0f, yVista + 8.5f, -132.0f}},
      {"phase_d2_7_ground_closeup.png",
       false,
       {2.0f, yGround, -12.0f},
       {2.0f, yGround + 1.1f, -9.5f},
       {-6.5f, yGround - 0.5f, -15.5f}},
      {"phase_d2_8_aerial_overview.png",
       false,
       {0.0f, 1.0f, 0.0f},
       {0.0f, 76.0f, 28.0f},
       {0.0f, 2.0f, -68.0f}},
  };

  for (const ViewSpec &v : views) {
    PlayerState player = CreateDefaultPlayer();
    player.position = v.playerPos;
    Camera3D cam = {};
    ThirdPersonCameraState camState = CreateThirdPersonCamera(player, cam);
    if (!v.useThirdPerson) {
      cam.position = v.camPos;
      cam.target = v.camTarget;
    } else {
      UpdateThirdPersonCamera(camState, cam, player, 0.0f);
    }

    // Render twice so double-buffered GLFW front/back swap has the current
    // frame ready.
    renderer.RenderFrame(cam, terrain, environment, player, obstaclePosition,
                         false, &character);
    renderer.RenderFrame(cam, terrain, environment, player, obstaclePosition,
                         false, &character);
    Image shot = LoadImageFromScreen();
    const std::string outPath =
        (std::filesystem::path(outDir) / v.filename).string();
    ExportImage(shot, outPath.c_str());
    UnloadImage(shot);
  }

  // Brief render-only timing check (excluding disk PNG export)
  PlayerState benchPlayer = CreateDefaultPlayer();
  Camera3D benchCam = {};
  CreateThirdPersonCamera(benchPlayer, benchCam);
  const double t0 = GetTime();
  constexpr int kBenchFrames = 30;
  for (int i = 0; i < kBenchFrames; ++i) {
    renderer.RenderFrame(benchCam, terrain, environment, benchPlayer,
                         obstaclePosition, false, &character);
  }
  const double elapsedMs = (GetTime() - t0) * 1000.0;
  TraceLog(LOG_INFO,
           "BENCHMARK: %d frames in %.2f ms (avg %.2f ms/frame, %.1f FPS) | "
           "Props: %d (Flora: %d, Crystals: %d)",
           kBenchFrames, elapsedMs, elapsedMs / kBenchFrames,
           (elapsedMs > 0.0) ? (kBenchFrames * 1000.0 / elapsedMs) : 0.0,
           environment.GetTotalInstances(), environment.GetFloraInstances(),
           environment.GetCrystalInstances());
  return 0;
}

int RunCharacterCapture(const char *outDir, Renderer &renderer,
                        const TerrainSystem &terrain,
                        const EnvironmentSystem &environment,
                        PlayerCharacter &character,
                        const PrimaryWeapon &weapon, Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);
  constexpr float kDt = 1.0f / 60.0f;

  auto captureShot = [&](const char *filename, const PlayerState &p,
                         const Camera3D &cam, bool debugOverlay = false) {
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition,
                         debugOverlay, &character, &weapon);
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition,
                         debugOverlay, &character, &weapon);
    Image shot = LoadImageFromScreen();
    const std::string outPath =
        (std::filesystem::path(outDir) / filename).string();
    ExportImage(shot, outPath.c_str());
    UnloadImage(shot);
    TraceLog(LOG_INFO,
             "Captured %s | Anim=%s | Pos=(%.2f, %.2f, %.2f) | Grounded=%d | "
             "VelY=%.2f",
             filename, character.GetStateName(), p.position.x, p.position.y,
             p.position.z, p.isGrounded ? 1 : 0, p.velocity.y);
  };

  auto stepAnim = [&](const PlayerState &p, int steps) {
    for (int i = 0; i < steps; ++i) {
      character.UpdateAnimation(p, kDt);
    }
  };

  // 1. Idle (back / third-person gameplay framing at valley spawn)
  PlayerState p = CreateDefaultPlayer();
  p.position.y = GetValleyTerrainHeight(p.position.x, p.position.z) + 1.0f;
  stepAnim(p, 24);
  Camera3D cam = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(p, cam);
  UpdateThirdPersonCamera(camState, cam, p, 0.0f);
  captureShot("phase_e_1_idle_back.png", p, cam, false);

  // 2. Idle front closeup (helmet visor & chestplate armor detail)
  Camera3D frontCam = cam;
  frontCam.target = {p.position.x, p.position.y + 0.12f, p.position.z};
  frontCam.position = {p.position.x + 0.25f, p.position.y + 0.35f,
                       p.position.z - 2.65f};
  captureShot("phase_e_2_idle_front.png", p, frontCam, false);

  // 3. Idle 3/4 side view (backpack energy core + alien flora/crystals framing)
  PlayerState pCrystal = CreateDefaultPlayer();
  pCrystal.position = {14.5f, GetValleyTerrainHeight(14.5f, -38.0f) + 1.0f,
                       -38.0f};
  pCrystal.yaw = 2.6f;
  pCrystal.targetYaw = 2.6f;
  stepAnim(pCrystal, 18);
  Camera3D q3Cam = cam;
  q3Cam.target = {pCrystal.position.x, pCrystal.position.y + 0.1f,
                  pCrystal.position.z};
  q3Cam.position = {pCrystal.position.x - 2.4f, pCrystal.position.y + 0.65f,
                    pCrystal.position.z + 2.2f};
  captureShot("phase_e_3_three_quarter.png", pCrystal, q3Cam, false);

  // 4. Walk pose (real state machine transition Idle -> Walk)
  PlayerState pWalk = CreateDefaultPlayer();
  pWalk.position = {-1.8f, GetValleyTerrainHeight(-1.8f, -14.0f) + 1.0f,
                    -14.0f};
  pWalk.velocity = {0.0f, 0.0f, -2.45f};
  pWalk.isGrounded = true;
  pWalk.isSprinting = false;
  stepAnim(pWalk, 22);
  Camera3D walkCam = cam;
  walkCam.target = {pWalk.position.x, pWalk.position.y + 0.05f,
                    pWalk.position.z};
  walkCam.position = {pWalk.position.x + 2.5f, pWalk.position.y + 0.55f,
                      pWalk.position.z + 2.1f};
  captureShot("phase_e_4_walk.png", pWalk, walkCam, true);

  // 5. Run / Sprint pose (real state machine transition Walk -> Run)
  PlayerState pRun = pWalk;
  pRun.position = {-2.5f, GetValleyTerrainHeight(-2.5f, -22.0f) + 1.0f, -22.0f};
  pRun.velocity = {0.0f, 0.0f, -7.60f};
  pRun.isSprinting = true;
  stepAnim(pRun, 16);
  Camera3D runCam = cam;
  runCam.target = {pRun.position.x, pRun.position.y + 0.05f, pRun.position.z};
  runCam.position = {pRun.position.x + 2.6f, pRun.position.y + 0.65f,
                     pRun.position.z + 2.3f};
  captureShot("phase_e_5_run.png", pRun, runCam, true);

  // 6. Jump / Mid-air pose (real state machine transition -> Jump)
  PlayerState pJump = pRun;
  pJump.isGrounded = false;
  pJump.velocity = {0.0f, 4.2f, -6.0f};
  pJump.position.y += 1.35f;
  stepAnim(pJump, 12);
  Camera3D jumpCam = cam;
  jumpCam.target = {pJump.position.x, pJump.position.y - 0.15f,
                    pJump.position.z};
  jumpCam.position = {pJump.position.x + 2.9f, pJump.position.y + 0.25f,
                      pJump.position.z + 2.4f};
  captureShot("phase_e_6_jump.png", pJump, jumpCam, true);

  // 7. Landing pose (Fall -> grounded transition triggers Land impact crouch)
  PlayerState pLand = pJump;
  pLand.velocity.y = -2.2f;
  stepAnim(pLand, 6);
  pLand.position.y =
      GetValleyTerrainHeight(pLand.position.x, pLand.position.z) + 1.0f;
  pLand.velocity = {0.0f, 0.0f, -1.2f};
  pLand.isGrounded = true;
  stepAnim(pLand, 7);
  Camera3D landCam = cam;
  landCam.target = {pLand.position.x, pLand.position.y + 0.02f,
                    pLand.position.z};
  landCam.position = {pLand.position.x + 2.6f, pLand.position.y + 0.55f,
                      pLand.position.z + 2.2f};
  captureShot("phase_e_7_land.png", pLand, landCam, true);

  // Performance benchmark including UpdateAnimation + RenderFrame
  PlayerState benchPlayer = CreateDefaultPlayer();
  benchPlayer.velocity = {0.0f, 0.0f, -2.45f};
  Camera3D benchCam = cam;
  UpdateThirdPersonCamera(camState, benchCam, benchPlayer, 0.0f);
  const double t0 = GetTime();
  constexpr int kBenchFrames = 30;
  for (int i = 0; i < kBenchFrames; ++i) {
    character.UpdateAnimation(benchPlayer, kDt);
    renderer.RenderFrame(benchCam, terrain, environment, benchPlayer,
                         obstaclePosition, false, &character, &weapon);
  }
  const double elapsedMs = (GetTime() - t0) * 1000.0;
  TraceLog(LOG_INFO,
           "BENCHMARK: %d frames in %.2f ms (avg %.2f ms/frame, %.1f FPS) | "
           "Character+Weapon+Anim+World",
           kBenchFrames, elapsedMs, elapsedMs / kBenchFrames,
           (elapsedMs > 0.0) ? (kBenchFrames * 1000.0 / elapsedMs) : 0.0);
  return 0;
}

int RunWeaponCapture(const char *outDir, Renderer &renderer,
                     const TerrainSystem &terrain,
                     const EnvironmentSystem &environment,
                     PlayerCharacter &character, const PrimaryWeapon &weapon,
                     Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);
  constexpr float kDt = 1.0f / 60.0f;

  auto logHandAlign = [&](const char *tag, const PlayerState &p) {
    Matrix lhWorld = MatrixIdentity();
    if (character.GetBoneWorldMatrix(p, weapon.leftHandBone, lhWorld)) {
      const Vector3 lhPalm = Vector3Transform({0.0f, 0.072f, 0.01f}, lhWorld);
      const Vector3 fgWorld = weapon.GetForegripWorldPos(character, p);
      const float errMm = Vector3Distance(lhPalm, fgWorld) * 1000.0f;
      TraceLog(LOG_INFO, "WEAPON[%s] Anim=%s | ForegripErr=%.1fmm",
               tag, character.GetStateName(), errMm);
    }
  };

  auto captureShot = [&](const char *filename, const char *tag,
                         const PlayerState &p, const Camera3D &cam,
                         bool debugOverlay = false) {
    logHandAlign(tag, p);
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition,
                         debugOverlay, &character, &weapon);
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition,
                         debugOverlay, &character, &weapon);
    Image shot = LoadImageFromScreen();
    const std::string outPath =
        (std::filesystem::path(outDir) / filename).string();
    ExportImage(shot, outPath.c_str());
    UnloadImage(shot);
    TraceLog(LOG_INFO, "Captured weapon shot %s | Anim=%s",
             filename, character.GetStateName());
  };

  auto stepAnim = [&](const PlayerState &p, int steps) {
    for (int i = 0; i < steps; ++i) {
      character.UpdateAnimation(p, kDt);
    }
  };

  // 1. Standing Idle front-right 3/4 view (full rifle silhouette + two-hand grip)
  PlayerState pIdle = CreateDefaultPlayer();
  pIdle.position = {-1.0f, GetValleyTerrainHeight(-1.0f, -10.0f) + 1.0f, -10.0f};
  stepAnim(pIdle, 24);
  Camera3D cIdleFront = {};
  cIdleFront.up = {0.0f, 1.0f, 0.0f};
  cIdleFront.fovy = 45.0f;
  cIdleFront.projection = CAMERA_PERSPECTIVE;
  cIdleFront.target = {pIdle.position.x, pIdle.position.y + 0.05f, pIdle.position.z};
  cIdleFront.position = {pIdle.position.x - 1.55f, pIdle.position.y + 0.35f,
                         pIdle.position.z - 2.05f};
  captureShot("phase_f1_1_idle_front_3q.png", "IdleFront", pIdle, cIdleFront, false);

  // 2. Rear Third-Person Gameplay View (standard live camera behind shoulder)
  Camera3D cRear = {};
  ThirdPersonCameraState tpState = CreateThirdPersonCamera(pIdle, cRear);
  UpdateThirdPersonCamera(tpState, cRear, pIdle, 0.0f);
  captureShot("phase_f1_2_idle_rear_tp.png", "IdleRearTP", pIdle, cRear, false);

  // 3. Tight Close-Up Rifle & Two-Hand Grip Inspection (side-3/4 torso crop)
  Camera3D cClose = cIdleFront;
  cClose.target = {pIdle.position.x - 0.04f, pIdle.position.y + 0.16f,
                   pIdle.position.z - 0.15f};
  cClose.position = {pIdle.position.x - 1.05f, pIdle.position.y + 0.34f,
                     pIdle.position.z - 0.92f};
  captureShot("phase_f1_3_weapon_closeup.png", "CloseUp", pIdle, cClose, false);

  // 4. Walking with Rifle (3/4 view showing grounded gait + weapon carry + shadow)
  PlayerState pWalk = pIdle;
  pWalk.position = {-1.8f, GetValleyTerrainHeight(-1.8f, -16.0f) + 1.0f, -16.0f};
  pWalk.velocity = {0.0f, 0.0f, -2.45f};
  stepAnim(pWalk, 24);
  Camera3D cWalk = cIdleFront;
  cWalk.target = {pWalk.position.x, pWalk.position.y + 0.04f, pWalk.position.z};
  cWalk.position = {pWalk.position.x - 1.75f, pWalk.position.y + 0.45f,
                    pWalk.position.z - 1.95f};
  captureShot("phase_f1_4_walk.png", "Walk", pWalk, cWalk, false);

  // 5. Running / Sprinting with Rifle (dynamic lean + diagonal chest carry)
  PlayerState pRun = pWalk;
  pRun.position = {-2.2f, GetValleyTerrainHeight(-2.2f, -24.0f) + 1.0f, -24.0f};
  pRun.velocity = {0.0f, 0.0f, -7.60f};
  pRun.isSprinting = true;
  stepAnim(pRun, 16);
  Camera3D cRun = cIdleFront;
  cRun.target = {pRun.position.x, pRun.position.y + 0.05f, pRun.position.z};
  cRun.position = {pRun.position.x - 1.85f, pRun.position.y + 0.50f,
                   pRun.position.z - 1.85f};
  captureShot("phase_f1_5_run.png", "Run", pRun, cRun, false);

  // 6. Jumping with Rifle (mid-air two-hand carry)
  PlayerState pJump = pRun;
  pJump.isGrounded = false;
  pJump.velocity = {0.0f, 4.2f, -6.0f};
  pJump.position.y += 1.35f;
  stepAnim(pJump, 12);
  Camera3D cJump = cIdleFront;
  cJump.target = {pJump.position.x, pJump.position.y - 0.12f, pJump.position.z};
  cJump.position = {pJump.position.x - 2.15f, pJump.position.y + 0.25f,
                    pJump.position.z - 2.05f};
  captureShot("phase_f1_6_jump.png", "Jump", pJump, cJump, false);

  // 7. Landing with Rifle (heavy armored crouch bracing rifle cleanly)
  PlayerState pLand = pJump;
  pLand.isSprinting = false;
  pLand.velocity.y = -2.2f;
  stepAnim(pLand, 6);
  pLand.position.y =
      GetValleyTerrainHeight(pLand.position.x, pLand.position.z) + 1.0f;
  pLand.velocity = {0.0f, 0.0f, -1.2f};
  pLand.isGrounded = true;
  stepAnim(pLand, 7);
  Camera3D cLand = cIdleFront;
  cLand.target = {pLand.position.x, pLand.position.y - 0.04f, pLand.position.z};
  cLand.position = {pLand.position.x - 1.75f, pLand.position.y + 0.42f,
                    pLand.position.z - 1.85f};
  captureShot("phase_f1_7_land.png", "Land", pLand, cLand, false);

  return 0;
}

int RunLocomotionTests(const char *outDir, Renderer &renderer,
                       const TerrainSystem &terrain,
                       const EnvironmentSystem &environment,
                       PlayerCharacter &character, const PrimaryWeapon &weapon,
                       Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);
  constexpr float kSimDt = 1.0f / 60.0f;

  auto runSequence = [&](const char *seqName, float durationSec,
                         bool useThirdPersonCam, Vector3 startPos,
                         auto inputForTime) {
    const std::filesystem::path seqDir =
        std::filesystem::path(outDir) / seqName;
    std::filesystem::create_directories(seqDir);

    PlayerState simPlayer = CreateDefaultPlayer();
    simPlayer.position = startPos;
    simPlayer.position.y =
        GetValleyTerrainHeight(simPlayer.position.x, simPlayer.position.z) +
        1.0f;

    // Settle character cleanly into Idle before recording starts
    for (int s = 0; s < 20; ++s) {
      character.UpdateAnimation(simPlayer, kSimDt);
    }

    Camera3D cam = {};
    ThirdPersonCameraState camState = CreateThirdPersonCamera(simPlayer, cam);
    UpdateThirdPersonCamera(camState, cam, simPlayer, 0.0f);

    const int totalSteps = static_cast<int>(durationSec * 60.0f + 0.5f);
    std::string prevState = character.GetStateName();
    int capturedIdx = 0;

    for (int step = 0; step < totalSteps; ++step) {
      const float t = step * kSimDt;
      const PlayerInput in = inputForTime(t, step);
      UpdatePlayerMovementWithInput(simPlayer, camState.yaw, in, kSimDt);
      environment.ResolvePlayerCollision(simPlayer, 0.55f, 1.0f);
      character.UpdateAnimation(simPlayer, kSimDt);

      const float horizSpeed =
          std::sqrt(simPlayer.velocity.x * simPlayer.velocity.x +
                    simPlayer.velocity.z * simPlayer.velocity.z);
      const std::string curState = character.GetStateName();
      if (curState != prevState) {
        TraceLog(LOG_INFO,
                 "LOCO[%s] t=%.2fs state %s -> %s | speed=%.2f m/s | "
                 "phase=%.2f | ground=%d",
                 seqName, t, prevState.c_str(), curState.c_str(), horizSpeed,
                 character.GetPlaybackPhase(), simPlayer.isGrounded ? 1 : 0);
        prevState = curState;
      }

      if (useThirdPersonCam) {
        UpdateThirdPersonCamera(camState, cam, simPlayer, kSimDt);
      } else {
        // Side-3/4 follow camera low enough to inspect boot-ground contact
        cam.target = {simPlayer.position.x, simPlayer.position.y - 0.12f,
                      simPlayer.position.z};
        cam.position = {simPlayer.position.x + 2.75f,
                        simPlayer.position.y + 0.48f,
                        simPlayer.position.z + 1.85f};
      }

      // Capture at 30 FPS (every 2nd 60Hz tick)
      if ((step % 2) == 0) {
        renderer.RenderFrame(cam, terrain, environment, simPlayer,
                             obstaclePosition, true, &character, &weapon);
        Image shot = LoadImageFromScreen();
        char fname[64];
        std::snprintf(fname, sizeof(fname), "f_%04d.png", capturedIdx++);
        ExportImage(shot, (seqDir / fname).string().c_str());
        UnloadImage(shot);
      }
    }
    TraceLog(LOG_INFO,
             "LOCO[%s] finished: %d PNG frames saved to %s | finalPos=(%.2f, "
             "%.2f, %.2f)",
             seqName, capturedIdx, seqDir.string().c_str(),
             simPlayer.position.x, simPlayer.position.y, simPlayer.position.z);
  };

  // Sequence 1: Continuous Armored Walk (5.5s, side-3/4 boot contact view)
  runSequence("seq1_walk", 5.5f, false, {0.0f, 1.0f, -6.0f}, [](float t, int) {
    PlayerInput in;
    in.forward = (t < 5.0f) ? 1.0f : 0.0f;
    return in;
  });

  // Sequence 2: Continuous Athletic Sprint (5.5s, side-3/4 forward lean view)
  runSequence("seq2_sprint", 5.5f, false, {-2.0f, 1.0f, -12.0f},
              [](float t, int) {
                PlayerInput in;
                if (t < 5.0f) {
                  in.forward = 1.0f;
                  in.sprint = (t >= 0.45f);
                }
                return in;
              });

  // Sequence 3: Transitions & Multi-speed & Diagonal
  // (Idle -> Slow Walk -> Walk -> Sprint -> Walk -> Diagonal -> Stop -> Idle)
  runSequence("seq3_transitions", 6.5f, false, {1.5f, 1.0f, -8.0f},
              [](float t, int) {
                PlayerInput in;
                if (t >= 0.5f && t < 1.5f) {
                  in.forward = 0.50f;
                } else if (t >= 1.5f && t < 2.6f) {
                  in.forward = 1.0f;
                } else if (t >= 2.6f && t < 3.9f) {
                  in.forward = 1.0f;
                  in.sprint = true;
                } else if (t >= 3.9f && t < 4.7f) {
                  in.forward = 1.0f;
                } else if (t >= 4.7f && t < 5.6f) {
                  in.forward = 0.7071f;
                  in.right = 0.7071f;
                }
                return in;
              });

  // Sequence 4: Jump & Land while Walking AND Sprinting + Continue
  runSequence("seq4_jump_land", 5.5f, false, {-1.0f, 1.0f, -10.0f},
              [](float t, int step) {
                PlayerInput in;
                if (t >= 0.2f && t < 5.0f) {
                  in.forward = 1.0f;
                }
                if (t >= 2.3f && t < 4.8f) {
                  in.sprint = true;
                }
                // Walk-jump at step 54 (0.90s), Sprint-jump at step 180 (3.00s)
                if (step == 54 || step == 180) {
                  in.jumpPressed = true;
                }
                return in;
              });

  // Sequence 5: Live Third-Person Camera Gameplay Pass (Walk -> Sprint -> Jump
  // -> Stop)
  runSequence("seq5_thirdperson", 4.5f, true, {0.0f, 1.0f, -8.0f},
              [](float t, int step) {
                PlayerInput in;
                if (t >= 0.3f && t < 4.0f) {
                  in.forward = 1.0f;
                }
                if (t >= 1.5f && t < 3.5f) {
                  in.sprint = true;
                }
                if (step == 132) {
                  in.jumpPressed = true;
                }
                return in;
              });

  return 0;
}

int RunSlideTest(const char *outDir, Renderer &renderer,
                 const TerrainSystem &terrain,
                 const EnvironmentSystem &environment,
                 PlayerCharacter &character, const PrimaryWeapon &weapon,
                 Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);
  constexpr float kSimDt = 1.0f / 60.0f;

  PlayerState simPlayer = CreateDefaultPlayer();
  simPlayer.position = {0.0f, GetValleyTerrainHeight(0.0f, -8.0f) + 1.0f, -8.0f};
  for (int s = 0; s < 15; ++s) {
    character.UpdateAnimation(simPlayer, kSimDt);
  }

  Camera3D cam = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(simPlayer, cam);
  UpdateThirdPersonCamera(camState, cam, simPlayer, 0.0f);

  // 4.2s simulation @ 60Hz (capturing 30fps -> 126 frames):
  //   0.0-0.9s: Sprint (W + Shift)
  //   0.9s (step 54): Press Left Ctrl -> Fortnite Slide (0.78s glide)
  //   1.7-2.4s: Continue Sprinting
  //   2.4s (step 144): Press Left Ctrl -> Second Slide, then step 164 (2.73s) Press Space -> Slide-Jump!
  //   3.5-4.2s: Land & Slow to Stop
  constexpr int kTotalSteps = 252;
  std::string prevState = character.GetStateName();
  int frameIdx = 0;
  for (int step = 0; step < kTotalSteps; ++step) {
    const float t = step * kSimDt;
    PlayerInput in;
    if (t < 3.55f) {
      in.forward = 1.0f;
      in.sprint = true;
    }
    if (step == 54 || step == 144) {
      in.slidePressed = true;
      in.slideHeld = true;
    }
    if (step == 164) {
      in.jumpPressed = true;
    }

    UpdatePlayerMovementWithInput(simPlayer, camState.yaw, in, kSimDt);
    environment.ResolvePlayerCollision(simPlayer, 0.55f, 1.0f);
    character.UpdateAnimation(simPlayer, kSimDt);
    UpdateThirdPersonCamera(camState, cam, simPlayer, kSimDt);

    const float horizSpeed =
        std::sqrt(simPlayer.velocity.x * simPlayer.velocity.x +
                  simPlayer.velocity.z * simPlayer.velocity.z);
    const std::string curState = character.GetStateName();
    if (curState != prevState) {
      TraceLog(LOG_INFO,
               "SLIDE_TEST t=%.2fs state %s -> %s | speed=%.2f m/s | ground=%d | sliding=%d",
               t, prevState.c_str(), curState.c_str(), horizSpeed,
               simPlayer.isGrounded ? 1 : 0, simPlayer.isSliding ? 1 : 0);
      prevState = curState;
    }

    if ((step % 2) == 0) {
      // Side-3/4 camera during first slide (step 46..108), Third-Person follow camera otherwise
      Camera3D useCam = cam;
      if (step >= 46 && step <= 112) {
        useCam.target = {simPlayer.position.x, simPlayer.position.y - 0.18f,
                         simPlayer.position.z};
        useCam.position = {simPlayer.position.x - 2.35f,
                           simPlayer.position.y + 0.32f,
                           simPlayer.position.z - 1.65f};
      }
      renderer.RenderFrame(useCam, terrain, environment, simPlayer,
                           obstaclePosition, true, &character, &weapon);
      Image shot = LoadImageFromScreen();
      char fname[64];
      std::snprintf(fname, sizeof(fname), "slide_%04d.png", frameIdx++);
      ExportImage(shot, (std::filesystem::path(outDir) / fname).string().c_str());
      UnloadImage(shot);
    }
  }
  TraceLog(LOG_INFO, "SLIDE_TEST finished: %d frames saved to %s", frameIdx, outDir);
  return 0;
}

int RunFiringTests(const char *outDir, Renderer &renderer,
                   const TerrainSystem &terrain,
                   const EnvironmentSystem &environment,
                   PlayerCharacter &character, PrimaryWeapon &weapon,
                   ProjectileSystem &projectiles, Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);
  const std::filesystem::path framesDir =
      std::filesystem::path(outDir) / "firing_frames";
  std::filesystem::create_directories(framesDir);
  constexpr float kSimDt = 1.0f / 60.0f;

  auto saveShot = [&](const std::filesystem::path &path, const Camera3D &cam,
                      const PlayerState &p, bool dbg = false) {
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition, dbg,
                         &character, &weapon, &projectiles);
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition, dbg,
                         &character, &weapon, &projectiles);
    Image shot = LoadImageFromScreen();
    ExportImage(shot, path.string().c_str());
    UnloadImage(shot);
  };

  auto aimCameraAt = [&](ThirdPersonCameraState &camState, Camera3D &cam,
                         PlayerState &p, Vector3 worldAimPt, float dist = 5.8f) {
    // Solve over-shoulder camera orientation so center crosshair aims dead-on worldAimPt
    constexpr float kShoulderRight = 0.62f;
    const float targetBaseY = p.position.y + 0.72f;
    const Vector3 pFlat = {p.position.x, targetBaseY, p.position.z};
    const Vector3 toAim = Vector3Subtract(worldAimPt, pFlat);
    const float baseYaw = std::atan2(toAim.x, toAim.z);
    const float horizDist = std::sqrt(toAim.x * toAim.x + toAim.z * toAim.z);
    // Account for shoulder right offset when looking at mid-range targets
    camState.yaw = baseYaw + std::atan2(kShoulderRight, std::max(horizDist, 1.0f));
    p.yaw = camState.yaw;
    p.targetYaw = camState.yaw;
    camState.distance = dist;
    camState.targetDistance = dist;

    // Iteratively settle pitch so (cam.target - cam.position) points straight at worldAimPt
    camState.followPos = {
        p.position.x + (-std::cos(camState.yaw)) * kShoulderRight,
        targetBaseY,
        p.position.z + (std::sin(camState.yaw)) * kShoulderRight,
    };
    camState.pitch = 0.05f;
    for (int it = 0; it < 6; ++it) {
      UpdateThirdPersonCamera(camState, cam, p, 0.0f);
      const Vector3 cToTgt = Vector3Subtract(worldAimPt, cam.position);
      const float cHoriz = std::sqrt(cToTgt.x * cToTgt.x + cToTgt.z * cToTgt.z);
      const float desiredCamPitch = std::atan2(-cToTgt.y, std::max(cHoriz, 0.1f));
      const Vector3 curFwd = Vector3Subtract(cam.target, cam.position);
      const float curHoriz = std::sqrt(curFwd.x * curFwd.x + curFwd.z * curFwd.z);
      const float curCamPitch = std::atan2(-curFwd.y, std::max(curHoriz, 0.1f));
      camState.pitch = Clamp(camState.pitch + (desiredCamPitch - curCamPitch) * 0.75f,
                             -0.65f, 0.65f);
    }
    UpdateThirdPersonCamera(camState, cam, p, 0.0f);
  };

  // 1. Cooldown, Single Shot & Target Hit + Destruction + Reset Verification
  PlayerState p = CreateDefaultPlayer();
  p.position = {-2.2f, GetValleyTerrainHeight(-2.2f, -15.5f) + 1.0f, -15.5f};
  Camera3D cam = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(p, cam);
  const Vector3 tgt0Core = projectiles.GetTargets()[0].corePos;
  aimCameraAt(camState, cam, p, tgt0Core, 6.2f);
  for (int i = 0; i < 20; ++i) character.UpdateAnimation(p, kSimDt);

  const bool shot1 = projectiles.TryFire(cam, p, character, weapon, environment, &camState);
  const bool shotBlockedByCooldown = projectiles.TryFire(cam, p, character, weapon, environment, &camState);
  TraceLog(LOG_INFO, "FIRE_TEST singleShot=%d cooldownBlocked=%d activeBolts=%d",
           shot1 ? 1 : 0, !shotBlockedByCooldown ? 1 : 0, projectiles.GetActiveBoltCount());

  // Step 1 tick so muzzle flash AND bright cyan plasma bolt streak are vividly mid-flight!
  weapon.UpdateFeedback(kSimDt, p.isAiming, 12.0f);
  projectiles.Update(kSimDt, character, p, weapon, environment);
  UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  saveShot(std::filesystem::path(outDir) / "phase_f2_1_fire_idle.png", cam, p);

  // Advance until first bolt hits Target 0 -> capture Target Impact FX + hitmarker!
  bool capturedTargetImpact = false;
  for (int i = 0; i < 45; ++i) {
    weapon.UpdateFeedback(kSimDt, p.isAiming, 12.0f);
    projectiles.Update(kSimDt, character, p, weapon, environment);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    if (!capturedTargetImpact && projectiles.GetTotalHits() >= 1) {
      saveShot(std::filesystem::path(outDir) / "phase_f2_2_target_impact.png", cam, p);
      capturedTargetImpact = true;
    }
    if (i == 12) {
      // Second shot while holding fire to shatter/disable Target 0
      projectiles.TryFire(cam, p, character, weapon, environment, &camState);
    }
  }
  TraceLog(LOG_INFO, "FIRE_TEST after 2 hits: totalHits=%d activeTargets=%d/5",
           projectiles.GetTotalHits(), projectiles.GetActiveTargetCount());
  projectiles.ResetTargets();
  TraceLog(LOG_INFO, "FIRE_TEST after ResetTargets(): activeTargets=%d/5",
           projectiles.GetActiveTargetCount());

  // 2. Environment Terrain / Boulder Impact Test
  aimCameraAt(camState, cam, p, {-3.5f, GetValleyTerrainHeight(-3.5f, -20.5f), -20.5f}, 6.2f);
  for (int i = 0; i < 15; ++i) {
    weapon.UpdateFeedback(kSimDt, p.isAiming, 12.0f);
    projectiles.Update(kSimDt, character, p, weapon, environment);
  }
  projectiles.TryFire(cam, p, character, weapon, environment, &camState);
  for (int i = 0; i < 7; ++i) {
    weapon.UpdateFeedback(kSimDt, p.isAiming, 12.0f);
    projectiles.Update(kSimDt, character, p, weapon, environment);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  }
  saveShot(std::filesystem::path(outDir) / "phase_f2_3_env_impact.png", cam, p);

  // 3. Projectile Lifetime Expiry Test (sky shot should expire cleanly within 2.0s)
  aimCameraAt(camState, cam, p, {0.0f, 32.0f, -65.0f}, 6.2f);
  for (int i = 0; i < 20; ++i) projectiles.Update(kSimDt, character, p, weapon, environment);
  projectiles.TryFire(cam, p, character, weapon, environment, &camState);
  for (int i = 0; i < 120; ++i) projectiles.Update(kSimDt, character, p, weapon, environment);
  TraceLog(LOG_INFO, "FIRE_TEST lifetime expiry check: activeBoltsAfter2s=%d",
           projectiles.GetActiveBoltCount());

  // 4. Continuous Live Motion Firing Video (Walk+Fire -> Sprint+Fire -> Jump+Fire -> Hold-Fire at Target 1)
  PlayerState simP = CreateDefaultPlayer();
  simP.position = {1.8f, GetValleyTerrainHeight(1.8f, -12.0f) + 1.0f, -12.0f};
  projectiles.ResetTargets();
  ThirdPersonCameraState simCamSt = CreateThirdPersonCamera(simP, cam);
  simCamSt.distance = 6.2f;
  simCamSt.targetDistance = 6.2f;
  simCamSt.pitch = 0.08f;
  UpdateThirdPersonCamera(simCamSt, cam, simP, 0.0f);

  bool savedSprint = false;
  bool savedJump = false;
  int videoIdx = 0;
  int shotsFired = 0;
  for (int step = 0; step < 190; ++step) {
    const float t = step * kSimDt;
    PlayerInput in;
    if (t >= 0.15f && t < 2.8f) in.forward = 1.0f;
    if (t >= 1.0f && t < 2.3f) in.sprint = true;
    if (step == 112) in.jumpPressed = true;

    UpdatePlayerMovementWithInput(simP, simCamSt.yaw, in, kSimDt);
    environment.ResolvePlayerCollision(simP, 0.55f, 1.0f);
    character.UpdateAnimation(simP, kSimDt);

    // Hold LMB fire in bursts during walk, sprint, and jump!
    if ((step >= 20 && step <= 52) || (step >= 72 && step <= 104) || (step >= 116 && step <= 165)) {
      if (projectiles.TryFire(cam, simP, character, weapon, environment, &simCamSt)) {
        ++shotsFired;
      }
    }

    weapon.UpdateFeedback(kSimDt, simP.isAiming, 12.0f);
    projectiles.Update(kSimDt, character, simP, weapon, environment);
    UpdateThirdPersonCamera(simCamSt, cam, simP, kSimDt);

    if (!savedSprint && std::string(character.GetStateName()) == "Run" && step == 75) {
      saveShot(std::filesystem::path(outDir) / "phase_f2_4_fire_sprint.png", cam, simP, true);
      savedSprint = true;
    }
    if (!savedJump && std::string(character.GetStateName()) == "Jump" && step == 118) {
      saveShot(std::filesystem::path(outDir) / "phase_f2_5_fire_jump.png", cam, simP, true);
      savedJump = true;
    }

    if ((step % 2) == 0) {
      char fn[64];
      std::snprintf(fn, sizeof(fn), "fire_%04d.png", videoIdx++);
      saveShot(framesDir / fn, cam, simP, false);
    }
  }
  TraceLog(LOG_INFO, "FIRE_TEST motion pass: shotsFired=%d frames=%d", shotsFired, videoIdx);

  // 5. Performance Benchmark with active bolts, targets & FX
  projectiles.TryFire(cam, simP, character, weapon, environment, &simCamSt);
  const double t0 = GetTime();
  constexpr int kBenchFrames = 30;
  for (int i = 0; i < kBenchFrames; ++i) {
    weapon.UpdateFeedback(kSimDt, simP.isAiming, 12.0f);
    projectiles.Update(kSimDt, character, simP, weapon, environment);
    character.UpdateAnimation(simP, kSimDt);
    renderer.RenderFrame(cam, terrain, environment, simP, obstaclePosition, false,
                         &character, &weapon, &projectiles);
  }
  const double elapsedMs = (GetTime() - t0) * 1000.0;
  TraceLog(LOG_INFO,
           "BENCHMARK: %d frames in %.2f ms (avg %.2f ms/frame, %.1f FPS) | "
           "Character+Weapon+Projectiles+Targets",
           kBenchFrames, elapsedMs, elapsedMs / kBenchFrames,
           (elapsedMs > 0.0) ? (kBenchFrames * 1000.0 / elapsedMs) : 0.0);
  return 0;
}

int RunF21Tests(const char *outDir, Renderer &renderer,
                const TerrainSystem &terrain,
                const EnvironmentSystem &environment,
                PlayerCharacter &character, PrimaryWeapon &weapon,
                ProjectileSystem &projectiles, const WeaponConfig &weaponCfg,
                Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);
  const std::filesystem::path framesDir =
      std::filesystem::path(outDir) / "f21_frames";
  std::filesystem::create_directories(framesDir);
  constexpr float kSimDt = 1.0f / 60.0f;

  auto saveShot = [&](const std::filesystem::path &path, const Camera3D &cam,
                      const PlayerState &p, bool dbg = true) {
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition, dbg,
                         &character, &weapon, &projectiles);
    renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition, dbg,
                         &character, &weapon, &projectiles);
    Image shot = LoadImageFromScreen();
    ExportImage(shot, path.string().c_str());
    UnloadImage(shot);
  };

  PlayerState p = CreateDefaultPlayer();
  p.position = {-2.2f, GetValleyTerrainHeight(-2.2f, -15.5f) + 1.0f, -15.5f};
  Camera3D cam = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(p, cam);
  camState.adsDistance = weaponCfg.adsDistance;
  camState.adsShoulderOffset = weaponCfg.adsShoulderOffset;
  camState.adsFov = weaponCfg.adsFov;
  camState.adsTransitionSpeed = weaponCfg.adsTransitionSpeed;

  // Point camera straight toward Target 0
  const Vector3 tgt0 = projectiles.GetTargets()[0].corePos;
  const Vector3 toTgt = Vector3Subtract(tgt0, p.position);
  camState.yaw = std::atan2(toTgt.x, toTgt.z) + 0.06f;
  camState.pitch = 0.04f;
  p.yaw = camState.yaw;
  p.targetYaw = camState.yaw;
  for (int i = 0; i < 20; ++i) {
    character.UpdateAnimation(p, kSimDt);
    weapon.UpdateFeedback(kSimDt, false, weaponCfg.adsTransitionSpeed);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  }
  const float normalFov = cam.fovy;
  const float normalCamDist = Vector3Distance(cam.position, p.position);
  saveShot(std::filesystem::path(outDir) / "phase_f21_1_normal_carry.png", cam, p, true);

  // 1b. Hip-fire recoil test (without holding RMB) -> verify peak kick, visual shot, and recovery
  projectiles.TryFire(cam, p, character, weapon, environment, &camState);
  weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
  character.UpdateAnimation(p, kSimDt);
  UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  const float hipPeakRecoil = weapon.recoilOffset;
  const float hipPeakPitch = weapon.recoilPitch;
  saveShot(std::filesystem::path(outDir) / "phase_f21_6_hipfire_recoil.png", cam, p, true);

  Camera3D sideHipCam = cam;
  sideHipCam.fovy = 40.0f;
  sideHipCam.target = {p.position.x, p.position.y + 0.15f, p.position.z};
  sideHipCam.position = {p.position.x + 1.9f, p.position.y + 0.35f, p.position.z - 0.8f};
  saveShot(std::filesystem::path(outDir) / "phase_f21_7_hipfire_side.png", sideHipCam, p, false);

  for (int i = 0; i < 35; ++i) {
    weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
    projectiles.Update(kSimDt, character, p, weapon, environment);
    character.UpdateAnimation(p, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  }
  TraceLog(LOG_INFO,
           "F21_TEST hipfire recoil: peakBack=%.4fm peakPitch=%.4frad | afterRecoveryBack=%.5fm pitch=%.5f",
           hipPeakRecoil, hipPeakPitch, weapon.recoilOffset, weapon.recoilPitch);

  // 2. Hold Right Mouse Button -> Enter ADS, raise rifle, zoom camera & narrow FOV
  for (int i = 0; i < 28; ++i) {
    PlayerInput in;
    in.aimHeld = true;
    UpdatePlayerMovementWithInput(p, camState.yaw, in, kSimDt);
    character.UpdateAnimation(p, kSimDt);
    weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  }
  const float adsFov = cam.fovy;
  const float adsCamDist = Vector3Distance(cam.position, p.position);
  TraceLog(LOG_INFO,
           "F21_TEST ADS enter: state=%s fov=%.1f->%.1f dist=%.2f->%.2f adsBlend=%.2f",
           character.GetStateName(), normalFov, adsFov, normalCamDist, adsCamDist,
           camState.adsBlend);
  saveShot(std::filesystem::path(outDir) / "phase_f21_3_ads_camera.png", cam, p, true);

  // 3/4 side-front closeup of Commander Apex physically holding rifle in ADS sight pose
  Camera3D closeAdsCam = cam;
  closeAdsCam.fovy = 42.0f;
  closeAdsCam.target = {p.position.x, p.position.y + 0.25f, p.position.z - 0.15f};
  closeAdsCam.position = {p.position.x - 1.35f, p.position.y + 0.45f, p.position.z - 1.25f};
  saveShot(std::filesystem::path(outDir) / "phase_f21_2_ads_weapon_pose.png", closeAdsCam, p, false);

  // 3. Fire burst while in ADS -> capture visible recoil kick + muzzle flash + bolt + recovery
  projectiles.TryFire(cam, p, character, weapon, environment, &camState);
  weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
  character.UpdateAnimation(p, kSimDt);
  UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  const float peakRecoil = weapon.recoilOffset;
  const float peakPitch = weapon.recoilPitch;
  saveShot(std::filesystem::path(outDir) / "phase_f21_4_firing_recoil.png", cam, p, true);

  // Step 35 frames without firing -> verify recoil recovers cleanly to ~0
  for (int i = 0; i < 35; ++i) {
    weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
    projectiles.Update(kSimDt, character, p, weapon, environment);
    character.UpdateAnimation(p, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  }
  TraceLog(LOG_INFO,
           "F21_TEST recoil: peakBack=%.4fm peakPitch=%.4frad | afterRecoveryBack=%.5fm pitch=%.5f | hits=%d",
           peakRecoil, peakPitch, weapon.recoilOffset, weapon.recoilPitch, projectiles.GetTotalHits());

  // 4. Walk while aiming -> verify AimWalk + capture screenshot
  for (int i = 0; i < 24; ++i) {
    PlayerInput in;
    in.forward = 1.0f;
    in.aimHeld = true;
    UpdatePlayerMovementWithInput(p, camState.yaw, in, kSimDt);
    environment.ResolvePlayerCollision(p, 0.55f, 1.0f);
    character.UpdateAnimation(p, kSimDt);
    weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  }
  TraceLog(LOG_INFO, "F21_TEST AimWalk: state=%s isAiming=%d speed=%.2f",
           character.GetStateName(), p.isAiming ? 1 : 0,
           std::sqrt(p.velocity.x * p.velocity.x + p.velocity.z * p.velocity.z));
  saveShot(std::filesystem::path(outDir) / "phase_f21_5_ads_walk.png", cam, p, true);

  // 5. Continuous 4.0s live motion pass: Normal -> Hold RMB ADS -> Fire -> AimWalk -> Sprint exits ADS -> Jump while aiming -> Release
  PlayerState simP = CreateDefaultPlayer();
  simP.position = {-2.2f, GetValleyTerrainHeight(-2.2f, -14.0f) + 1.0f, -14.0f};
  projectiles.ResetTargets();
  ThirdPersonCameraState simCam = CreateThirdPersonCamera(simP, cam);
  simCam.adsDistance = weaponCfg.adsDistance;
  simCam.adsShoulderOffset = weaponCfg.adsShoulderOffset;
  simCam.adsFov = weaponCfg.adsFov;
  simCam.adsTransitionSpeed = weaponCfg.adsTransitionSpeed;
  simCam.yaw = std::atan2(tgt0.x - simP.position.x, tgt0.z - simP.position.z) + 0.06f;
  simCam.pitch = 0.04f;
  simP.yaw = simCam.yaw;
  simP.targetYaw = simCam.yaw;
  UpdateThirdPersonCamera(simCam, cam, simP, 0.0f);

  bool sprintExitedAds = false;
  bool jumpedWhileAiming = false;
  int videoIdx = 0;
  for (int step = 0; step < 240; ++step) {
    const float t = step * kSimDt;
    PlayerInput in;
    if (t >= 0.35f && t < 3.45f) in.aimHeld = true;
    if (t >= 1.25f && t < 2.00f) in.forward = 1.0f;                 // AimWalk
    if (t >= 2.00f && t < 2.65f) { in.forward = 1.0f; in.sprint = true; } // Sprint while holding RMB -> exits ADS
    if (step == 175) { in.jumpPressed = true; }                     // Jump while aiming!

    UpdatePlayerMovementWithInput(simP, simCam.yaw, in, kSimDt);
    environment.ResolvePlayerCollision(simP, 0.55f, 1.0f);
    character.UpdateAnimation(simP, kSimDt);

    if (t >= 2.15f && t < 2.50f && !simP.isAiming && simP.isSprinting) {
      sprintExitedAds = true;
    }
    if (step >= 176 && step <= 185 && !simP.isGrounded && simP.isAiming) {
      jumpedWhileAiming = true;
    }

    if ((step >= 40 && step <= 70) || (step >= 90 && step <= 115) || (step >= 178 && step <= 198)) {
      projectiles.TryFire(cam, simP, character, weapon, environment, &simCam);
    }
    weapon.UpdateFeedback(kSimDt, simP.isAiming, weaponCfg.adsTransitionSpeed);
    projectiles.Update(kSimDt, character, simP, weapon, environment);
    UpdateThirdPersonCamera(simCam, cam, simP, kSimDt);

    if ((step % 2) == 0) {
      char fn[64];
      std::snprintf(fn, sizeof(fn), "f21_%04d.png", videoIdx++);
      saveShot(framesDir / fn, cam, simP, false);
    }
  }
  TraceLog(LOG_INFO,
           "F21_TEST motion pass: sprintExitedAds=%d jumpedWhileAiming=%d finalFov=%.1f frames=%d",
           sprintExitedAds ? 1 : 0, jumpedWhileAiming ? 1 : 0, cam.fovy, videoIdx);
  return 0;
}

int RunPhaseGTests(const char *outDir, Renderer &renderer,
                   const TerrainSystem &terrain,
                   const EnvironmentSystem &environment,
                   PlayerCharacter &character, PrimaryWeapon &weapon,
                   ProjectileSystem &projectiles, const WeaponConfig &weaponCfg,
                   XenoraPredator &predator, Vector3 obstaclePosition) {
  std::filesystem::create_directories(outDir);
  const std::filesystem::path framesDir = std::filesystem::path(outDir) / "g_frames";
  std::filesystem::create_directories(framesDir);

  constexpr float kSimDt = 1.0f / 60.0f;
  auto saveShot = [&](const std::filesystem::path &path, const Camera3D &c,
                      const PlayerState &p, bool dbg) {
    renderer.RenderFrame(c, terrain, environment, p, obstaclePosition, dbg,
                         &character, &weapon, &projectiles, &predator);
    renderer.RenderFrame(c, terrain, environment, p, obstaclePosition, dbg,
                         &character, &weapon, &projectiles, &predator);
    Image shot = LoadImageFromScreen();
    ExportImage(shot, path.string().c_str());
    UnloadImage(shot);
  };

  // 1. Spawn Predator in Forgotten Valley & verify Idle + Patrol
  const Vector3 predSpawn = {4.5f, 0.0f, -26.5f};
  predator.Spawn(predSpawn, environment);
  PlayerState p = CreateDefaultPlayer();
  Camera3D cam = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(p, cam);
  camState.adsDistance = weaponCfg.adsDistance;
  camState.adsShoulderOffset = weaponCfg.adsShoulderOffset;
  camState.adsFov = weaponCfg.adsFov;
  camState.adsTransitionSpeed = weaponCfg.adsTransitionSpeed;

  for (int i = 0; i < 15; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
    character.UpdateAnimation(p, kSimDt);
    weapon.UpdateFeedback(kSimDt, false, weaponCfg.adsTransitionSpeed);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  }
  const bool spawnedOk = predator.IsAlive() && predator.GetAIState() == PredatorAIState::Idle;
  Camera3D idleCloseCam = {};
  idleCloseCam.fovy = 42.0f;
  idleCloseCam.up = {0.0f, 1.0f, 0.0f};
  idleCloseCam.projection = CAMERA_PERSPECTIVE;
  idleCloseCam.target = {predator.GetPosition().x, predator.GetPosition().y + 1.05f, predator.GetPosition().z};
  idleCloseCam.position = {predator.GetPosition().x - 2.6f, predator.GetPosition().y + 1.55f, predator.GetPosition().z + 3.2f};
  saveShot(std::filesystem::path(outDir) / "phase_g_1_idle.png", idleCloseCam, p, false);

  // Advance until Patrol activates
  bool patrolled = false;
  for (int i = 0; i < 130; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
    if (predator.GetAIState() == PredatorAIState::Patrol) patrolled = true;
  }
  Camera3D patrolCam = idleCloseCam;
  patrolCam.target = {predator.GetPosition().x, predator.GetPosition().y + 1.05f, predator.GetPosition().z};
  patrolCam.position = {predator.GetPosition().x - 3.2f, predator.GetPosition().y + 1.65f, predator.GetPosition().z + 3.6f};
  saveShot(std::filesystem::path(outDir) / "phase_g_2_stalking.png", patrolCam, p, false);

  // 2. Move player into detection range -> verify Alert (Roar) -> Chase
  p.position = {predator.GetPosition().x, GetValleyTerrainHeight(predator.GetPosition().x, predator.GetPosition().z + 15.0f) + 1.0f, predator.GetPosition().z + 15.0f};
  camState.yaw = PI;
  p.yaw = PI;
  p.targetYaw = PI;
  bool detected = false;
  for (int i = 0; i < 30; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
    character.UpdateAnimation(p, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    if (predator.GetAIState() == PredatorAIState::Alert && !detected) {
      detected = true;
      saveShot(std::filesystem::path(outDir) / "phase_g_3_alert.png", cam, p, true);
    }
  }

  // Advance into Chase
  bool chased = false;
  for (int i = 0; i < 90; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
    character.UpdateAnimation(p, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    if (predator.GetAIState() == PredatorAIState::Chase) chased = true;
    if (i == 70) {
      saveShot(std::filesystem::path(outDir) / "phase_g_4_chase.png", cam, p, true);
    }
  }

  // 3. Let Predator reach attack range & strike -> verify Attack + Player Health decreases
  const float hpBefore = p.health;
  bool attacked = false;
  for (int i = 0; i < 160; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
    character.UpdateAnimation(p, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    if (predator.GetAIState() == PredatorAIState::Attack && !attacked) {
      attacked = true;
      // Step to strike frame (~0.45s into attack)
      for (int k = 0; k < 28; ++k) {
        predator.Update(kSimDt, p, environment, cam, nullptr);
      }
      saveShot(std::filesystem::path(outDir) / "phase_g_5_attack.png", cam, p, true);
      break;
    }
  }
  const float hpAfter = p.health;

  // 4. Test Investigate (sprint away > 32m from predator & verify Investigate state)
  p.position = {predator.GetPosition().x + 2.0f,
                GetValleyTerrainHeight(predator.GetPosition().x + 2.0f,
                                       predator.GetPosition().z + 36.0f) + 1.0f,
                predator.GetPosition().z + 36.0f};
  bool investigated = false;
  for (int i = 0; i < 120; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
    if (predator.GetAIState() == PredatorAIState::Investigate) investigated = true;
  }

  // 4b. Verify movement regression controls (Walk, Sprint, Jump, Slide) + Player Death & Retry
  PlayerState moveP = CreateDefaultPlayer();
  bool walkOk = false, sprintOk = false, jumpOk = false, slideOk = false;
  for (int i = 0; i < 20; ++i) {
    PlayerInput in;
    in.forward = 1.0f;
    UpdatePlayerMovementWithInput(moveP, PI, in, kSimDt);
  }
  walkOk = (std::hypot(moveP.velocity.x, moveP.velocity.z) > 1.8f);
  for (int i = 0; i < 20; ++i) {
    PlayerInput in;
    in.forward = 1.0f;
    in.sprint = true;
    UpdatePlayerMovementWithInput(moveP, PI, in, kSimDt);
  }
  sprintOk = (moveP.isSprinting && std::hypot(moveP.velocity.x, moveP.velocity.z) > 6.0f);
  {
    PlayerInput in;
    in.forward = 1.0f;
    in.sprint = true;
    in.slidePressed = true;
    in.slideHeld = true;
    UpdatePlayerMovementWithInput(moveP, PI, in, kSimDt);
    slideOk = moveP.isSliding;
  }
  moveP = CreateDefaultPlayer();
  {
    PlayerInput in;
    in.jumpPressed = true;
    UpdatePlayerMovementWithInput(moveP, PI, in, kSimDt);
    UpdatePlayerMovementWithInput(moveP, PI, PlayerInput{}, kSimDt);
    jumpOk = (!moveP.isGrounded && moveP.velocity.y > 4.0f);
  }

  // Verify player death state + health clamp >= 0
  p = CreateDefaultPlayer();
  p.health = 10.0f;
  predator.Spawn({0.0f, 0.0f, -2.0f}, environment);
  for (int i = 0; i < 160 && !p.isDead; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
  }
  const bool playerDeadOk = (p.isDead && p.health == 0.0f);

  // 5. Combat test: Hip-fire (LMB only) + ADS (Hold RMB + LMB) against 300 HP Predator -> Death
  predator.Spawn(predSpawn, environment);
  p = CreateDefaultPlayer();
  p.position = {predSpawn.x, GetValleyTerrainHeight(predSpawn.x, predSpawn.z + 11.5f) + 1.0f, predSpawn.z + 11.5f};
  camState = CreateThirdPersonCamera(p, cam);
  camState.adsDistance = weaponCfg.adsDistance;
  camState.adsShoulderOffset = weaponCfg.adsShoulderOffset;
  camState.adsFov = weaponCfg.adsFov;
  camState.adsTransitionSpeed = weaponCfg.adsTransitionSpeed;
  {
    const Vector3 toPredInit = Vector3Subtract(predator.GetCenterPosition(), p.position);
    camState.yaw = std::atan2(toPredInit.x, toPredInit.z);
    p.yaw = camState.yaw;
    p.targetYaw = camState.yaw;
    UpdateThirdPersonCamera(camState, cam, p, 0.0f);
  }

  int videoIdx = 0;
  bool capturedHipShot = false;
  bool capturedAdsShot = false;
  bool hipFireHit = false;
  bool adsHit = false;
  float hipPeakBack = 0.0f;
  float hipPeakPitch = 0.0f;
  float adsPeakBack = 0.0f;
  float adsPeakPitch = 0.0f;
  const double benchT0 = GetTime();
  for (int step = 0; step < 320; ++step) {
    PlayerInput in;
    if (step >= 120) in.aimHeld = true;  // First 120 frames hip-fire, then ADS!
    const Vector3 predCenter = predator.GetCenterPosition();
    const Vector3 toPredFollow = Vector3Subtract(predCenter, camState.followPos);
    const float horizToPred = std::max(0.5f, std::hypot(toPredFollow.x, toPredFollow.z));
    camState.yaw = std::atan2(toPredFollow.x, toPredFollow.z);
    // Align crosshair ray (camState.followPos - cam.position) directly onto predator center
    const float desiredSlope = toPredFollow.y / horizToPred;
    const float desiredCamAngle = -desiredSlope;
    camState.pitch = std::clamp(desiredCamAngle - (p.isAiming ? 0.08f : 0.14f), -0.55f, 0.55f);
    p.yaw = camState.yaw;
    p.targetYaw = camState.yaw;

    UpdatePlayerMovementWithInput(p, camState.yaw, in, kSimDt);
    environment.ResolvePlayerCollision(p, 0.55f, 1.0f);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    character.UpdateAnimation(p, kSimDt);

    if (predator.IsAlive() && step >= 10 && (step % 12 == 0)) {
      projectiles.TryFire(cam, p, character, weapon, environment, &camState, &predator);
    }
    const int prevHits = predator.GetHitsTaken();
    weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
    if (!p.isAiming) {
      hipPeakBack = std::max(hipPeakBack, weapon.recoilOffset);
      hipPeakPitch = std::max(hipPeakPitch, weapon.recoilPitch);
    } else {
      adsPeakBack = std::max(adsPeakBack, weapon.recoilOffset);
      adsPeakPitch = std::max(adsPeakPitch, weapon.recoilPitch);
    }
    projectiles.Update(kSimDt, character, p, weapon, environment, &predator, &cam, nullptr);
    if (predator.GetHitsTaken() > prevHits) {
      if (p.isAiming) adsHit = true;
      else hipFireHit = true;
      if (!capturedHipShot && !p.isAiming) {
        capturedHipShot = true;
        saveShot(std::filesystem::path(outDir) / "phase_g_hipfire_recoil.png", cam, p, true);
      } else if (!capturedAdsShot && p.isAiming) {
        capturedAdsShot = true;
        saveShot(std::filesystem::path(outDir) / "phase_g_6_combat_hit.png", cam, p, true);
      }
    }
    predator.Update(kSimDt, p, environment, cam, nullptr);

    if ((step % 3) == 0) {
      char fn[64];
      std::snprintf(fn, sizeof(fn), "g_%04d.png", videoIdx++);
      saveShot(framesDir / fn, cam, p, false);
    }
  }
  const double benchMs = (GetTime() - benchT0) * 1000.0;
  saveShot(std::filesystem::path(outDir) / "phase_g_7_death.png", cam, p, true);

  // Confirm dead predator does not attack after death
  const int attacksAtDeath = predator.GetAttacksLanded();
  p.position = predator.GetPosition();
  for (int i = 0; i < 60; ++i) {
    predator.Update(kSimDt, p, environment, cam, nullptr);
  }
  const bool deadNoAttack = (predator.GetAttacksLanded() == attacksAtDeath);

  TraceLog(LOG_INFO,
           "PHASE_G_TEST spawn=%d patrol=%d detect=%d chase=%d attack=%d hp=%.0f->%.0f investigate=%d playerDead=%d walk=%d sprint=%d jump=%d slide=%d hipRecoil=%.3fm/%.3frad adsRecoil=%.3fm/%.3frad hipHit=%d adsHit=%d dead=%d deadNoAtk=%d predHp=%.0f perfMs=%.1f frames=%d",
           spawnedOk ? 1 : 0, patrolled ? 1 : 0, detected ? 1 : 0, chased ? 1 : 0,
           attacked ? 1 : 0, hpBefore, hpAfter, investigated ? 1 : 0,
           playerDeadOk ? 1 : 0, walkOk ? 1 : 0, sprintOk ? 1 : 0,
           jumpOk ? 1 : 0, slideOk ? 1 : 0,
           hipPeakBack, hipPeakPitch, adsPeakBack, adsPeakPitch,
           hipFireHit ? 1 : 0, adsHit ? 1 : 0, !predator.IsAlive() ? 1 : 0,
           deadNoAttack ? 1 : 0, predator.GetHealth(), benchMs, videoIdx);
  return 0;
}

int RunDamageNumberTests(Renderer &renderer, const TerrainSystem &terrain,
                         const EnvironmentSystem &environment,
                         PlayerCharacter &character, PrimaryWeapon &weapon,
                         ProjectileSystem &projectiles,
                         const WeaponConfig &weaponCfg,
                         XenoraPredator &predator, Vector3 obstaclePosition) {
  constexpr float kSimDt = 1.0f / 60.0f;
  const Vector3 predSpawn = {4.5f, 0.0f, -26.5f};
  predator.Spawn(predSpawn, environment);

  PlayerState p = CreateDefaultPlayer();
  p.position = {predSpawn.x, GetValleyTerrainHeight(predSpawn.x, predSpawn.z + 10.5f) + 1.0f,
                predSpawn.z + 10.5f};
  Camera3D cam = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(p, cam);
  camState.adsDistance = weaponCfg.adsDistance;
  camState.adsShoulderOffset = weaponCfg.adsShoulderOffset;
  camState.adsFov = weaponCfg.adsFov;
  camState.adsTransitionSpeed = weaponCfg.adsTransitionSpeed;

  // 1. Miss shot (aim into sky) -> 0 damage numbers
  camState.yaw = 0.0f;
  camState.pitch = -0.45f;
  p.yaw = camState.yaw;
  p.targetYaw = camState.yaw;
  UpdateThirdPersonCamera(camState, cam, p, 0.0f);
  character.UpdateAnimation(p, kSimDt);
  projectiles.TryFire(cam, p, character, weapon, environment, &camState, &predator);
  for (int i = 0; i < 20; ++i) {
    weapon.UpdateFeedback(kSimDt, false, weaponCfg.adsTransitionSpeed);
    projectiles.Update(kSimDt, character, p, weapon, environment, &predator, &cam, nullptr);
  }
  const int missNums = projectiles.GetActiveDamageNumberCount();

  // 2. Single ADS hit -> 1 damage number, Predator HP 300 -> 280
  const float hpStart = predator.GetHealth();
  int singleNums = 0;
  for (int step = 0; step < 30; ++step) {
    PlayerInput in;
    in.aimHeld = true;
    const Vector3 predCenter = predator.GetCenterPosition();
    const Vector3 toPred = Vector3Subtract(predCenter, camState.followPos);
    const float hDist = std::max(0.5f, std::hypot(toPred.x, toPred.z));
    camState.yaw = std::atan2(toPred.x, toPred.z);
    camState.pitch = std::clamp(-(toPred.y / hDist) - 0.08f, -0.55f, 0.55f);
    p.yaw = camState.yaw;
    p.targetYaw = camState.yaw;
    UpdatePlayerMovementWithInput(p, camState.yaw, in, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    character.UpdateAnimation(p, kSimDt);
    if (step == 12) {
      projectiles.TryFire(cam, p, character, weapon, environment, &camState, &predator);
    }
    weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
    projectiles.Update(kSimDt, character, p, weapon, environment, &predator, &cam, nullptr);
    singleNums = std::max(singleNums, projectiles.GetActiveDamageNumberCount());
  }
  const float hpAfterSingle = predator.GetHealth();

  // 3. Repeated hits -> multiple simultaneous numbers & Predator elimination (0 HP)
  int peakMultiNums = 0;
  for (int step = 0; step < 260; ++step) {
    PlayerInput in;
    in.aimHeld = true;
    const Vector3 predCenter = predator.GetCenterPosition();
    const Vector3 toPred = Vector3Subtract(predCenter, camState.followPos);
    const float hDist = std::max(0.5f, std::hypot(toPred.x, toPred.z));
    camState.yaw = std::atan2(toPred.x, toPred.z);
    camState.pitch = std::clamp(-(toPred.y / hDist) - 0.08f, -0.55f, 0.55f);
    p.yaw = camState.yaw;
    p.targetYaw = camState.yaw;
    UpdatePlayerMovementWithInput(p, camState.yaw, in, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    character.UpdateAnimation(p, kSimDt);
    if (predator.IsAlive() && (step % 10 == 0)) {
      projectiles.TryFire(cam, p, character, weapon, environment, &camState, &predator);
    }
    weapon.UpdateFeedback(kSimDt, p.isAiming, weaponCfg.adsTransitionSpeed);
    projectiles.Update(kSimDt, character, p, weapon, environment, &predator, &cam, nullptr);
    peakMultiNums = std::max(peakMultiNums, projectiles.GetActiveDamageNumberCount());
    predator.Update(kSimDt, p, environment, cam, nullptr);
    if (step == 60) {
      renderer.RenderFrame(cam, terrain, environment, p, obstaclePosition, false,
                           &character, &weapon, &projectiles, &predator);
    }
  }

  // 4. Advance 60 frames (1.0s) -> confirm all expired numbers clean up to 0
  for (int i = 0; i < 60; ++i) {
    projectiles.Update(kSimDt, character, p, weapon, environment, &predator, &cam, nullptr);
  }
  const int afterExpireNums = projectiles.GetActiveDamageNumberCount();

  TraceLog(LOG_INFO,
           "DMG_NUM_TEST missNums=%d singleNums=%d hp=%.0f->%.0f peakMultiNums=%d predDead=%d predHp=%.0f afterExpireNums=%d",
           missNums, singleNums, hpStart, hpAfterSingle, peakMultiNums,
           !predator.IsAlive() ? 1 : 0, predator.GetHealth(), afterExpireNums);
  return 0;
}

int RunPhaseHTests(const TerrainSystem &terrain,
                   const EnvironmentSystem &environment,
                   PlayerCharacter &character, PrimaryWeapon &weapon,
                   ProjectileSystem &projectiles, const WeaponConfig &weaponCfg,
                   XenoraPredator &predator) {
  (void)terrain;
  constexpr float kSimDt = 1.0f / 60.0f;
  const Vector3 predSpawn = {4.5f, 0.0f, -26.5f};
  predator.Spawn(predSpawn, environment);

  PlayerState p = CreateDefaultPlayer();
  p.position = {predSpawn.x, GetValleyTerrainHeight(predSpawn.x, predSpawn.z + 2.2f) + 1.0f,
                predSpawn.z + 2.2f};
  Camera3D cam = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(p, cam);
  camState.adsDistance = weaponCfg.adsDistance;
  camState.adsShoulderOffset = weaponCfg.adsShoulderOffset;
  camState.adsFov = weaponCfg.adsFov;
  camState.adsTransitionSpeed = weaponCfg.adsTransitionSpeed;
  p.yaw = PI;
  p.targetYaw = PI;
  camState.yaw = PI;
  UpdateThirdPersonCamera(camState, cam, p, 0.0f);

  // 1. Rifle -> Sword -> Rifle switching
  const bool startRifle = (p.equippedWeapon == EquippedWeapon::Rifle);
  p.equippedWeapon = EquippedWeapon::Sword;
  const bool switchedSword = (p.equippedWeapon == EquippedWeapon::Sword);

  // 2. Light melee attack (32 dmg) + cooldown enforcement
  const float hpBeforeLight = predator.GetHealth();
  const bool lightStarted =
      projectiles.TryMeleeAttack(p, character, weapon, cam, &camState, nullptr, false);
  const bool cooldownBlocked =
      !projectiles.TryMeleeAttack(p, character, weapon, cam, &camState, nullptr, false);
  for (int i = 0; i < 32; ++i) {
    character.UpdateAnimation(p, kSimDt);
    projectiles.UpdateMelee(kSimDt, p, weapon, &predator, cam, &camState, nullptr);
  }
  const float hpAfterLight = predator.GetHealth();

  // 3. Heavy melee attack (65 dmg)
  for (int i = 0; i < 40; ++i) {
    projectiles.UpdateMelee(kSimDt, p, weapon, &predator, cam, &camState, nullptr);
  }
  const bool heavyStarted =
      projectiles.TryMeleeAttack(p, character, weapon, cam, &camState, nullptr, true);
  for (int i = 0; i < 50; ++i) {
    character.UpdateAnimation(p, kSimDt);
    projectiles.UpdateMelee(kSimDt, p, weapon, &predator, cam, &camState, nullptr);
  }
  const float hpAfterHeavy = predator.GetHealth();

  // 4. Switch back to Rifle & defeat Predator + verify Sword Ultimate & Enemy Variety
  p.equippedWeapon = EquippedWeapon::Sword;
  predator.Spawn({predSpawn.x, 0.0f, predSpawn.z}, environment, EnemyType::Brute);
  p.position = {predSpawn.x, GetValleyTerrainHeight(predSpawn.x, predSpawn.z + 2.5f) + 1.0f,
                predSpawn.z + 2.5f};
  const float hpBeforeUlt = predator.GetHealth();
  const bool ultStarted =
      projectiles.TryUltimateAttack(p, character, weapon, cam, &camState, nullptr);
  for (int i = 0; i < 85; ++i) {
    character.UpdateAnimation(p, kSimDt);
    projectiles.UpdateMelee(kSimDt, p, weapon, &predator, cam, &camState, nullptr);
  }
  const float hpAfterUlt = predator.GetHealth();

  p.equippedWeapon = EquippedWeapon::Rifle;
  const bool backToRifle = (p.equippedWeapon == EquippedWeapon::Rifle);
  predator.Spawn(predSpawn, environment, EnemyType::Crawler);
  const float crawlerHp = predator.GetMaxHealth();
  predator.Spawn(predSpawn, environment, EnemyType::Sentinel);
  const float sentinelHp = predator.GetMaxHealth();
  p.position = {predSpawn.x, GetValleyTerrainHeight(predSpawn.x, predSpawn.z + 9.5f) + 1.0f,
                predSpawn.z + 9.5f};
  for (int step = 0; step < 220 && predator.IsAlive(); ++step) {
    const Vector3 predCenter = predator.GetCenterPosition();
    const Vector3 toPred = Vector3Subtract(predCenter, camState.followPos);
    const float hDist = std::max(0.5f, std::hypot(toPred.x, toPred.z));
    camState.yaw = std::atan2(toPred.x, toPred.z);
    camState.pitch = std::clamp(-(toPred.y / hDist) - 0.10f, -0.55f, 0.55f);
    p.yaw = camState.yaw;
    p.targetYaw = camState.yaw;
    UpdatePlayerMovementWithInput(p, camState.yaw, PlayerInput{}, kSimDt);
    UpdateThirdPersonCamera(camState, cam, p, kSimDt);
    character.UpdateAnimation(p, kSimDt);
    if ((step % 10) == 0) {
      projectiles.TryFire(cam, p, character, weapon, environment, &camState, &predator);
    }
    weapon.UpdateFeedback(kSimDt, false, weaponCfg.adsTransitionSpeed);
    projectiles.Update(kSimDt, character, p, weapon, environment, &predator, &cam, nullptr);
  }

  TraceLog(LOG_INFO,
           "PHASE_H_TEST swordLoaded=%d switch=%d/%d/%d light=%d cdBlock=%d hp=%.0f->%.0f->%.0f heavy=%d ult=%d ultHp=%.0f->%.0f types=%.0f/%.0f predDead=%d",
           weapon.swordLoaded ? 1 : 0, startRifle ? 1 : 0, switchedSword ? 1 : 0,
           backToRifle ? 1 : 0, lightStarted ? 1 : 0, cooldownBlocked ? 1 : 0,
           hpBeforeLight, hpAfterLight, hpAfterHeavy, heavyStarted ? 1 : 0,
           ultStarted ? 1 : 0, hpBeforeUlt, hpAfterUlt, crawlerHp, sentinelHp,
           !predator.IsAlive() ? 1 : 0);
  return 0;
}

} // namespace

int main(int argc, char *argv[]) {
  const bool captureMode =
      (argc >= 3 && std::string(argv[1]) == "--capture-shots");
  const bool captureCharMode =
      (argc >= 3 && std::string(argv[1]) == "--capture-char-shots");
  const bool captureLocoMode =
      (argc >= 3 && std::string(argv[1]) == "--capture-locomotion-tests");
  const bool captureWeaponMode =
      (argc >= 3 && std::string(argv[1]) == "--capture-weapon-shots");
  const bool captureSlideMode =
      (argc >= 3 && std::string(argv[1]) == "--capture-slide-test");
  const bool captureFiringMode =
      (argc >= 3 && std::string(argv[1]) == "--capture-firing-tests");
  const bool captureF21Mode =
      (argc >= 3 && std::string(argv[1]) == "--capture-f21-tests");
  const bool capturePhaseGMode =
      (argc >= 3 && std::string(argv[1]) == "--capture-phase-g-tests");
  const bool testDmgNumsMode =
      (argc >= 2 && std::string(argv[1]) == "--test-damage-numbers");
  const bool testPhaseHMode =
      (argc >= 2 && std::string(argv[1]) == "--test-phase-h");
  const bool anyCaptureMode = captureMode || captureCharMode || captureLocoMode ||
                              captureWeaponMode || captureSlideMode ||
                              captureFiringMode || captureF21Mode ||
                              capturePhaseGMode || testDmgNumsMode ||
                              testPhaseHMode;

  const int screenWidth = 1000;
  const int screenHeight = 650;

  const GraphicsSettings graphics = LoadGraphicsSettings("config/graphics.cfg");
  unsigned int windowFlags = 0;
  if (graphics.msaa4x) {
    windowFlags |= FLAG_MSAA_4X_HINT;
  }
  const Vector3 obstaclePosition = {4.0f, 1.0f, 0.0f};
  if (anyCaptureMode) {
    windowFlags |= FLAG_WINDOW_HIDDEN;
  }
  if (windowFlags != 0) {
    SetConfigFlags(windowFlags);
  }

  InitWindow(screenWidth, screenHeight, "GestureVerse 3D - The Lost Planet");
  SetTargetFPS(graphics.targetFps);

  Renderer renderer;
  renderer.Init(graphics);

  TerrainSystem terrain;
  terrain.Init(renderer.GetTerrainShader(), graphics);

  EnvironmentSystem environment;
  environment.Init(renderer.GetPropInstancedShader(), graphics);

  PlayerCharacter character;
  const std::string charPath =
      ResolveProjectPath("assets/models/character/commander_apex.glb");
  character.Load(charPath.c_str(), renderer.GetSceneShader());

  PrimaryWeapon weapon;
  const std::string weaponPath =
      ResolveProjectPath("assets/models/weapons/energy_rifle.glb");
  weapon.Load(weaponPath.c_str(), renderer.GetSceneShader(), character);
  const std::string swordPath =
      ResolveProjectPath("assets/models/weapons/energy_sword.glb");
  weapon.LoadSword(swordPath.c_str(), renderer.GetSceneShader());

  const WeaponConfig weaponConfig = LoadWeaponConfig("config/weapon.cfg");
  ProjectileSystem projectiles;
  projectiles.Init(weaponConfig);

  AudioSystem audio;
  audio.Init(anyCaptureMode);

  const std::string predPath =
      ResolveProjectPath("assets/models/enemies/xenora_predator.glb");
  std::vector<XenoraPredator> enemies(4);
  const EnemyType enemyTypes[4] = {
      EnemyType::Predator,
      EnemyType::Crawler,
      EnemyType::Sentinel,
      EnemyType::Brute,
  };
  const Vector3 enemySpawns[4] = {
      {4.5f, 0.0f, -26.5f},
      {-8.5f, 0.0f, -22.0f},
      {10.5f, 0.0f, -34.0f},
      {-2.0f, 0.0f, -44.0f},
  };
  if (!anyCaptureMode) {
    for (int i = 0; i < 4; ++i) {
      enemies[i].Load(predPath.c_str(), renderer.GetSceneShader());
      enemies[i].Spawn(enemySpawns[i], environment, enemyTypes[i]);
    }
  }

  XenoraPredator predator;
  if (anyCaptureMode) {
    predator.Load(predPath.c_str(), renderer.GetSceneShader());
    predator.Spawn({4.5f, 0.0f, -26.5f}, environment);
  }

  if (anyCaptureMode) {
    const int rc =
        testPhaseHMode
            ? RunPhaseHTests(terrain, environment, character, weapon,
                             projectiles, weaponConfig, predator)
            : (testDmgNumsMode
                   ? RunDamageNumberTests(renderer, terrain, environment,
                                          character, weapon, projectiles,
                                          weaponConfig, predator,
                                          obstaclePosition)
            : (capturePhaseGMode
                   ? RunPhaseGTests(argv[2], renderer, terrain, environment,
                                    character, weapon, projectiles, weaponConfig,
                                    predator, obstaclePosition)
            : (captureF21Mode
                   ? RunF21Tests(argv[2], renderer, terrain, environment,
                                 character, weapon, projectiles, weaponConfig,
                                 obstaclePosition)
                   : (captureFiringMode
                          ? RunFiringTests(argv[2], renderer, terrain,
                                           environment, character, weapon,
                                           projectiles, obstaclePosition)
                          : (captureSlideMode
                                 ? RunSlideTest(argv[2], renderer, terrain,
                                                environment, character, weapon,
                                                obstaclePosition)
                                 : (captureWeaponMode
                                        ? RunWeaponCapture(argv[2], renderer,
                                                           terrain, environment,
                                                           character, weapon,
                                                           obstaclePosition)
                                        : (captureLocoMode
                                               ? RunLocomotionTests(
                                                     argv[2], renderer, terrain,
                                                     environment, character,
                                                     weapon, obstaclePosition)
                                               : (captureCharMode
                                                      ? RunCharacterCapture(
                                                            argv[2], renderer,
                                                            terrain,
                                                            environment,
                                                            character, weapon,
                                                            obstaclePosition)
                                                      : RunReviewCapture(
                                                            argv[2], renderer,
                                                            terrain,
                                                            environment,
                                                            character,
                                                            obstaclePosition)))))))));
    predator.Unload();
    audio.Unload();
    projectiles.Unload();
    weapon.Unload();
    character.Unload();
    environment.Unload();
    terrain.Unload();
    renderer.Unload();
    CloseWindow();
    return rc;
  }

  PlayerState player = CreateDefaultPlayer();
  Camera3D camera = {};
  ThirdPersonCameraState camState = CreateThirdPersonCamera(player, camera);
  camState.adsDistance = weaponConfig.adsDistance;
  camState.adsShoulderOffset = weaponConfig.adsShoulderOffset;
  camState.adsFov = weaponConfig.adsFov;
  camState.adsTransitionSpeed = weaponConfig.adsTransitionSpeed;

  LoadoutScreen loadout;
  loadout.Init(player.equippedWeapon);
  bool inLoadout = true;
  EnableCursor();

  bool debugOverlay = false;
  int fireInputGuardFrames = 2;

  GestureReceiver gestureReceiver;
  gestureReceiver.Init(5055);

  CampaignSystem campaign;
  campaign.Init("campaign_save.txt");
  SurvivorSystem survivors;

  auto loadMission = [&](int level) {
    campaign.SetCurrentLevel(level);
    const MissionDefinition &m = campaign.GetCurrentMission();
    for (XenoraPredator &en : enemies) en.Unload();
    enemies.clear();
    enemies.resize(m.enemies.size());
    for (size_t i = 0; i < m.enemies.size(); ++i) {
      enemies[i].Load(ResolveProjectPath("assets/models/enemies/xenora_predator.glb").c_str(),
                      renderer.GetSceneShader());
      enemies[i].Spawn(m.enemies[i].position, environment, m.enemies[i].type);
    }
    survivors.SpawnSurvivors(m.survivorSpawns, environment, m.safeZonePos, m.safeZoneRadius);
    player = CreateDefaultPlayer();
    player.equippedWeapon = loadout.GetSelectedWeapon();
    camState = CreateThirdPersonCamera(player, camera);
    camState.adsDistance = weaponConfig.adsDistance;
    camState.adsShoulderOffset = weaponConfig.adsShoulderOffset;
    camState.adsFov = weaponConfig.adsFov;
    camState.adsTransitionSpeed = weaponConfig.adsTransitionSpeed;
    campaign.screenState = CampaignScreenState::Playing;
    campaign.stateTimer = 0.0f;
    campaign.enemiesDefeated = 0;
    campaign.survivorsRescued = 0;
    campaign.bossIntroShown = false;
    campaign.bossIntroTimer = m.hasBoss ? 3.2f : 0.0f;
  };
  loadMission(campaign.GetCurrentLevel());

  while (!WindowShouldClose()) {
    const double nowTime = GetTime();
    gestureReceiver.Poll(nowTime);
    const GestureCommand &gesture = gestureReceiver.GetCommand();
    const float dt = GetFrameTime();

    if (inLoadout) {
      if (IsCursorHidden()) EnableCursor();
      inLoadout = loadout.Update(dt, player, character);
      if (inLoadout) {
        loadout.Draw(character, weapon, renderer.GetSceneShader());
        continue;
      }
      if (IsWindowFocused()) {
        DisableCursor();
        camState.ignoreMouseDeltaFrames = 2;
        fireInputGuardFrames = 2;
      }
    }

    if (IsKeyPressed(KEY_TAB) && !player.isMeleeAttacking && !player.isDead) {
      inLoadout = true;
      loadout.Init(player.equippedWeapon);
      EnableCursor();
      continue;
    }

    if (IsWindowFocused()) {
      if (!IsCursorHidden()) {
        DisableCursor();
        camState.ignoreMouseDeltaFrames = 2;
        fireInputGuardFrames = 2;
      }
    } else if (IsCursorHidden()) {
      EnableCursor();
    }
    if (fireInputGuardFrames > 0) {
      --fireInputGuardFrames;
    }

    if (IsKeyPressed(KEY_F3)) {
      debugOverlay = !debugOverlay;
    }
    if (!player.isDead && !player.isMeleeAttacking) {
      if (IsKeyPressed(KEY_ONE)) {
        player.equippedWeapon = EquippedWeapon::Rifle;
        player.isAiming = false;
      } else if (IsKeyPressed(KEY_TWO) && weapon.swordLoaded) {
        player.equippedWeapon = EquippedWeapon::Sword;
        player.isAiming = false;
      } else if (IsKeyPressed(KEY_Q) && weapon.swordLoaded) {
        player.equippedWeapon = (player.equippedWeapon == EquippedWeapon::Rifle)
                                    ? EquippedWeapon::Sword
                                    : EquippedWeapon::Rifle;
        player.isAiming = false;
      }
    }
    if (IsKeyPressed(KEY_R) || (player.isDead && IsKeyPressed(KEY_ENTER))) {
      projectiles.ResetTargets();
      if (player.isDead && campaign.screenState == CampaignScreenState::Playing) {
        loadMission(campaign.GetCurrentLevel());
      }
    }

    player.damageFlashTimer = std::max(0.0f, player.damageFlashTimer - dt);
    player.shieldTimer = std::max(0.0f, player.shieldTimer - dt);
    player.isShieldActive = (player.shieldTimer > 0.0f);

    if (!player.isDead) {
      if (gesture.connected) {
        if (gesture.rightOk && std::fabs(gesture.camYaw) > 0.01f) {
          camState.yaw = WrapAnglePi(camState.yaw + gesture.camYaw * 0.65f * dt);
        }
        PlayerInput gIn{};
        if (IsKeyDown(KEY_W)) gIn.forward += 1.0f;
        if (IsKeyDown(KEY_S)) gIn.forward -= 1.0f;
        if (IsKeyDown(KEY_D)) gIn.right += 1.0f;
        if (IsKeyDown(KEY_A)) gIn.right -= 1.0f;
        if (gesture.leftOk) {
          gIn.forward += gesture.moveForward;
        }
        gIn.forward = std::clamp(gIn.forward, -1.0f, 1.0f);
        gIn.right = std::clamp(gIn.right, -1.0f, 1.0f);
        gIn.sprint = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        gIn.aimHeld = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        gIn.jumpPressed = IsKeyPressed(KEY_SPACE) || (gesture.leftOk && gesture.jumpTriggered);
        gIn.slidePressed = IsKeyPressed(KEY_LEFT_CONTROL);
        gIn.slideHeld = IsKeyDown(KEY_LEFT_CONTROL);
        UpdatePlayerMovementWithInput(player, camState.yaw, gIn, dt);
      } else {
        UpdatePlayerMovement(player, camState.yaw, dt);
      }
      environment.ResolvePlayerCollision(player, 0.55f, 1.0f);
    }
    UpdateThirdPersonCamera(camState, camera, player, dt);
    character.UpdateAnimation(player, dt);

    if (!player.isDead && IsWindowFocused() && IsCursorHidden() &&
        fireInputGuardFrames == 0) {
      if (IsKeyPressed(KEY_G)) {
        if (projectiles.TryMissileStrike(camera, player, character, weapon,
                                         environment, &camState, &audio)) {
          player.targetYaw = camState.yaw;
        }
      }
      if (player.equippedWeapon == EquippedWeapon::Rifle) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
          if (projectiles.TryFire(camera, player, character, weapon, environment,
                                  &camState, &predator)) {
            if (!player.isSliding) {
              player.targetYaw = camState.yaw;
            }
          }
        }
      } else {
        if (IsKeyPressed(KEY_F)) {
          if (projectiles.TryUltimateAttack(player, character, weapon, camera,
                                            &camState, &audio)) {
            player.targetYaw = camState.yaw;
          }
        } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
          if (projectiles.TryMeleeAttack(player, character, weapon, camera,
                                         &camState, &audio, false)) {
            player.targetYaw = camState.yaw;
          }
        } else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
          if (projectiles.TryMeleeAttack(player, character, weapon, camera,
                                         &camState, &audio, true)) {
            player.targetYaw = camState.yaw;
          }
        }
      }
    }

    weapon.UpdateFeedback(dt, player.isAiming, weaponConfig.adsTransitionSpeed);
    projectiles.UpdateMelee(dt, player, weapon, nullptr, camera, &camState,
                            &audio, &enemies);
    projectiles.Update(dt, character, player, weapon, environment, nullptr,
                       &camera, &audio, &enemies);
    for (XenoraPredator &en : enemies) {
      en.Update(dt, player, environment, camera, &audio);
      Vector3 sOrigin{}, sDir{};
      if (en.ConsumePendingRangedShot(sOrigin, sDir)) {
        projectiles.SpawnEnemyBolt(sOrigin, sDir);
      }
    }

    int aliveEnemies = 0;
    for (const XenoraPredator &en : enemies) {
      if (en.IsAlive()) ++aliveEnemies;
    }
    campaign.enemiesDefeated = static_cast<int>(enemies.size()) - aliveEnemies;
    const bool canRescue = (aliveEnemies == 0);
    survivors.Update(dt, player, canRescue, IsKeyPressed(KEY_E), campaign.survivorsRescued);

    if (campaign.bossIntroTimer > 0.0f) {
      campaign.bossIntroTimer = std::max(0.0f, campaign.bossIntroTimer - dt);
    }

    if (campaign.screenState == CampaignScreenState::Playing) {
      if (player.isDead) {
        campaign.screenState = CampaignScreenState::MissionFailed;
        campaign.stateTimer = 0.0f;
        audio.PlayUI(GameSoundId::MissionFailed, 0.85f);
        EnableCursor();
      } else if (aliveEnemies == 0 &&
                 campaign.survivorsRescued >= survivors.GetTotalCount()) {
        campaign.screenState = CampaignScreenState::MissionPassed;
        campaign.stateTimer = 0.0f;
        campaign.UnlockNextLevel();
        audio.PlayUI(GameSoundId::MissionPassed, 0.85f);
        EnableCursor();
      }
    }

    if (IsKeyPressed(KEY_M) && campaign.screenState == CampaignScreenState::Playing) {
      campaign.screenState = CampaignScreenState::MissionSelect;
      EnableCursor();
    }

    auto drawExtra3D = [&]() {
      survivors.Draw(static_cast<float>(nowTime));
    };

    auto drawExtra2D = [&]() {
      const int sw = GetScreenWidth();
      const int sh = GetScreenHeight();
      const MissionDefinition &curM = campaign.GetCurrentMission();
      DrawRectangle(16, 16, 430, 86, Color{10, 16, 26, 185});
      DrawText(curM.title.c_str(), 26, 24, 18, Color{90, 235, 255, 255});
      DrawText(TextFormat("Enemies: %d/%d   Survivors: %d/%d",
                          campaign.enemiesDefeated, static_cast<int>(enemies.size()),
                          campaign.survivorsRescued, survivors.GetTotalCount()),
               26, 48, 16, RAYWHITE);
      const float mCd = projectiles.GetMissileCooldown();
      DrawText(mCd > 0.0f ? TextFormat("[G] Missile: %.1fs  |  [M] Missions", mCd)
                          : "[G] Missile: READY  |  [M] Missions",
               26, 72, 15, mCd > 0.0f ? Color{255, 175, 90, 255} : Color{90, 255, 170, 255});

      if (canRescue && survivors.IsNearRescueableSurvivor(player.position)) {
        DrawRectangle(sw / 2 - 170, sh - 120, 340, 36, Color{10, 20, 32, 210});
        DrawText("Press [E] to Carry Survivor", sw / 2 - 135, sh - 110, 20, Color{255, 215, 80, 255});
      } else if (survivors.IsCarryingAny()) {
        DrawRectangle(sw / 2 - 200, sh - 120, 400, 36, Color{10, 28, 22, 210});
        DrawText("Carry Survivor to the Green Safe Zone!", sw / 2 - 180, sh - 110, 18, Color{90, 255, 185, 255});
      }

      if (curM.hasBoss) {
        for (const XenoraPredator &en : enemies) {
          if (en.GetEnemyType() == EnemyType::Boss && en.IsAlive()) {
            const float pct = std::clamp(en.GetHealth() / en.GetMaxHealth(), 0.0f, 1.0f);
            DrawRectangle(sw / 2 - 240, 24, 480, 26, Color{18, 12, 20, 210});
            DrawRectangle(sw / 2 - 236, 28, static_cast<int>(472.0f * pct), 18, Color{225, 45, 95, 255});
            DrawText("XENORA OVERLORD", sw / 2 - 80, 30, 14, WHITE);
          }
        }
        if (campaign.bossIntroTimer > 0.0f) {
          DrawText("BOSS ENCOUNTER: XENORA OVERLORD", sw / 2 - 220, sh / 3, 24, Color{255, 90, 130, 255});
        }
      }

      if (campaign.screenState == CampaignScreenState::MissionPassed) {
        DrawRectangle(0, 0, sw, sh, Color{8, 18, 28, 215});
        DrawText("MISSION PASSED!", sw / 2 - 180, sh / 2 - 110, 42, Color{80, 255, 190, 255});
        DrawText(curM.title.c_str(), sw / 2 - 150, sh / 2 - 55, 20, WHITE);
        DrawText(TextFormat("Enemies Defeated: %d   |   Survivors Rescued: %d",
                            campaign.enemiesDefeated, campaign.survivorsRescued),
                 sw / 2 - 210, sh / 2 - 20, 18, Color{180, 230, 255, 255});
        DrawText(curM.isFinalMission ? "CAMPAIGN COMPLETE! Press [ENTER] to Replay or [M] for Missions"
                                     : "Press [ENTER] for Next Mission  |  [R] Replay  |  [M] Missions",
                 sw / 2 - 275, sh / 2 + 40, 18, Color{255, 220, 100, 255});
        if (IsKeyPressed(KEY_ENTER)) {
          int nextLvl = curM.isFinalMission ? 1 : std::min(campaign.GetTotalLevels(), campaign.GetCurrentLevel() + 1);
          loadMission(nextLvl);
          DisableCursor();
        } else if (IsKeyPressed(KEY_R)) {
          loadMission(campaign.GetCurrentLevel());
          DisableCursor();
        } else if (IsKeyPressed(KEY_M)) {
          campaign.screenState = CampaignScreenState::MissionSelect;
        }
      } else if (campaign.screenState == CampaignScreenState::MissionFailed) {
        DrawRectangle(0, 0, sw, sh, Color{30, 8, 12, 220});
        DrawText("MISSION FAILED", sw / 2 - 170, sh / 2 - 90, 42, Color{255, 75, 95, 255});
        DrawText("Commander Apex has fallen.", sw / 2 - 125, sh / 2 - 35, 20, WHITE);
        DrawText("Press [R] to Restart Mission  |  [M] for Mission Select",
                 sw / 2 - 230, sh / 2 + 25, 18, Color{255, 210, 110, 255});
        if (IsKeyPressed(KEY_R)) {
          loadMission(campaign.GetCurrentLevel());
          DisableCursor();
        } else if (IsKeyPressed(KEY_M)) {
          campaign.screenState = CampaignScreenState::MissionSelect;
        }
      } else if (campaign.screenState == CampaignScreenState::MissionSelect) {
        DrawRectangle(0, 0, sw, sh, Color{10, 14, 24, 230});
        DrawText("CAMPAIGN MISSIONS (Press 1-5 to Launch, ESC to Resume)", sw / 2 - 270, 90, 20, Color{90, 235, 255, 255});
        for (int lv = 1; lv <= campaign.GetTotalLevels(); ++lv) {
          const MissionDefinition &md = campaign.GetMission(lv);
          const bool unlocked = lv <= campaign.GetUnlockedLevel();
          DrawText(TextFormat("[%d] %s %s", lv, md.title.c_str(), unlocked ? "" : "(LOCKED)"),
                   sw / 2 - 240, 140 + lv * 42, 18,
                   unlocked ? WHITE : Color{110, 115, 125, 255});
          if (unlocked && IsKeyPressed(KEY_ZERO + lv)) {
            loadMission(lv);
            DisableCursor();
          }
        }
        if (IsKeyPressed(KEY_ESCAPE)) {
          campaign.screenState = CampaignScreenState::Playing;
          DisableCursor();
        }
      }
    };

    renderer.RenderFrame(camera, terrain, environment, player, obstaclePosition,
                         debugOverlay, &character, &weapon, &projectiles,
                         nullptr, &enemies, drawExtra3D, drawExtra2D);
  }

  for (XenoraPredator &en : enemies) {
    en.Unload();
  }
  audio.Unload();
  projectiles.Unload();
  weapon.Unload();
  character.Unload();
  environment.Unload();
  terrain.Unload();
  renderer.Unload();
  CloseWindow();

  return 0;
}
