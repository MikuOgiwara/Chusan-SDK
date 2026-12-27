cmake_minimum_required(VERSION 3.20)
project(example_music_volume CXX)

# Where the SDK is. build.bat sets it for you.
set(CHUSAN_SDK "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "The sdk folder")
include("${CHUSAN_SDK}/cmake/chusan_mod.cmake")

chusan_add_mod(example_music_volume main.cpp)
