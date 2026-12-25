cmake_minimum_required(VERSION 3.25)
project(@NAME@ LANGUAGES CXX)

# MIST_SDK is passed in by `mist build`.
include("${MIST_SDK}/cmake/mist.cmake")
mist_add_game(@NAME@ src/main.cpp src/level.cpp)
