cmake_minimum_required(VERSION 3.25)
project(@NAME@ LANGUAGES CXX)

# ENG_SDK is passed in by `eng build`.
include("${ENG_SDK}/cmake/eng.cmake")
eng_add_game(@NAME@ src/main.cpp)
