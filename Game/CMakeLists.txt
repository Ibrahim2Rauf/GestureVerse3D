cmake_minimum_required(VERSION 3.20)

project(GestureVerse3D LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(RAYLIB REQUIRED IMPORTED_TARGET raylib)

add_executable(GestureVerse3D
    src/main.cpp
    src/GraphicsSettings.cpp
    src/TextureUtils.cpp
    src/Terrain.cpp
    src/EnvironmentAssets.cpp
    src/Player.cpp
    src/PlayerCharacter.cpp
    src/Weapon.cpp
    src/ProjectileSystem.cpp
    src/XenoraPredator.cpp
    src/AudioSystem.cpp
    src/LoadoutScreen.cpp
    src/ThirdPersonCamera.cpp
    src/Renderer.cpp
    src/GestureReceiver.cpp
    src/CampaignSystem.cpp
    src/SurvivorSystem.cpp
)

target_include_directories(GestureVerse3D PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(GestureVerse3D PRIVATE PkgConfig::RAYLIB)
if(WIN32)
    target_link_libraries(GestureVerse3D PRIVATE ws2_32)
endif()
