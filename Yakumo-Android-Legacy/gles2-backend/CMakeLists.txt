cmake_minimum_required(VERSION 3.18.1)
project(yakumo_gles2_backend LANGUAGES CXX)

if(NOT DEFINED YAKUMO_SOURCE_DIR)
    message(FATAL_ERROR "Set YAKUMO_SOURCE_DIR to the pinned Yakumo upstream checkout")
endif()

add_library(yakumo_gles2_backend STATIC
    gles2_renderer.cpp
    gles2_render_bridge.cpp
    gles2_texture_decode.cpp
)

target_include_directories(yakumo_gles2_backend PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${YAKUMO_SOURCE_DIR}/profiles/mhp3rd/host/gpu"
    "${YAKUMO_SOURCE_DIR}/include"
)

target_compile_features(yakumo_gles2_backend PUBLIC cxx_std_20)
target_compile_options(yakumo_gles2_backend PRIVATE -Wall -Wextra -Wconversion)
target_link_libraries(yakumo_gles2_backend PUBLIC GLESv2)
