cmake_minimum_required(VERSION 3.27)
project(chunithm_mods VERSION 0.1.0 LANGUAGES CXX)

include(CheckIPOSupported)
include(FetchContent)

option(STATIC_MSVC_RUNTIME "Static link MSVC runtime" OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_SYSTEM_PROCESSOR "i386")
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "Embedded")
if (STATIC_MSVC_RUNTIME)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# safetyhook
set(SAFETYHOOK_FETCH_ZYDIS ON)
FetchContent_Declare(
    safetyhook
    GIT_REPOSITORY "https://github.com/cursey/safetyhook.git"
    GIT_TAG "c3f3f306a0f12d1811c0b713ad2ed2a8ddc6cf55" # v0.6.9
)
FetchContent_MakeAvailable(safetyhook)

# spdlog
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY "https://github.com/gabime/spdlog.git"
    GIT_TAG "79524ddd08a4ec981b7fea76afd08ee05f83755d" # v1.17.0
)
FetchContent_MakeAvailable(spdlog)

# imgui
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

# steamworks
add_library(steamworks INTERFACE)
target_link_libraries(steamworks INTERFACE steam_api)
target_link_directories(steamworks INTERFACE vendor/steamworks/lib)
target_include_directories(steamworks INTERFACE vendor/steamworks/include)

check_ipo_supported(RESULT IPO_SUPPORTED)
if (IPO_SUPPORTED)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
endif ()

add_subdirectory(modlib)
include_directories(modlib/include)

add_subdirectory(internal-level-sort)
add_subdirectory(credit-clock)
add_subdirectory(premium-freeish)
add_subdirectory(steamworks-c2c)
add_subdirectory(show-all-charters)
add_subdirectory(steam-game-recording)
