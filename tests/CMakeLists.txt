# Checks of the SDK itself; not needed to write a mod.
#   cmake -B build -A Win32
#   cmake --build build --config Release
#   build\Release\headers_test.exe
#   build\Release\draw_test.exe picture.bmp
#   build\Release\exe_test.exe <chusanApp.exe>      once per version
cmake_minimum_required(VERSION 3.20)
project(chusan_sdk_tests CXX)
set(CMAKE_CXX_STANDARD 17)

set(E ../../recipe-engine)
set(TESTS headers_test draw_test)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${E}/engine.cpp)
    list(APPEND TESTS exe_test)
endif()
foreach(test ${TESTS})
    add_executable(${test} ${test}.cpp)
    target_include_directories(${test} PRIVATE ../include)
    target_compile_options(${test} PRIVATE /utf-8 /W3 /EHsc)
endforeach()

if(TARGET exe_test)
    target_sources(exe_test PRIVATE ${E}/engine.cpp ${E}/recipe.cpp ${E}/image.cpp ${E}/pattern_scan.cpp)
    target_include_directories(exe_test PRIVATE ${E} ${E}/vendor)
    get_filename_component(R ${E}/recipes.json ABSOLUTE)
    target_compile_definitions(exe_test PRIVATE RECIPES="${R}")
    set_target_properties(exe_test PROPERTIES CXX_STANDARD 20)
    # exe_test maps the game at 0x400000: the test itself must be elsewhere.
    target_link_options(exe_test PRIVATE /BASE:0x10000000 /DYNAMICBASE:NO)
endif()
