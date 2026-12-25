# Builds the `eng` command line tool. Games build the engine themselves through
# cmake/eng.cmake, so it always matches their compiler, flags and platform.
cmake_minimum_required(VERSION 3.25)
project(eng_sdk LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_executable(eng tools/cli/main.cpp)
target_compile_features(eng PRIVATE cxx_std_20)
target_compile_definitions(eng PRIVATE ENG_SDK_DEFAULT="${CMAKE_CURRENT_SOURCE_DIR}")
