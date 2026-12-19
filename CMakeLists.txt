cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(gd-shadowrec VERSION 1.4.14)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${PROJECT_NAME} SHARED ${SOURCES})

# Ensure miniaudio.h is available in CI or fresh clones without manual download
if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/miniaudio.h")
    set(MINIAUDIO_DIR "${CMAKE_CURRENT_BINARY_DIR}/miniaudio_inc")
    set(MINIAUDIO_HEADER "${MINIAUDIO_DIR}/miniaudio.h")
    if (NOT EXISTS "${MINIAUDIO_HEADER}")
        file(MAKE_DIRECTORY "${MINIAUDIO_DIR}")
        message(STATUS "Downloading miniaudio.h (v0.11.21)...")
        file(DOWNLOAD
            "https://raw.githubusercontent.com/mackron/miniaudio/0.11.21/miniaudio.h"
            "${MINIAUDIO_HEADER}"
            SHOW_PROGRESS
            STATUS MA_DL_STATUS
        )
        list(GET MA_DL_STATUS 0 MA_DL_CODE)
        if (NOT MA_DL_CODE EQUAL 0)
            message(FATAL_ERROR "Failed to download miniaudio.h: ${MA_DL_STATUS}")
        endif()
    endif()
    target_include_directories(${PROJECT_NAME} PRIVATE "${MINIAUDIO_DIR}")
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK!")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})

if (WIN32)
    target_link_libraries(${PROJECT_NAME} opengl32 winmm ole32 avrt)
endif()
