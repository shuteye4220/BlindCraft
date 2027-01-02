# BlindCraft - screen-reader and audio access for StarCraft: Brood War 1.16.1
# SPDX-License-Identifier: MIT
#
# Windows (the real build, 32-bit because StarCraft 1.16.1 and BWAPI are):
#   cmake -S . -B build -A Win32
#   cmake --build build --config Release
#
# Unit tests of the portable core, on any OS:
#   cmake -S . -B build-tests -DBLINDCRAFT_TESTS_ONLY=ON
#   cmake --build build-tests && ctest --test-dir build-tests
cmake_minimum_required(VERSION 3.20)
project(BlindCraft VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static MSVC runtime for everything: no Visual C++ redistributable needed on
# the player's PC, and every target must agree or linking fails.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(BLINDCRAFT_TESTS_ONLY "Build only the portable core and its tests" OFF)

add_library(blindcraft_core STATIC
  src/core/ActionRegistry.cpp
  src/core/ChkInfo.cpp
  src/core/Crc32.cpp
  src/core/Journal.cpp
  src/core/KeyCombo.cpp
  src/core/KeyMap.cpp
  src/core/MapOverview.cpp
  src/core/Plural.cpp
  src/core/StarKey.cpp
  src/core/UnitSounds.cpp
  src/core/Wav.cpp
  src/core/CmdLine.cpp
  src/core/Config.cpp
  src/core/Direction.cpp
  src/core/EventBatcher.cpp
  src/core/GameSetupRules.cpp
  src/core/IniFile.cpp
  src/core/IsoImage.cpp
  src/core/Lang.cpp
  src/core/MenuCombo.cpp
  src/core/MenuLayout.cpp
  src/core/MoveSound.cpp
  src/core/Triggers.cpp
  src/core/Names.cpp
  src/core/Sonify.cpp
  src/core/Text.cpp)
target_include_directories(blindcraft_core PUBLIC src)
if(MSVC)
  target_compile_options(blindcraft_core PRIVATE /W4 /utf-8)
else()
  target_compile_options(blindcraft_core PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE blindcraft_core)
target_compile_definitions(test_core PRIVATE BLINDCRAFT_TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data"
                                            BLINDCRAFT_LANG_DIR="${CMAKE_SOURCE_DIR}/lang"
                                            BLINDCRAFT_KEYMAPS_DIR="${CMAKE_SOURCE_DIR}/keymaps")
add_test(NAME core COMMAND test_core)

if(WIN32 AND NOT BLINDCRAFT_TESTS_ONLY)
  add_executable(test_keyboard_hook tests/test_keyboard_hook.cpp src/platform/KeyboardHook.cpp src/platform/NativeInput.cpp)
  target_link_libraries(test_keyboard_hook PRIVATE blindcraft_core user32)
  target_compile_definitions(test_keyboard_hook PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0601)
  add_test(NAME keyboard_hook COMMAND test_keyboard_hook)
endif()

if(BLINDCRAFT_TESTS_ONLY)
  return()
endif()

if(NOT WIN32)
  message(FATAL_ERROR "BlindCraft itself builds for Windows only (it runs on Linux under Wine). "
                      "Use -DBLINDCRAFT_TESTS_ONLY=ON to build the tests here.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Build 32-bit: StarCraft 1.16.1 and BWAPI are 32-bit. Use -A Win32.")
endif()

include(FetchContent)

# BWAPI 4.4.0, the version StarCraft 1.16.1 bots use. Only the client
# libraries are built from source; BWAPI.dll itself comes from the official
# release (see docs/SETUP.md). Point BWAPI_SOURCE_DIR at a checkout to build
# offline.
set(BWAPI_SOURCE_DIR "" CACHE PATH "Existing BWAPI 4.4.0 checkout (optional)")
if(BWAPI_SOURCE_DIR)
  set(bwapi_SOURCE_DIR ${BWAPI_SOURCE_DIR})
else()
  FetchContent_Declare(bwapi
    GIT_REPOSITORY https://github.com/bwapi/bwapi.git
    GIT_TAG v4.4.0
    GIT_SHALLOW TRUE)
  FetchContent_GetProperties(bwapi)
  if(NOT bwapi_POPULATED)
    FetchContent_Populate(bwapi)
  endif()
endif()

FetchContent_Declare(miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG 0.11.26
  GIT_SHALLOW TRUE)
FetchContent_GetProperties(miniaudio)
if(NOT miniaudio_POPULATED)
  FetchContent_Populate(miniaudio)
endif()

# StormLib reads the CDs' INSTALL.EXE archives for the install assistant.
set(STORM_SKIP_INSTALL ON CACHE BOOL "" FORCE)
set(STORM_USE_BUNDLED_LIBRARIES ON CACHE BOOL "" FORCE)
set(STORM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(STORM_UNICODE ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(stormlib
  GIT_REPOSITORY https://github.com/ladislav-zezula/StormLib.git
  GIT_TAG v9.40
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(stormlib)

set(BW ${bwapi_SOURCE_DIR}/bwapi)
# BWAPILIB includes a generated svnrev.h; BWAPI's own build makes it with a
# VBScript. We only need the constant.
set(BW_GEN ${CMAKE_BINARY_DIR}/bwapi_generated)
file(WRITE ${BW_GEN}/svnrev.h "#pragma once\nstatic const int SVN_REV = 4708;\n#include \"starcraftver.h\"\n")

file(GLOB BWAPILIB_SRC ${BW}/BWAPILIB/Source/*.cpp)
add_library(bwapi_client STATIC
  ${BWAPILIB_SRC}
  ${BW}/BWAPILIB/UnitCommand.cpp
  ${BW}/BWAPIClient/Source/BulletImpl.cpp
  ${BW}/BWAPIClient/Source/Client.cpp
  ${BW}/BWAPIClient/Source/ForceImpl.cpp
  ${BW}/BWAPIClient/Source/GameImpl.cpp
  ${BW}/BWAPIClient/Source/PlayerImpl.cpp
  ${BW}/BWAPIClient/Source/RegionImpl.cpp
  ${BW}/BWAPIClient/Source/UnitImpl.cpp
  ${BW}/Shared/BulletShared.cpp
  ${BW}/Shared/ForceShared.cpp
  ${BW}/Shared/GameShared.cpp
  ${BW}/Shared/PlayerShared.cpp
  ${BW}/Shared/RegionShared.cpp
  ${BW}/Shared/UnitShared.cpp)
target_include_directories(bwapi_client
  PUBLIC ${BW}/include
  PRIVATE ${BW_GEN} ${BW}/include/BWAPI/Client ${BW}/BWAPIClient/Source ${BW}/Shared
          ${BW}/Util/Source ${BW}/Storm)
target_compile_definitions(bwapi_client PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
  target_compile_options(bwapi_client PRIVATE /W0 /utf-8 /EHsc)
endif()

add_executable(BlindCraft
  src/main.cpp
  src/audio/Audio.cpp
  src/game/BuildLayer.cpp
  src/game/Commands.cpp
  src/game/GameMenu.cpp
  src/game/GameSounds.cpp
  src/game/Helpers.cpp
  src/game/KeyBindings.cpp
  src/game/Landing.cpp
  src/game/Mission.cpp
  src/game/MapInfo.cpp
  src/game/Movement.cpp
  src/game/QuickCommands.cpp
  src/game/RtsControls.cpp
  src/game/Tracking.cpp
  src/game/Transports.cpp
  src/game/UnitVoices.cpp
  src/game/Context.cpp
  src/game/Describe.cpp
  src/game/Diagnostics.cpp
  src/game/Events.cpp
  src/game/Info.cpp
  src/game/Menu.cpp
  src/game/MenuReader.cpp
  src/game/ui/AutoMenuMonitor.cpp
  src/game/ui/CampaignNavigator.cpp
  src/game/ui/ComboControl.cpp
  src/game/ui/DialogFormatter.cpp
  src/game/ui/EditControl.cpp
  src/game/ui/ListControl.cpp
  src/game/ui/LobbyHistoryControl.cpp
  src/game/Navigation.cpp
  src/game/Selection.cpp
  src/game/Session.cpp
  src/platform/ConsoleInput.cpp
  src/platform/Dialogs.cpp
  src/platform/Download.cpp
  src/platform/KeyboardHook.cpp
  src/platform/KeyWindow.cpp
  src/platform/Launcher.cpp
  src/platform/Mpq.cpp
  src/platform/NativeInput.cpp
  src/platform/Trust.cpp
  src/platform/Win.cpp
  src/platform/Wine.cpp
  src/setup/GameSetup.cpp
  src/setup/Installer.cpp
  src/setup/MapRecovery.cpp
  src/speech/Speech.cpp)
target_include_directories(BlindCraft PRIVATE src ${miniaudio_SOURCE_DIR})
target_link_libraries(BlindCraft PRIVATE blindcraft_core bwapi_client storm
  ole32 oleaut32 uuid version winhttp wintrust crypt32 comctl32 shell32 bcrypt)
target_compile_definitions(BlindCraft PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0601
  BLINDCRAFT_VERSION="${PROJECT_VERSION}")
if(MSVC)
  # StormLib is built with STORM_UNICODE there; Mpq.cpp must agree.
  target_compile_definitions(BlindCraft PRIVATE BC_STORM_UNICODE)
endif()
if(MSVC)
  target_compile_options(BlindCraft PRIVATE /W4 /utf-8 /permissive- /EHsc)
  target_link_options(BlindCraft PRIVATE /DYNAMICBASE /NXCOMPAT)
else()
  target_compile_options(BlindCraft PRIVATE -Wall -Wextra)
  target_link_options(BlindCraft PRIVATE -static)
endif()

# Copy what the game needs next to the exe, so build/Release is a ready
# folder to drop into StarCraft.
add_custom_command(TARGET BlindCraft POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/lang $<TARGET_FILE_DIR:BlindCraft>/lang
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/keymaps $<TARGET_FILE_DIR:BlindCraft>/keymaps
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:BlindCraft>/bwapi-data
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/data/bwapi.ini
          $<TARGET_FILE_DIR:BlindCraft>/bwapi-data/bwapi.ini)
