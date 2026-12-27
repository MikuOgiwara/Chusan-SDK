# Every example at once. From the sdk folder: build.bat examples
cmake_minimum_required(VERSION 3.20)
project(chusan_examples CXX)

set(CHUSAN_SDK "${CMAKE_CURRENT_LIST_DIR}/.." CACHE PATH "The sdk folder")

foreach(example hello_mod 02_settings 03_draw_text 04_scenes 05_live_counters 06_replace_file
                07_result_time 08_score_display 09_music_volume 10_miss_alert 11_hard_mode 12_restart_key)
    add_subdirectory(${example})
endforeach()
