cmake_minimum_required(VERSION 3.20)
project(ExAnimaSandbox LANGUAGES CXX)

add_executable(exanima-sandbox
    src/main.cpp
    src/arena.cpp
    src/episode.cpp
)
target_compile_features(exanima-sandbox PRIVATE cxx_std_17)
set_target_properties(exanima-sandbox PROPERTIES CXX_EXTENSIONS OFF)

if(WIN32)
    target_sources(exanima-sandbox PRIVATE src/window.cpp)
    target_compile_definitions(exanima-sandbox PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(exanima-sandbox PRIVATE user32 gdi32 comdlg32)
    if(MINGW)
        target_link_options(exanima-sandbox PRIVATE -municode)
    endif()
endif()

if(MSVC)
    target_compile_options(exanima-sandbox PRIVATE /W4 /permissive-)
else()
    target_compile_options(exanima-sandbox PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(sandbox-arena-test tests/arena_spacing.cpp src/arena.cpp)
    target_compile_features(sandbox-arena-test PRIVATE cxx_std_17)
    target_include_directories(sandbox-arena-test PRIVATE src)
    add_test(NAME sandbox_arena_spacing COMMAND sandbox-arena-test)
    add_executable(sandbox-recorded-replay-test tests/recorded_replay.cpp src/episode.cpp src/arena.cpp)
    target_compile_features(sandbox-recorded-replay-test PRIVATE cxx_std_17)
    target_include_directories(sandbox-recorded-replay-test PRIVATE src)
    add_test(NAME sandbox_recorded_replay COMMAND sandbox-recorded-replay-test)
    add_test(NAME sandbox_episode_replay
        COMMAND ${CMAKE_COMMAND}
            "-DSANDBOX=$<TARGET_FILE:exanima-sandbox>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/episode_replay.cmake"
    )
endif()
