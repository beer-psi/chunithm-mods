cmake_minimum_required(VERSION 3.27)
project(steamworks_c2c VERSION 0.1.2 LANGUAGES CXX)

add_library(${PROJECT_NAME} SHARED
    src/dllmain.cpp
    src/config.cpp
    src/chuni.cpp
    src/iat-hook.cpp
    src/lobby-codes.cpp
    src/gui.cpp
    src/virtual-socket.cpp
    src/virtual-socket-debug.cpp)
target_precompile_headers(${PROJECT_NAME} PRIVATE <spdlog/spdlog.h>)
target_link_libraries(${PROJECT_NAME} PRIVATE
    safetyhook steamworks imgui ws2_32 spdlog)
target_include_directories(${PROJECT_NAME} PUBLIC ../vendor)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    "META_PROJECT_VERSION=\"${PROJECT_VERSION}\""
)
