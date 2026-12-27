cmake_minimum_required(VERSION 3.27)
project(show_all_charters VERSION 0.1.2 LANGUAGES CXX)

add_library(${PROJECT_NAME} SHARED src/dllmain.cpp)
target_precompile_headers(${PROJECT_NAME} PRIVATE <spdlog/spdlog.h>)
target_link_libraries(${PROJECT_NAME} PRIVATE safetyhook spdlog)
target_include_directories(${PROJECT_NAME} PUBLIC ../vendor)
target_compile_definitions(${PROJECT_NAME} PRIVATE
    "META_PROJECT_VERSION=\"${PROJECT_VERSION}\""
)
