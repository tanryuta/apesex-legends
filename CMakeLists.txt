cmake_minimum_required(VERSION 3.20)
project(ApesexLegends LANGUAGES C CXX)

option(BUILD_GAME "Build the playable game (downloads raylib)" ON)

# On Windows, build the C++ library into the programs, so the game runs on a PC without
# Visual Studio installed. The policy line makes raylib do the same.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Put programs in build/bin for every compiler. The empty $<1:> stops Visual Studio
# from adding its own Release or Debug folder.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin$<1:>")

if(MINGW)
  # Link libgcc, libstdc++ and winpthread into every .exe so none of them needs MinGW DLLs.
  add_link_options(-static -static-libgcc -static-libstdc++)
endif()

add_library(warnings INTERFACE)
if(MSVC)
  target_compile_options(warnings INTERFACE /W4)
else()
  target_compile_options(warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow)
endif()

# The rules of the game. It must never link to raylib.
add_library(sim STATIC
  src/sim/arena_bot.cpp src/sim/match.cpp src/sim/bot.cpp src/sim/geometry.cpp src/sim/health.cpp
  src/sim/map.cpp src/sim/movement.cpp src/sim/nav.cpp src/sim/tactics.cpp src/sim/weapon.cpp
  src/sim/world.cpp)
target_link_libraries(sim PRIVATE warnings)

add_executable(balance_sim src/headless/main.cpp)
target_link_libraries(balance_sim PRIVATE sim warnings)

add_executable(match_sim src/headless/match_sim.cpp)
target_link_libraries(match_sim PRIVATE sim warnings)

enable_testing()
add_executable(tests
  tests/main.cpp tests/test_arena.cpp tests/test_exercises.cpp tests/test_gunplay.cpp tests/test_map.cpp
  tests/test_movement.cpp tests/test_settings.cpp tests/test_tactics.cpp tests/test_weapons_in_hand.cpp
  tests/test_world.cpp
  src/game/settings.cpp src/game/viewmodel.cpp)
target_include_directories(tests SYSTEM PRIVATE third_party/doctest)
target_link_libraries(tests PRIVATE sim warnings)
add_test(NAME tests COMMAND tests)

if(BUILD_GAME)
  include(FetchContent)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)  # raylib 5.5 asks for a version CMake 4 dropped
  FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP ON)
  FetchContent_MakeAvailable(raylib)
  add_executable(apesex_legends
    src/game/camera.cpp src/game/debug.cpp src/game/feedback.cpp src/game/game_audio.cpp src/game/gfx.cpp
    src/game/hud.cpp src/game/icons.cpp src/game/input.cpp src/game/level.cpp src/game/main.cpp src/game/menu.cpp
    src/game/models.cpp src/game/options.cpp src/game/pictures.cpp src/game/play.cpp src/game/scene.cpp
    src/game/session.cpp src/game/settings.cpp src/game/sound.cpp src/game/ui.cpp src/game/viewmodel.cpp)
  target_link_libraries(apesex_legends PRIVATE sim raylib warnings)

  if(WIN32)
    # A double-clicked game, not a console program: no terminal window opens with it.
    target_sources(apesex_legends PRIVATE src/game/windows/apesex.rc)
    set_target_properties(apesex_legends PROPERTIES WIN32_EXECUTABLE ON OUTPUT_NAME ApesexLegends)
    if(MSVC)
      # Keep int main() as the entry point instead of WinMain.
      target_link_options(apesex_legends PRIVATE /ENTRY:mainCRTStartup)
    endif()

    # cmake --build build --target package_windows  ->  build/ApesexLegends-windows-x64.zip
    set(PACKAGE_DIR "${CMAKE_BINARY_DIR}/package/ApesexLegends")
    add_custom_target(package_windows
      COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_BINARY_DIR}/package"
      COMMAND ${CMAKE_COMMAND} -E make_directory "${PACKAGE_DIR}/licences"
      COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:apesex_legends>" "${PACKAGE_DIR}/"
      COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/packaging/windows/README.txt" "${PACKAGE_DIR}/"
      COMMAND ${CMAKE_COMMAND} -E copy "${raylib_SOURCE_DIR}/LICENSE" "${PACKAGE_DIR}/licences/raylib.txt"
      COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/third_party/barlow/OFL.txt" "${PACKAGE_DIR}/licences/barlow.txt"
      COMMAND ${CMAKE_COMMAND} -E chdir "${CMAKE_BINARY_DIR}/package"
        ${CMAKE_COMMAND} -E tar cf "${CMAKE_BINARY_DIR}/ApesexLegends-windows-x64.zip" --format=zip ApesexLegends
      DEPENDS apesex_legends
      COMMENT "Packing ApesexLegends-windows-x64.zip"
      VERBATIM)
  endif()
endif()
