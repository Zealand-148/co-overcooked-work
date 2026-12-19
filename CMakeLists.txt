cmake_minimum_required(VERSION 3.10)
project(StoveSquad LANGUAGES C CXX)

# The engine is intentionally kept outside the game sources. Gradle passes the
# absolute engine path; desktop/standalone CMake builds may use the default.
if(DEFINED KITCHEN_COCOS_ROOT AND NOT "${KITCHEN_COCOS_ROOT}" STREQUAL "")
    set(COCOS2DX_ROOT_PATH "${KITCHEN_COCOS_ROOT}" CACHE PATH
        "Absolute path to cocos2d-x 4.0 source" FORCE)
else()
    set(COCOS2DX_ROOT_PATH "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cocos2d-x" CACHE PATH
        "Absolute path to cocos2d-x 4.0 source")
endif()

if(NOT EXISTS "${COCOS2DX_ROOT_PATH}/cocos/cocos2d.h")
    message(FATAL_ERROR "Cocos2d-x 4.0 not found at ${COCOS2DX_ROOT_PATH}. Run tools/setup_deps.py first.")
endif()

if(MSVC AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Cocos2d-x 4.0 Windows libraries require -A Win32")
endif()
set(CMAKE_MODULE_PATH ${COCOS2DX_ROOT_PATH}/cmake/Modules)
include(CocosBuildSet)
add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos ${ENGINE_BINARY_PATH}/cocos/core)

set(GAME_SOURCES
    Classes/AppDelegate.cpp
    Classes/core/KitchenMap.cpp
    Classes/core/Recipe.cpp
    Classes/core/GameSession.cpp
    Classes/net/Protocol.cpp
    Classes/net/RoomController.cpp
    Classes/net/LanTransport.cpp
    Classes/ui/KitchenArt.cpp
    Classes/ui/Chef3D.cpp
    Classes/ui/Widgets.cpp
    Classes/ui/MainScene.cpp
    Classes/ui/KitchenScene.cpp
)
if(ANDROID)
    list(APPEND GAME_SOURCES proj.android/app/jni/main.cpp)
    add_library(StoveSquad SHARED ${GAME_SOURCES})
    add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos/platform/android ${ENGINE_BINARY_PATH}/cocos/platform)
    # The engine's cpp_android_spec static library does not link cocos2d, so it does not
    # inherit the ANDROID/USE_FILE32API definitions propagated by use_cocos2dx_compile_define.
    # Without them CCPlatformConfig.h cannot identify the Android platform.
    target_compile_definitions(cpp_android_spec PRIVATE ANDROID USE_FILE32API)
    target_link_libraries(StoveSquad -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive)
elseif(WIN32 AND MSVC)
    add_executable(StoveSquad WIN32 proj.win32/main.cpp ${GAME_SOURCES})
    option(STOVE_DESKTOP_SMOKE "Enable the --smoke-test screenshot sequence" OFF)
    if(STOVE_DESKTOP_SMOKE)
        target_sources(StoveSquad PRIVATE tests/DesktopSmoke.cpp)
        target_compile_definitions(StoveSquad PRIVATE STOVE_DESKTOP_SMOKE)
    endif()
    target_link_libraries(StoveSquad ws2_32 iphlpapi)
else()
    message(FATAL_ERROR "Use Android or MSVC Win32 for the game")
endif()

target_link_libraries(StoveSquad cocos2d)
target_compile_features(StoveSquad PRIVATE cxx_std_17)
target_include_directories(StoveSquad PRIVATE Classes third_party
    ${COCOS2DX_ROOT_PATH}/cocos/audio/include)
if(MSVC)
    target_compile_options(StoveSquad PRIVATE /utf-8 /bigobj)
    target_compile_definitions(StoveSquad PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(StoveSquad PRIVATE -frtti -fexceptions -fsigned-char
        -Wall -Wextra -Wno-unused-parameter)
endif()
setup_cocos_app_config(StoveSquad)
if(WIN32)
    cocos_copy_target_dll(StoveSquad)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT StoveSquad)
endif()
