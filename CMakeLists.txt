cmake_minimum_required(VERSION 3.16)

set(APP_NAME Spirebound)
project(${APP_NAME})

if(NOT DEFINED BUILD_ENGINE_DONE)
    if(NOT DEFINED COCOS2DX_ROOT_PATH OR "${COCOS2DX_ROOT_PATH}" STREQUAL "")
        if(DEFINED ENV{COCOS2DX_ROOT} AND EXISTS "$ENV{COCOS2DX_ROOT}/cocos/CMakeLists.txt")
            set(COCOS2DX_ROOT_PATH "$ENV{COCOS2DX_ROOT}")
        elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.cache/cocos2d-x-v4/cocos/CMakeLists.txt")
            set(COCOS2DX_ROOT_PATH "${CMAKE_CURRENT_SOURCE_DIR}/.cache/cocos2d-x-v4")
        elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cocos2d/cocos/CMakeLists.txt")
            set(COCOS2DX_ROOT_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cocos2d")
        else()
            message(FATAL_ERROR
                "Cocos2d-x v4 SDK not found. Place it in .cache/cocos2d-x-v4 (or cocos2d), "
                "set COCOS2DX_ROOT, or pass -DCOCOS2DX_ROOT_PATH=<path>.")
        endif()
    endif()

    set(CMAKE_MODULE_PATH ${COCOS2DX_ROOT_PATH}/cmake/Modules/)
    include(CocosBuildSet)
    add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos ${ENGINE_BINARY_PATH}/cocos/core)
endif()

set(GAME_SOURCE)
set(GAME_HEADER)

set(GAME_RES_FOLDER
    "${CMAKE_CURRENT_SOURCE_DIR}/Resources"
)
if(APPLE OR WINDOWS)
    cocos_mark_multi_resources(common_res_files RES_TO "Resources" FOLDERS ${GAME_RES_FOLDER})
endif()

# Battle engine contract headers (Member A)
list(APPEND GAME_HEADER
    Classes/battle/BattleCommand.h
    Classes/battle/BattleConfig.h
    Classes/battle/BattleEffect.h
    Classes/battle/BattleEngine.h
    Classes/battle/BattleEvent.h
    Classes/battle/BattleResult.h
    Classes/battle/BattleState.h
    Classes/battle/BattleTypes.h
    Classes/battle/ContentRegistry.h
    Classes/battle/BattleResult.cpp
    Classes/battle/ContentRegistry.cpp
    Classes/battle/BattleEngine.cpp
)

# Application entry & UI scenes (Member C)
list(APPEND GAME_HEADER
    Classes/AppDelegate.h
    Classes/ui/MainMenuScene.h
)
list(APPEND GAME_SOURCE
    Classes/AppDelegate.cpp
    Classes/ui/MainMenuScene.cpp
)

if(WINDOWS)
    list(APPEND GAME_HEADER
        proj.win32/main.h
        proj.win32/resource.h
    )
    list(APPEND GAME_SOURCE
        proj.win32/main.cpp
        proj.win32/game.rc
        ${common_res_files}
    )
elseif(LINUX)
    list(APPEND GAME_SOURCE
        proj.linux/main.cpp
    )
endif()

set(ALL_CODE_FILES
    ${GAME_HEADER}
    ${GAME_SOURCE}
)

add_executable(${APP_NAME} ${ALL_CODE_FILES})

target_link_libraries(${APP_NAME} cocos2d)
target_include_directories(${APP_NAME}
    PRIVATE Classes
    PRIVATE ${COCOS2DX_ROOT_PATH}/cocos/audio/include/
)

# CocosConfigDefine sets CMAKE_CXX_STANDARD to 11 for the engine;
# enable C++17 specifically for the Spirebound game target.
set_target_properties(${APP_NAME} PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

if(MSVC)
    target_compile_options(${APP_NAME} PRIVATE /utf-8)
endif()

setup_cocos_app_config(${APP_NAME})
if(WINDOWS)
    cocos_copy_target_dll(${APP_NAME})
endif()

if(LINUX OR WINDOWS)
    cocos_get_resource_path(APP_RES_DIR ${APP_NAME})
    cocos_copy_target_res(${APP_NAME} LINK_TO ${APP_RES_DIR} FOLDERS ${GAME_RES_FOLDER})
endif()
