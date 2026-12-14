cmake_minimum_required(VERSION 3.12)
project(LanRoom LANGUAGES CXX)

add_library(lan_room STATIC src/Session.cpp src/Tcp.cpp)
target_include_directories(lan_room PUBLIC include)
target_compile_features(lan_room PUBLIC cxx_std_14)
if(WIN32)
    target_link_libraries(lan_room PUBLIC ws2_32)
endif()

# When embedded into the game, add only the networking library.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    find_package(Threads REQUIRED)
    add_executable(lan_demo demo/main.cpp demo/PracticeBattle.cpp)
    target_link_libraries(lan_demo PRIVATE lan_room Threads::Threads)
    if(MINGW)
        target_link_libraries(lan_demo PRIVATE -static)
    endif()
    include(CTest)
    if(BUILD_TESTING)
        find_package(Python3 3.8 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME lan_loopback
                COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/loopback.py"
                        "$<TARGET_FILE:lan_demo>")
            set_tests_properties(lan_loopback PROPERTIES TIMEOUT 60)
        endif()
    endif()
endif()
