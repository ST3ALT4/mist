cmake_minimum_required(VERSION 3.25)
project(playground LANGUAGES CXX)

# ENG_SDK is passed in by `eng build`.
include("${ENG_SDK}/cmake/eng.cmake")
eng_add_game(playground src/main.cpp)
