# Engine tests:
#   cmake -S tests -B build/tests -G Ninja && cmake --build build/tests && ctest --test-dir build/tests
cmake_minimum_required(VERSION 3.25)
project(eng_tests LANGUAGES CXX)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()
enable_testing()
include(../cmake/eng.cmake)

add_executable(unit main.cpp animation.cpp collision.cpp ecs.cpp)
target_link_libraries(unit PRIVATE eng)
target_compile_options(unit PRIVATE -Wall -Wextra)
add_test(NAME unit COMMAND unit)

add_executable(collision_bench EXCLUDE_FROM_ALL collision_bench.cpp) # run by hand
target_link_libraries(collision_bench PRIVATE eng)

# Runs the samples without a window, losing its surface on the way. Any message
# from the Vulkan validation layers is a failure.
add_subdirectory(../samples/meadow meadow)
add_test(NAME meadow COMMAND meadow --frames 60 --suspend-every 20 --screenshot meadow.png)
set_tests_properties(meadow PROPERTIES
  ENVIRONMENT SDL_VIDEODRIVER=offscreen
  FAIL_REGULAR_EXPRESSION "VUID;not installed"
  TIMEOUT 60)

add_subdirectory(../samples/playground playground)
add_test(NAME playground COMMAND playground --frames 600 --suspend-every 200 --screenshot playground.png)
set_tests_properties(playground PROPERTIES
  ENVIRONMENT SDL_VIDEODRIVER=offscreen
  FAIL_REGULAR_EXPRESSION "VUID;not installed"
  TIMEOUT 60)
