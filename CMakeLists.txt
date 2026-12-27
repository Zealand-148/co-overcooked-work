cmake_minimum_required(VERSION 3.10)
project(StoveSquad LANGUAGES C CXX)

# 游戏代码与第三方引擎分离。Gradle 传入绝对路径，桌面构建可使用项目内的默认位置。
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

# 官方 Windows 预编译库只有 x86 版，错误架构在配置阶段即可发现。
if(WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Cocos2d-x 4.0 requires x86. Use -A Win32 or an x86 MSVC command prompt.")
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
    Classes/ui/Widgets.cpp
    Classes/ui/MainScene.cpp
    Classes/ui/KitchenScene.cpp
    Classes/ui/KitchenBoard.cpp
    Classes/ui/GameAudio.cpp
)
if(ANDROID)
    list(APPEND GAME_SOURCES proj.android/app/jni/main.cpp)
    add_library(StoveSquad SHARED ${GAME_SOURCES})
    add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos/platform/android ${ENGINE_BINARY_PATH}/cocos/platform)
    # cpp_android_spec 不直接链接 cocos2d，必须显式补上平台宏供引擎头文件识别。
    target_compile_definitions(cpp_android_spec PRIVATE ANDROID USE_FILE32API)
    target_link_libraries(StoveSquad -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive)
elseif(WIN32)
    # 引擎自带的预编译头依赖 Visual Studio 的构建顺序，Ninja 改由 CMake 管理依赖。
    if(NOT CMAKE_GENERATOR MATCHES "Visual Studio")
        set_property(TARGET cocos2d PROPERTY COMPILE_FLAGS "")
        get_target_property(engine_sources cocos2d SOURCES)
        list(REMOVE_ITEM engine_sources "${COCOS2DX_ROOT_PATH}/cocos/precheader.cpp")
        set_property(TARGET cocos2d PROPERTY SOURCES "${engine_sources}")
        if(COMMAND target_precompile_headers)
            target_precompile_headers(cocos2d PRIVATE "${COCOS2DX_ROOT_PATH}/cocos/precheader.h")
        endif()
    endif()
    # 部分本地化 MSVC 的 /showIncludes 前缀无法被 Ninja 识别，会漏编共享头的使用者。
    # 游戏层体量很小，显式依赖其头文件，防止混用不同布局的会话和场景对象。
    if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
        file(GLOB_RECURSE GAME_HEADERS "${CMAKE_CURRENT_SOURCE_DIR}/Classes/*.h")
        set_source_files_properties(${GAME_SOURCES} proj.win32/main.cpp tests/SceneTests.cpp
                                    PROPERTIES OBJECT_DEPENDS "${GAME_HEADERS}")
    endif()
    add_executable(StoveSquad WIN32 proj.win32/main.cpp ${GAME_SOURCES})
    target_link_libraries(StoveSquad imm32 iphlpapi ws2_32 shell32)
    # 可选的场景验收构建运行在隐藏的独立窗口，不把测试入口带入正常发行包。
    option(STOVE_SCENE_TESTS "Run Cocos scene tests instead of interactive play" OFF)
    if(STOVE_SCENE_TESTS)
        target_sources(StoveSquad PRIVATE tests/SceneTests.cpp)
        target_compile_definitions(StoveSquad PRIVATE STOVE_SCENE_TESTS)
    endif()
    target_compile_options(StoveSquad PRIVATE /utf-8 /EHsc)
    target_compile_definitions(StoveSquad PRIVATE NOMINMAX)
else()
    message(FATAL_ERROR "Build the game for Android or Windows x86. Core tests can run separately.")
endif()

target_link_libraries(StoveSquad cocos2d)
target_compile_features(StoveSquad PRIVATE cxx_std_17)
target_include_directories(StoveSquad PRIVATE Classes third_party
    ${COCOS2DX_ROOT_PATH}/cocos/audio/include)
if(ANDROID)
    target_compile_options(StoveSquad PRIVATE -frtti -fexceptions -fsigned-char
        -Wall -Wextra -Wno-unused-parameter)
endif()
setup_cocos_app_config(StoveSquad)

if(WIN32)
    # 保持 exe、依赖 DLL 和 Resources 在同一目录。资源单独同步，换图后无需重新链接。
    cocos_copy_target_dll(StoveSquad)
    cocos_get_resource_path(APP_RES_DIR StoveSquad)
    add_custom_command(TARGET SYNC_RESOURCE-StoveSquad POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/Resources" "${APP_RES_DIR}"
        VERBATIM)
endif()
