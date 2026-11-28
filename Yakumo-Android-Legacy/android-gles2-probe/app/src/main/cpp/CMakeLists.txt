cmake_minimum_required(VERSION 3.18.1)
project(yakumo_gles2_probe LANGUAGES C CXX)

set(NATIVE_APP_GLUE
    "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c")

add_library(yakumo_gles2_probe SHARED
    main.cpp
    "${NATIVE_APP_GLUE}")

target_include_directories(yakumo_gles2_probe PRIVATE
    "${ANDROID_NDK}/sources/android/native_app_glue")

target_compile_features(yakumo_gles2_probe PRIVATE cxx_std_17)
target_compile_options(yakumo_gles2_probe PRIVATE -Wall -Wextra)

target_link_libraries(yakumo_gles2_probe
    android
    log
    EGL
    GLESv2)
