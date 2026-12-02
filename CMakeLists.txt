cmake_minimum_required(VERSION 3.16)
project(barnocraft CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(raylib QUIET)
if (NOT raylib_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
    )
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(raylib)
endif()

add_executable(barnocraft
    src/main.cpp
    src/world.cpp
    src/mesher.cpp
    src/entities.cpp
    src/savegame.cpp
)
target_link_libraries(barnocraft PRIVATE raylib)

add_executable(logic_test
    tests/logic_test.cpp
    src/world.cpp
    src/mesher.cpp
    src/entities.cpp
    src/savegame.cpp
)
