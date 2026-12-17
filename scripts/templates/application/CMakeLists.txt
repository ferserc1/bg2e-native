cmake_minimum_required(VERSION 3.23)
if(CMAKE_HOST_APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
    set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "Minimum macOS version")
endif()
project(Application LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC AND CMAKE_GENERATOR MATCHES "^Visual Studio")
    # Schedule source files in parallel and share the process budget across projects.
    foreach(property IN ITEMS UseMultiToolTask EnforceProcessCountAcrossBuilds)
        if(NOT CMAKE_VS_GLOBALS MATCHES "(^|;)${property}=")
            list(APPEND CMAKE_VS_GLOBALS "${property}=true")
        endif()
    endforeach()
    # MSVC can still compile in parallel when MultiToolTask is disabled.
    add_compile_options(/MP)
endif()
set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO")
set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO")
set(VULKAN_SDK "$ENV{VULKAN_SDK}" CACHE PATH "Native Vulkan SDK")
include("${PROJECT_SOURCE_DIR}/cmake/sdk/VulkanRoot.cmake")
application_vulkan_root("${VULKAN_SDK}" VULKAN_SDK)
set(ENV{VULKAN_SDK} "${VULKAN_SDK}")
list(PREPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake/sdk")
find_package(SDL2 MODULE REQUIRED)
find_package(Vulkan MODULE REQUIRED)
include(ApplicationSdk)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/application.json")
include(Product)
read_product("${PROJECT_SOURCE_DIR}/application.json")
add_custom_target(stage_scene
    COMMAND "${CMAKE_COMMAND}" "-Droot=${PROJECT_SOURCE_DIR}"
        "-Doutput=${PROJECT_SOURCE_DIR}/bin/${slot}"
        -P "${PROJECT_SOURCE_DIR}/cmake/sdk/StageScene.cmake"
    VERBATIM)

add_subdirectory(apps/composer)
add_subdirectory(apps/player)
file(GLOB_RECURSE components CONFIGURE_DEPENDS "plugin/src/*.cpp" "plugin/src/*.hpp"
    "plugin/src/*.c" "plugin/src/*.h")
bg2e_add_plugin(TARGET_NAME application_plugin APP_TARGET bg2e_composer ENGINE_TARGET bg2e
    SOURCES ${components} INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/shared" "${PROJECT_SOURCE_DIR}/plugin/src")
add_dependencies(application_plugin validate_sdk)
if(APPLE)
    set(player_plugins "$<TARGET_FILE_DIR:bg2e_player>/../Resources/plugins")
    add_custom_target(player_plugin_deploy
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${player_plugins}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:application_plugin>"
            "${player_plugins}/$<TARGET_FILE_NAME:application_plugin>"
        DEPENDS application_plugin VERBATIM)
    add_dependencies(bg2e_player player_plugin_deploy)
    add_custom_target(deploy_plugins DEPENDS application_plugin_deploy player_plugin_deploy)
else()
    add_dependencies(bg2e_player application_plugin_deploy)
    add_custom_target(deploy_plugins DEPENDS application_plugin_deploy)
endif()
