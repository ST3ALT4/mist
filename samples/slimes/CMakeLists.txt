cmake_minimum_required(VERSION 3.25)
project(slimes LANGUAGES CXX)

# MIST_SDK is passed in by `mist build`.
include("${MIST_SDK}/cmake/mist.cmake")
mist_add_game(slimes src/main.cpp src/level.cpp src/menu.cpp src/objects.cpp)
