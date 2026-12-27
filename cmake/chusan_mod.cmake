# chusan_add_mod(<name> <sources...>): builds <name>.dll, ready for mods\.
# Everything a mod needs is set here: 32-bit check, C++17, the SDK headers,
# UTF-8 sources, and a static C++ runtime (players need nothing installed).

set(CHUSAN_SDK_INCLUDE "${CMAKE_CURRENT_LIST_DIR}/../include")

function(chusan_add_mod name)
    if(NOT MSVC)
        message(FATAL_ERROR "Mods are built with Visual Studio (MSVC).")
    endif()
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
        message(FATAL_ERROR
            "The game is 32-bit but this build is 64-bit: the game could not load the mod. "
            "Use build.bat, or configure in a new folder with: cmake -B build32 -A Win32")
    endif()
    add_library(${name} SHARED ${ARGN})
    target_include_directories(${name} PRIVATE "${CHUSAN_SDK_INCLUDE}")
    target_compile_options(${name} PRIVATE /utf-8 /W3)
    set_target_properties(${name} PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endfunction()
