cmake_minimum_required(VERSION 3.24)
project(Tactics LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---------------------------------------------------------------- SDL3 (built from source, linked statically)
include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.4.18
    GIT_SHALLOW TRUE
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(SDL3)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(WARN -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
endif()

# ---------------------------------------------------------------- Rules: no SDL, no OpenGL (unit-tested headless)
add_library(rules STATIC src/map.cpp)
target_include_directories(rules PUBLIC src)
target_compile_options(rules PRIVATE ${WARN})

# ---------------------------------------------------------------- The game
add_executable(tactics WIN32
    src/main_sdl.cpp
    src/audio_sdl.cpp
    src/settings.cpp
    src/gl.cpp
    src/render.cpp
    src/render3d.cpp
    src/game.cpp
    src/music.cpp
    src/title_theme.cpp)
target_include_directories(tactics PRIVATE src third_party)
target_compile_options(tactics PRIVATE ${WARN})
target_link_libraries(tactics PRIVATE rules SDL3::SDL3-static)
if(MINGW)
    # One self-contained .exe: no libgcc/libstdc++/winpthread DLLs next to it.
    target_link_options(tactics PRIVATE -static)
endif()

# Game data (fonts, maps) sits next to the executable, the way it will on Steam.
add_custom_command(TARGET tactics POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/data $<TARGET_FILE_DIR:tactics>/data)

# ---------------------------------------------------------------- Tests
enable_testing()
add_executable(map_test tests/map_test.cpp)
target_link_libraries(map_test PRIVATE rules)
target_compile_options(map_test PRIVATE ${WARN})
if(MINGW)
    target_link_options(map_test PRIVATE -static)
endif()
add_test(NAME map_test COMMAND map_test)
