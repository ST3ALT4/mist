# Builds the `mist` command line tool. Games build the engine themselves through
# cmake/mist.cmake, so it always matches their compiler, flags and platform.
cmake_minimum_required(VERSION 3.25)
project(mist_sdk VERSION 0.3.0 LANGUAGES CXX) # the release this is, or the next one
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_executable(mist tools/cli/main.cpp)
target_compile_features(mist PRIVATE cxx_std_20)
target_compile_definitions(mist PRIVATE MIST_SDK_DEFAULT="${CMAKE_CURRENT_SOURCE_DIR}"
  MIST_VERSION="${PROJECT_VERSION}")
