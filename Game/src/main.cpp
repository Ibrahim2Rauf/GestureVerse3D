#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "EnvironmentAssets.hpp"
#include "GraphicsSettings.hpp"
#include "Player.hpp"
#include "PlayerCharacter.hpp"
#include "ProjectileSystem.hpp"
#include "Renderer.hpp"
#include "Terrain.hpp"
#include "ThirdPersonCamera.hpp"
#include "Weapon.hpp"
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
  weapon.UpdateFeedback(kSimDt);
  projectiles.Update(kSimDt, character, p, weapon, environment);
  UpdateThirdPersonCamera(camState, cam, p, kSimDt);
  saveShot(std::filesystem::path(outDir) / "phase_f2_1_fire_idle.png", cam, p);

  // Advance until first bolt hits Target 0 -> capture Target Impact FX + hitmarker!
  bool capturedTargetImpact = false;
  for (int i = 0; i < 45; ++i) {
    weapon.UpdateFeedback(kSimDt);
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
    weapon.UpdateFeedback(kSimDt);
    projectiles.Update(kSimDt, character, p, weapon, environment);
  }
  projectiles.TryFire(cam, p, character, weapon, environment, &camState);
  for (int i = 0; i < 7; ++i) {
    weapon.UpdateFeedback(kSimDt);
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

    weapon.UpdateFeedback(kSimDt);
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
    weapon.UpdateFeedback(kSimDt);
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

} // namespace

int main(int argc, char *argv[]) {
  const int screenWidth = 1000;
  const int screenHeight = 650;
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

  const GraphicsSettings graphics = LoadGraphicsSettings("config/graphics.cfg");
  if (graphics.msaa4x) {
    SetConfigFlags(FLAG_MSAA_4X_HINT);
  }
  if (captureMode || captureCharMode || captureLocoMode || captureWeaponMode ||
      captureSlideMode || captureFiringMode) {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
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

  const WeaponConfig weaponConfig = LoadWeaponConfig("config/weapon.cfg");
  ProjectileSystem projectiles;
  projectiles.Init(weaponConfig);

  const Vector3 obstaclePosition = {4.0f, 1.0f, 0.0f};

  if (captureMode || captureCharMode || captureLocoMode || captureWeaponMode ||
      captureSlideMode || captureFiringMode) {
    const int rc =
        captureFiringMode
            ? RunFiringTests(argv[2], renderer, terrain, environment,
                             character, weapon, projectiles, obstaclePosition)
            : (captureSlideMode
                   ? RunSlideTest(argv[2], renderer, terrain, environment,
                                  character, weapon, obstaclePosition)
                   : (captureWeaponMode
                          ? RunWeaponCapture(argv[2], renderer, terrain,
                                             environment, character, weapon,
                                             obstaclePosition)
                          : (captureLocoMode
                                 ? RunLocomotionTests(argv[2], renderer,
                                                      terrain, environment,
                                                      character, weapon,
                                                      obstaclePosition)
                                 : (captureCharMode
                                        ? RunCharacterCapture(
                                              argv[2], renderer, terrain,
                                              environment, character, weapon,
                                              obstaclePosition)
                                        : RunReviewCapture(
                                              argv[2], renderer, terrain,
                                              environment, character,
                                              obstaclePosition)))));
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

  // Lock cursor after heavy initialization completes so GLFW focus & cursor
  // lock stay in sync.
  if (IsWindowFocused()) {
    DisableCursor();
  }

  bool debugOverlay = false;
  int fireInputGuardFrames = 2;

  while (!WindowShouldClose()) {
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
    if (IsKeyPressed(KEY_R)) {
      projectiles.ResetTargets();
    }

    const float dt = GetFrameTime();
    UpdatePlayerMovement(player, camState.yaw, dt);
    environment.ResolvePlayerCollision(player, 0.55f, 1.0f);
    UpdateThirdPersonCamera(camState, camera, player, dt);
    character.UpdateAnimation(player, dt);

    if (IsWindowFocused() && IsCursorHidden() && fireInputGuardFrames == 0 &&
        IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
      if (projectiles.TryFire(camera, player, character, weapon, environment,
                              &camState)) {
        if (!player.isSliding) {
          player.targetYaw = camState.yaw;
        }
      }
    }

    weapon.UpdateFeedback(dt);
    projectiles.Update(dt, character, player, weapon, environment);

    renderer.RenderFrame(camera, terrain, environment, player, obstaclePosition,
                         debugOverlay, &character, &weapon, &projectiles);
  }

  projectiles.Unload();
  weapon.Unload();
  character.Unload();
  environment.Unload();
  terrain.Unload();
  renderer.Unload();
  CloseWindow();

  return 0;
}
