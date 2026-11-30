cmake_minimum_required(VERSION 3.20)

# CMake initializes Apple deployment defaults during the first project() call.
# Explicit settings and toolchains retain ownership of their target platform.
if (CMAKE_HOST_APPLE AND (NOT CMAKE_SYSTEM_NAME OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        AND NOT CMAKE_TOOLCHAIN_FILE AND "$ENV{CMAKE_TOOLCHAIN_FILE}" STREQUAL ""
        AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET AND "$ENV{MACOSX_DEPLOYMENT_TARGET}" STREQUAL "")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment target")
endif ()

project(haptics VERSION 0.1.0 LANGUAGES NONE)

include("${CMAKE_CURRENT_SOURCE_DIR}/HuxerUIProject.cmake")
if (HUXERUI_PROJECT_PLAN_ONLY)
    return()
endif ()

set(LIBRARY_SOURCE_FILES src/haptics.cpp)
if (ANDROID)
    list(APPEND LIBRARY_SOURCE_FILES platform/android/src/main/cpp/android_haptics.cpp)
elseif (IOS)
    if (NOT HUXERUI_LIBRARY_GRAPH_ONLY)
        enable_language(OBJCXX)
    endif ()
    list(APPEND LIBRARY_SOURCE_FILES platform/ios/src/ios_haptics.mm)
elseif (APPLE)
    list(APPEND LIBRARY_SOURCE_FILES platform/macos/src/macos_haptics.mm)
else ()
    list(APPEND LIBRARY_SOURCE_FILES src/haptics_unavailable.cpp)
endif ()

huxerui_add_library(huxerui_haptics
        SOURCES
            ${LIBRARY_SOURCE_FILES}
        RESOURCES
            resources
        RESOURCE_NAMESPACE
            huxerui_haptics
)

add_library(HuxerUI::Haptics ALIAS huxerui_haptics)

if (HUXERUI_LIBRARY_GRAPH_ONLY)
    return()
endif ()

target_include_directories(huxerui_haptics PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:include>"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

if (APPLE)
    target_compile_options(huxerui_haptics PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
endif ()
if (IOS)
    target_link_libraries(huxerui_haptics PRIVATE "-framework CoreHaptics")
endif ()
