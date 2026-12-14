cmake_minimum_required(VERSION 3.20)

project(software_renderer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT APPLE)
    message(FATAL_ERROR "This project currently expects prebuilt SDL3 only on macOS.")
endif()

set(SDL3_PREBUILT_PLATFORM "macos")

if(CMAKE_OSX_ARCHITECTURES)
    list(GET CMAKE_OSX_ARCHITECTURES 0 SDL3_PREBUILT_ARCH)
else()
    set(SDL3_PREBUILT_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
endif()

if(SDL3_PREBUILT_ARCH STREQUAL "aarch64")
    set(SDL3_PREBUILT_ARCH "arm64")
endif()

set(SDL3_PREBUILT_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/prebuilt/SDL3/${SDL3_PREBUILT_PLATFORM}/${SDL3_PREBUILT_ARCH}")
set(SDL3_INCLUDE_DIR "${SDL3_PREBUILT_ROOT}/include")
set(SDL3_RELEASE_LIB "${SDL3_PREBUILT_ROOT}/release/lib/libSDL3.a")
set(SDL3_DEBUG_LIB "${SDL3_PREBUILT_ROOT}/debug/lib/libSDL3.a")

foreach(path IN ITEMS "${SDL3_INCLUDE_DIR}" "${SDL3_RELEASE_LIB}" "${SDL3_DEBUG_LIB}")
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "Missing prebuilt SDL3 asset: ${path}")
    endif()
endforeach()

# Matches Libs in the sdl3.pc that SDL3's install step generates.
set(SDL3_MACOS_SYSTEM_LIBS
    m
    pthread
    "-framework CoreMedia"
    "-framework CoreVideo"
    "-framework Cocoa"
    "-weak_framework UniformTypeIdentifiers"
    "-framework IOKit"
    "-framework ForceFeedback"
    "-framework Carbon"
    "-framework CoreAudio"
    "-framework AudioToolbox"
    "-framework AVFoundation"
    "-framework Foundation"
    "-framework GameController"
    "-framework Metal"
    "-framework QuartzCore"
    "-weak_framework CoreHaptics"
)

add_library(SDL3::SDL3 STATIC IMPORTED GLOBAL)
set_target_properties(SDL3::SDL3 PROPERTIES
    IMPORTED_LOCATION "${SDL3_RELEASE_LIB}"
    IMPORTED_LOCATION_DEBUG "${SDL3_DEBUG_LIB}"
    IMPORTED_LOCATION_RELEASE "${SDL3_RELEASE_LIB}"
    IMPORTED_LOCATION_RELWITHDEBINFO "${SDL3_RELEASE_LIB}"
    IMPORTED_LOCATION_MINSIZEREL "${SDL3_RELEASE_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${SDL3_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES "${SDL3_MACOS_SYSTEM_LIBS}"
)

add_executable(software_renderer
    src/app/main.cpp
    src/core/SoftwareRenderer.cpp
    src/core/Surface.cpp
    src/platform/InputState.cpp
    src/platform/SDLPlatform.cpp
)
target_include_directories(software_renderer PRIVATE src)
target_compile_options(software_renderer PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(software_renderer PRIVATE SDL3::SDL3)
