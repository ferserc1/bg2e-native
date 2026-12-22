cmake_minimum_required(VERSION 3.23)  # 3.23 required by FidelityFX SDK

# Set the deployment target before project() initializes the Apple toolchain.
# metal-cpp supports older systems; its SDK version is not a runtime minimum.
# Support macOS Tahoe (26), the release preceding the current macOS 27 toolchain.
if(CMAKE_HOST_APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        if(NOT "$ENV{MACOSX_DEPLOYMENT_TARGET}" STREQUAL "")
            set(CMAKE_OSX_DEPLOYMENT_TARGET "$ENV{MACOSX_DEPLOYMENT_TARGET}" CACHE STRING
                "Minimum macOS version" FORCE)
        else()
            set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING
                "Minimum macOS version" FORCE)
        endif()
    endif()
    if(CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS "26.0")
        message(FATAL_ERROR "bg2e requires a macOS deployment target of 26.0 or newer")
    endif()
endif()

include(cmake/Versions.cmake)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/version.json")
bg2e_read_versions("${CMAKE_CURRENT_SOURCE_DIR}/version.json" BG2E)
project(bg2e_native VERSION "${BG2E_ENGINE}")

set(BG2E_VERSION "${BG2E_ENGINE}")
set(BG2E_VERSION_MAJOR "${BG2E_ENGINE_MAJOR}")
set(BG2E_VERSION_MINOR "${BG2E_ENGINE_MINOR}")
set(BG2E_VERSION_RELEASE "${BG2E_ENGINE_PATCH}")

set(CMAKE_CXX_STANDARD 20)

# VulkanSDK path
set(VULKAN_SDK "$ENV{VULKAN_SDK}" CACHE PATH "Path to VulkanSDK")
if(WIN32)
    set(PLATFORM_NAME "windows")
elseif(APPLE)
    set(PLATFORM_NAME "macos")
else()
    set(PLATFORM_NAME "linux")
endif()

# Validate VulkanSDK
if(NOT VULKAN_SDK OR NOT EXISTS "${VULKAN_SDK}")
    message(FATAL_ERROR
        "\nVulkanSDK not configured. VULKAN_SDK variable not set.\n"
        "Please, set the VulkanSDK path manually:\n"
        "  -DVULKAN_SDK=/path/to/VulkanSDK\n\n"
    )
endif()
message(STATUS "Vulkan SDK found at: ${VULKAN_SDK}")

# Find SDL2
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
find_package(SDL2 REQUIRED)

# Find Vulkan
find_package(Vulkan REQUIRED)

# Output directory
set(PRODUCT_DIR "${CMAKE_SOURCE_DIR}/bin/${PLATFORM_NAME}" CACHE PATH "Runtime output directory")
file(MAKE_DIRECTORY "${PRODUCT_DIR}")
set(ASSETS_PATH "${CMAKE_SOURCE_DIR}/assets")


if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()

# Disable automatic codesign in macOS
set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO")
set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO")
set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "")
set(CMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "")
set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Manual")

# Schedule individual translation units, including files with distinct /Fo paths.
# Traditional /MP only parallelizes files within each MSBuild metadata batch.
if(MSVC AND CMAKE_GENERATOR MATCHES "^Visual Studio")
    foreach(PROPERTY IN ITEMS UseMultiToolTask EnforceProcessCountAcrossBuilds)
        if(NOT CMAKE_VS_GLOBALS MATCHES "(^|;)${PROPERTY}=")
            list(APPEND CMAKE_VS_GLOBALS "${PROPERTY}=true")
        endif()
    endforeach()
endif()

# Retain /MP as a fallback when MultiToolTask is explicitly disabled. The MTT
# scheduler disables compiler-level /MP and shares the logical-CPU budget instead.
if (MSVC)
    add_compile_options(/MP)
endif()

# Exported macOS Debug SDKs historically use Xcode's libc++ debug hardening.
# Retain the same ABI when the script builds use Ninja.
if(APPLE AND CMAKE_GENERATOR STREQUAL "Ninja" AND BG2E_EXPORT_NATIVE_SDK)
    add_compile_definitions("$<$<AND:$<CONFIG:Debug>,$<COMPILE_LANGUAGE:CXX,OBJCXX>>:_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG>")
endif()

add_subdirectory(lib)
if(BG2E_EXPORT_NATIVE_SDK)
    include(scripts/sdk/NativeProducts.cmake)
endif()
if(NOT BG2E_EXPORT_NATIVE_SDK OR BG2E_PACKAGE_APPS)
    add_subdirectory(apps)
endif()
option(BG2E_BUILD_EXAMPLES "Build example applications" ON)
option(BG2E_BUILD_TESTS "Build test applications" ON)
option(BG2E_PACKAGE_APPS "Enable application distribution install rules" OFF)
if(BG2E_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(BG2E_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(BG2E_PACKAGE_APPS)
    include(cmake/package_apps.cmake)
endif()


