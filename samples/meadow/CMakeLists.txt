cmake_minimum_required(VERSION 3.25)
project(meadow LANGUAGES CXX)

# ENG_SDK is passed in by `eng build`.
include("${ENG_SDK}/cmake/eng.cmake")
eng_add_game(meadow src/main.cpp)
