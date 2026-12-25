# Engine tests:
#   cmake -S tests -B build/tests -G Ninja && cmake --build build/tests && ctest --test-dir build/tests
cmake_minimum_required(VERSION 3.25)
project(mist_tests LANGUAGES CXX)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()
enable_testing()
# Without any optimisation the collision tests take several times as long.
if(NOT MSVC)
  add_compile_options(-O1)
endif()
include(../cmake/mist.cmake)

add_executable(unit main.cpp animation.cpp attached.cpp audio.cpp collision.cpp ecs.cpp gltf.cpp grid.cpp input.cpp lighting.cpp meshes.cpp settings.cpp slots.cpp text.cpp
  ui.cpp)
target_include_directories(unit PRIVATE ../engine/src) # for the parts games do not see
target_compile_definitions(unit PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_link_libraries(unit PRIVATE mist)
target_compile_definitions(unit PRIVATE FONT_FILE="${MIST_SDK}/templates/game/assets/DejaVuSans.ttf")
target_compile_options(unit PRIVATE -Wall -Wextra)
add_test(NAME unit COMMAND unit -mesh)
add_test(NAME unit_meshes COMMAND unit mesh)

# The command line tool.
add_executable(mist_cli ../tools/cli/main.cpp)
target_compile_definitions(mist_cli PRIVATE MIST_SDK_DEFAULT="" MIST_VERSION="test")
target_compile_options(mist_cli PRIVATE -Wall -Wextra)
add_test(NAME cli COMMAND ${CMAKE_COMMAND} -DMIST=$<TARGET_FILE:mist_cli> -DDIR=${CMAKE_CURRENT_BINARY_DIR}/cli
         -P ${CMAKE_CURRENT_SOURCE_DIR}/cli.cmake)

add_executable(collision_bench EXCLUDE_FROM_ALL collision_bench.cpp) # run by hand
target_include_directories(collision_bench PRIVATE ../engine/src)
target_link_libraries(collision_bench PRIVATE mist)

add_test(NAME headers COMMAND ${CMAKE_COMMAND} -DENGINE=${MIST_SDK}/engine -P ${CMAKE_CURRENT_SOURCE_DIR}/headers.cmake)

mist_add_game(overlay overlay.cpp)
target_link_libraries(overlay PRIVATE SDL3::SDL3) # to send events
add_subdirectory(styles)
add_subdirectory(scenes)
target_compile_definitions(unit PRIVATE SHADERS="${CMAKE_CURRENT_BINARY_DIR}/styles/bin/shaders")
add_dependencies(unit styles_shaders)

# Runs the samples and the test games without a window, losing their surface on the
# way. Any message from the Vulkan validation layers is a failure.
foreach(sample meadow playground diorama slimes)
  add_subdirectory(../samples/${sample} ${sample})
endforeach()
foreach(sample meadow playground diorama slimes overlay styles scenes)
  add_test(NAME ${sample} COMMAND ${sample} --frames 600 --suspend-every 100 --screenshot ${sample}.png)
  set_tests_properties(${sample} PROPERTIES
    ENVIRONMENT SDL_VIDEODRIVER=offscreen
    FAIL_REGULAR_EXPRESSION "VUID;not installed"
    TIMEOUT 60)
endforeach()
