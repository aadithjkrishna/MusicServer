cmake_minimum_required(VERSION 3.16)

project(MediaServerProject VERSION 1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(SOURCES
    src/main.cpp
    # src/server.cpp
    # src/client.cpp
    src/YTDownloader.cpp
)

add_executable(media_app ${SOURCES})

target_include_directories(media_app PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

set_target_properties(media_app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/bin
)