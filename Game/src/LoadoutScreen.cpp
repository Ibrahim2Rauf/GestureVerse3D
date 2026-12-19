#include "LoadoutScreen.hpp"

#include <algorithm>
#include <cmath>

#include "rlgl.h"

void LoadoutScreen::Init(EquippedWeapon initialWeapon) {
  selectedWeapon_ = initialWeapon;
  selectedCharacter_ = 0;
  previewYaw_ = 0.35f;
  transitionAlpha_ = 0.0f;
  previewPlayer_ = CreateDefaultPlayer();
  previewPlayer_.position = {0.0f, 1.0f, 0.0f};
  previewPlayer_.yaw = previewYaw_;
  previewPlayer_.targetYaw = previewYaw_;
  previewPlayer_.equippedWeapon = selectedWeapon_;
}

bool LoadoutScreen::Update(float dt, PlayerState &gameplayPlayer,
                           PlayerCharacter &character) {
  transitionAlpha_ = std::min(1.0f, transitionAlpha_ + dt * 4.5f);

  const int scrW = GetScreenWidth();
  const int scrH = GetScreenHeight();
  const Vector2 mouse = GetMousePosition();
  const bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

  // Allow dragging the 3D character preview in the center viewport
  if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && mouse.x > scrW * 0.28f &&
      mouse.x < scrW * 0.72f && mouse.y > 70.0f && mouse.y < scrH - 80.0f) {
    previewYaw_ += GetMouseDelta().x * 0.01f;
  } else {
    previewYaw_ += dt * 0.25f;
  }

  // Left panel layout rects
  const Rectangle rifleSlot = {26.0f, 260.0f, 240.0f, 56.0f};
  const Rectangle swordSlot = {26.0f, 328.0f, 240.0f, 56.0f};
  const Rectangle charSlot0 = {26.0f, 118.0f, 72.0f, 78.0f};

  // Right panel equip / deploy button
  const Rectangle deployBtn = {static_cast<float>(scrW - 266),
                               static_cast<float>(scrH - 116), 240.0f, 44.0f};

  if (clicked) {
    if (CheckCollisionPointRec(mouse, charSlot0)) {
      selectedCharacter_ = 0;
    } else if (CheckCollisionPointRec(mouse, rifleSlot)) {
      selectedWeapon_ = EquippedWeapon::Rifle;
    } else if (CheckCollisionPointRec(mouse, swordSlot)) {
      selectedWeapon_ = EquippedWeapon::Sword;
    } else if (CheckCollisionPointRec(mouse, deployBtn)) {
      gameplayPlayer.equippedWeapon = selectedWeapon_;
      gameplayPlayer.isAiming = false;
      gameplayPlayer.isMeleeAttacking = false;
      return false;
    }
  }

  if (IsKeyPressed(KEY_ONE)) selectedWeapon_ = EquippedWeapon::Rifle;
  if (IsKeyPressed(KEY_TWO)) selectedWeapon_ = EquippedWeapon::Sword;

  gameplayPlayer.equippedWeapon = selectedWeapon_;
  previewPlayer_.equippedWeapon = selectedWeapon_;
  previewPlayer_.yaw = previewYaw_;
  previewPlayer_.targetYaw = previewYaw_;
  character.UpdateAnimation(previewPlayer_, dt);

  if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB)) {
    gameplayPlayer.isAiming = false;
    gameplayPlayer.isMeleeAttacking = false;
    return false;
  }
  return true;
}

void LoadoutScreen::Draw(const PlayerCharacter &character,
                         const PrimaryWeapon &weapon,
                         Shader sceneShader) const {
  const int scrW = GetScreenWidth();
  const int scrH = GetScreenHeight();
  const Vector2 mouse = GetMousePosition();

  BeginDrawing();
  ClearBackground(Color{11, 15, 26, 255});

  // Subtle sci-fi hangar gradient backdrop
  DrawRectangleGradientV(0, 0, scrW, scrH, Color{14, 20, 36, 255}, Color{7, 10, 18, 255});

  // 3D Center Character & Weapon Preview
  Camera3D previewCam = {};
  previewCam.position = {0.0f, 1.32f, 3.15f};
  previewCam.target = {0.0f, 0.96f, 0.0f};
  previewCam.up = {0.0f, 1.0f, 0.0f};
  previewCam.fovy = 38.0f;
  previewCam.projection = CAMERA_PERSPECTIVE;

  BeginMode3D(previewCam);
  // Glowing cyan sci-fi pedestal
  DrawCylinder({0.0f, -0.04f, 0.0f}, 1.08f, 1.15f, 0.08f, 36, Color{20, 28, 44, 255});
  DrawCylinderWires({0.0f, 0.002f, 0.0f}, 1.05f, 1.05f, 0.01f, 36, Color{65, 220, 255, 210});
  DrawCylinderWires({0.0f, 0.002f, 0.0f}, 0.78f, 0.78f, 0.01f, 36, Color{45, 160, 220, 130});

  if (character.loaded) {
    BeginShaderMode(sceneShader);
    character.Draw(previewPlayer_, sceneShader, false);
    if (weapon.loaded) {
      weapon.Draw(character, previewPlayer_, sceneShader, false);
    }
    EndShaderMode();
  }
  EndMode3D();

  // Top Header Bar
  DrawRectangle(0, 0, scrW, 58, Color{10, 14, 26, 230});
  DrawLine(0, 58, scrW, 58, Color{65, 195, 245, 130});
  DrawText("GESTUREVERSE 3D", 24, 12, 18, Color{225, 238, 255, 245});
  DrawText("THE LOST PLANET", 24, 33, 12, Color{110, 200, 245, 210});

  const int tabX = scrW / 2 - 70;
  DrawRectangle(tabX - 16, 12, 140, 34, Color{22, 46, 76, 220});
  DrawRectangleLines(tabX - 16, 12, 140, 34, Color{80, 220, 255, 230});
  DrawText("INVENTORY", tabX + 6, 21, 16, Color{235, 248, 255, 255});

  // Left Panel: Character Select & Weapon Loadout
  DrawRectangle(16, 74, 260, scrH - 134, Color{12, 17, 30, 205});
  DrawRectangleLines(16, 74, 260, scrH - 134, Color{65, 175, 230, 120});

  DrawText("CHARACTER SELECT", 26, 88, 14, Color{135, 210, 250, 235});
  const Rectangle charSlot0 = {26.0f, 118.0f, 72.0f, 78.0f};
  DrawRectangleRec(charSlot0, Color{24, 52, 82, 235});
  DrawRectangleLinesEx(charSlot0, 2.0f, Color{85, 225, 255, 245});
  DrawText("APEX", 42, 148, 14, Color{230, 246, 255, 255});

  for (int i = 1; i <= 2; ++i) {
    const Rectangle locked = {26.0f + i * 82.0f, 118.0f, 72.0f, 78.0f};
    DrawRectangleRec(locked, Color{16, 22, 34, 200});
    DrawRectangleLinesEx(locked, 1.0f, Color{55, 75, 105, 160});
    DrawText("LOCKED", static_cast<int>(locked.x) + 12, 150, 11, Color{100, 120, 145, 190});
  }
  DrawText("Commander Apex", 26, 205, 15, Color{228, 238, 252, 240});

  DrawText("WEAPON LOADOUT", 26, 236, 14, Color{135, 210, 250, 235});
  auto drawWeaponSlot = [&](Rectangle r, const char *label, const char *sub,
                            bool selected) {
    const bool hover = CheckCollisionPointRec(mouse, r);
    const Color bg = selected ? Color{22, 54, 84, 235}
                              : (hover ? Color{20, 34, 56, 225} : Color{14, 20, 34, 210});
    const Color border = selected ? Color{80, 225, 255, 245}
                                  : (hover ? Color{95, 175, 220, 200} : Color{50, 75, 105, 160});
    DrawRectangleRec(r, bg);
    DrawRectangleLinesEx(r, selected ? 2.0f : 1.0f, border);
    DrawText(label, static_cast<int>(r.x) + 12, static_cast<int>(r.y) + 10, 16,
             Color{235, 245, 255, 255});
    DrawText(sub, static_cast<int>(r.x) + 12, static_cast<int>(r.y) + 32, 12,
             Color{130, 195, 235, 215});
    if (selected) {
      DrawText("EQUIPPED", static_cast<int>(r.x + r.width) - 70,
               static_cast<int>(r.y) + 18, 11, Color{85, 240, 210, 250});
    }
  };
  drawWeaponSlot({26.0f, 260.0f, 240.0f, 56.0f}, "[1] Energy Rifle", "Ranged Plasma",
                 selectedWeapon_ == EquippedWeapon::Rifle);
  drawWeaponSlot({26.0f, 328.0f, 240.0f, 56.0f}, "[2] Energy Sword", "Melee Energy Blade",
                 selectedWeapon_ == EquippedWeapon::Sword);

  // Right Panel: Weapon Details & Stats
  const int rpX = scrW - 276;
  DrawRectangle(rpX, 74, 260, scrH - 134, Color{12, 17, 30, 205});
  DrawRectangleLines(rpX, 74, 260, scrH - 134, Color{65, 175, 230, 120});

  const bool isSword = (selectedWeapon_ == EquippedWeapon::Sword);
  DrawText(isSword ? "Energy Sword" : "Energy Rifle", rpX + 14, 92, 22,
           Color{238, 246, 255, 255});
  DrawText(isSword ? "Melee Weapon" : "Ranged Plasma Rifle", rpX + 14, 120, 13,
           Color{85, 215, 255, 235});
  DrawText(isSword ? "High-output cyan plasma blade\nfor close-quarters combat."
                   : "Precision plasma carbine with\nADS optics & spring recoil.",
           rpX + 14, 146, 13, Color{185, 202, 226, 220});

  auto drawStat = [&](int y, const char *k, const char *v) {
    DrawText(k, rpX + 14, y, 14, Color{150, 175, 205, 220});
    DrawText(v, rpX + 246 - MeasureText(v, 14), y, 14, Color{235, 246, 255, 250});
    DrawLine(rpX + 14, y + 20, rpX + 246, y + 20, Color{45, 70, 100, 130});
  };
  if (isSword) {
    drawStat(208, "Damage", "32 / 65");
    drawStat(238, "Attack Type", "Light / Heavy");
    drawStat(268, "Attack Speed", "Fast");
    drawStat(298, "Range", "3.15 - 3.55 m");
  } else {
    drawStat(208, "Damage", "20 / bolt");
    drawStat(238, "Attack Type", "Ranged / ADS");
    drawStat(268, "Fire Rate", "0.14 s");
    drawStat(298, "Projectile", "68.0 m/s");
  }

  const Rectangle deployBtn = {static_cast<float>(scrW - 266),
                               static_cast<float>(scrH - 116), 240.0f, 44.0f};
  const bool depHover = CheckCollisionPointRec(mouse, deployBtn);
  DrawRectangleRec(deployBtn, depHover ? Color{35, 135, 195, 245} : Color{22, 95, 150, 235});
  DrawRectangleLinesEx(deployBtn, 2.0f, Color{95, 235, 255, 250});
  const char *depTxt = "DEPLOY";
  DrawText(depTxt,
           static_cast<int>(deployBtn.x + (deployBtn.width - MeasureText(depTxt, 18)) * 0.5f),
           static_cast<int>(deployBtn.y + 13), 18, WHITE);

  // Bottom bar
  DrawText("1/2: Select Weapon | Drag: Rotate Preview | ENTER/ESC: Deploy to Xenora-7",
           24, scrH - 34, 13, Color{175, 195, 220, 210});

  EndDrawing();
}
