cmake_minimum_required(VERSION 3.27)
project(steamworks_c2c VERSION 0.1.2 LANGUAGES CXX)

add_library(steamworks INTERFACE)
target_link_libraries(steamworks INTERFACE steam_api)
target_link_directories(steamworks INTERFACE ../vendor/steamworks/lib)
target_include_directories(steamworks INTERFACE ../vendor/steamworks/include)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY "https://github.com/ocornut/imgui.git"
    GIT_TAG "dbb5eeaadffb6a3ba6a60de1290312e5802dba5a" # v1.91.8
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx9.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
)
target_include_directories(
    imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)

FetchContent_Declare(
    spdlog
    GIT_REPOSITORY "https://github.com/gabime/spdlog.git"
    GIT_TAG "79524ddd08a4ec981b7fea76afd08ee05f83755d" # v1.17.0
)
FetchContent_MakeAvailable(spdlog)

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
