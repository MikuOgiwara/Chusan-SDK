cmake_minimum_required(VERSION 3.20)
project(MY_MOD CXX)

# Where the SDK is. build.bat sets it for you.
set(CHUSAN_SDK "SDK_PATH" CACHE PATH "The sdk folder")
include("${CHUSAN_SDK}/cmake/chusan_mod.cmake")

chusan_add_mod(MY_MOD main.cpp)
