cmake_minimum_required(VERSION 3.20)

project(GestureVerse3D LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(RAYLIB REQUIRED IMPORTED_TARGET raylib)

add_executable(GestureVerse3D
    src/main.cpp
)

target_link_libraries(GestureVerse3D PRIVATE PkgConfig::RAYLIB)