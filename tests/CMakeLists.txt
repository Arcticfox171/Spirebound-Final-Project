cmake_minimum_required(VERSION 3.16)
project(SpireboundTests LANGUAGES CXX)

# Standalone tests can run without the Cocos SDK or a graphics context.
include(CTest)
if(NOT BUILD_TESTING)
    return()
endif()
if(MSVC)
    add_compile_options(/utf-8)
endif()
add_subdirectory(../LanRoom LanRoom)

add_library(battle_test_core STATIC
    ../Classes/battle/BattleEngine.cpp
    ../Classes/battle/BattleResult.cpp
    ../Classes/battle/ContentRegistry.cpp
    ../Classes/content/Card.cpp
    ../Classes/content/Character.cpp
    ../Classes/content/ContentRegistration.cpp
    ../Classes/content/Enemy.cpp
    ../Classes/content/GameplayData.cpp
    ../Classes/content/Relic.cpp
)
target_include_directories(battle_test_core PUBLIC ../Classes)
target_compile_features(battle_test_core PUBLIC cxx_std_17)

add_executable(battle_engine_v2_tests battle_engine_v2_tests.cpp)
add_executable(adventure_tests
    adventure_tests.cpp
    ../Classes/adventure/AdventureRun.cpp
    ../Classes/ui/battle/ContentBattleSession.cpp
    ../Classes/ui/battle/LocalBattleSession.cpp
)
add_executable(battle_presentation_tests
    battle_presentation_tests.cpp
    ../Classes/ui/battle/BattlePresentation.cpp
    ../Classes/ui/battle/ContentBattleSession.cpp
    ../Classes/ui/battle/LocalBattleSession.cpp
)

add_executable(lan_battle_tests
    lan_battle_tests.cpp
    ../Classes/ui/battle/ContentBattleSession.cpp
    ../Classes/ui/battle/LanBattleSession.cpp
)
find_package(Threads REQUIRED)
target_link_libraries(lan_battle_tests PRIVATE lan_room Threads::Threads)

add_executable(seed_race_tests seed_race_tests.cpp
    ../Classes/adventure/AdventureRun.cpp
    ../Classes/race/SeedRace.cpp
    ../Classes/ui/battle/ContentBattleSession.cpp
    ../Classes/ui/battle/LocalBattleSession.cpp
)
target_link_libraries(seed_race_tests PRIVATE lan_room Threads::Threads)

foreach(test_target IN ITEMS battle_engine_v2_tests battle_presentation_tests adventure_tests lan_battle_tests seed_race_tests)
    target_link_libraries(${test_target} PRIVATE battle_test_core)
    add_test(NAME ${test_target} COMMAND ${test_target})
endforeach()
set_tests_properties(lan_battle_tests seed_race_tests PROPERTIES TIMEOUT 45)
