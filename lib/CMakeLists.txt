cmake_minimum_required(VERSION 3.23)  # 3.23 required by FidelityFX SDK

project(bg2e VERSION "${BG2E_VERSION}" LANGUAGES C CXX)

include("${CMAKE_SOURCE_DIR}/cmake/utils.cmake")

set(CMAKE_CXX_STANDARD 20)

# Compiled dependencies
# - BG2E_THIRD_PARTY_INCLUDE_PATH
# - BG2E_THIRD_PARTY_SRC
include("${CMAKE_CURRENT_LIST_DIR}/cmake/deps.cmake")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
find_package(SDL2 REQUIRED)

# bg2e variables
set(BG2E_TARGET_NAME bg2e)

file(GLOB_RECURSE BG2E_INCLUDE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
)
file(GLOB_RECURSE BG2E_SRC_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
if(APPLE)
    file(GLOB_RECURSE BG2E_MM_SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.mm"
    )
endif()

# Compile the adapter separately so Jolt usage requirements stay local to it.
include("${CMAKE_CURRENT_LIST_DIR}/cmake/jolt.cmake")
list(REMOVE_ITEM BG2E_SRC_FILES "${CMAKE_CURRENT_SOURCE_DIR}/src/bg2e/physics/World.cpp")

# bg2e library
add_library(${BG2E_TARGET_NAME} SHARED
    ${BG2E_SRC_FILES}
    ${BG2E_THIRD_PARTY_SRC}
    ${BG2E_MM_SRC_FILES}
)

# Refresh HEAD on incremental builds and only rewrite the header when it changes.
find_package(Git QUIET)
set(BG2E_COMMIT_HEADER "${CMAKE_CURRENT_BINARY_DIR}/version/$<CONFIG>/GitCommit.hpp")
add_custom_target(bg2e_git_commit
    COMMAND "${CMAKE_COMMAND}"
        "-DBG2E_GIT_EXECUTABLE=${GIT_EXECUTABLE}"
        "-DBG2E_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "-DBG2E_COMMIT_HEADER=${BG2E_COMMIT_HEADER}"
        -P "${CMAKE_SOURCE_DIR}/cmake/git_commit.cmake"
    BYPRODUCTS "${BG2E_COMMIT_HEADER}"
    VERBATIM
)
add_dependencies(${BG2E_TARGET_NAME} bg2e_git_commit)
target_compile_definitions(${BG2E_TARGET_NAME} PRIVATE
    "BG2E_BUILD_TYPE=\"$<IF:$<CONFIG:Debug>,debug,release>\""
)
target_include_directories(${BG2E_TARGET_NAME} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/version/$<CONFIG>"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    ${BG2E_THIRD_PARTY_INCLUDE_PATH}
    ${VULKAN_INCLUDE_PATH}
    ${VMA_INCLUDE_PATH}
    ${SDL2_INCLUDE_DIRS}
)

bg2e_configure_plugin_sdk(${BG2E_TARGET_NAME})

# GTK (Linux only, required for NFD and UI scale detection)
if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK3 REQUIRED gtk+-3.0)

    target_include_directories(${BG2E_TARGET_NAME} PRIVATE ${GTK3_INCLUDE_DIRS})
    target_link_libraries(${BG2E_TARGET_NAME} PRIVATE ${GTK3_LIBRARIES})
    target_compile_options(${BG2E_TARGET_NAME} PRIVATE ${GTK3_CFLAGS_OTHER})

    find_package(OpenGL REQUIRED)
    target_link_libraries(${BG2E_TARGET_NAME} PRIVATE OpenGL::GL)

    # Wayland: used to calculate the UI scale factor
    pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
    target_link_libraries(${BG2E_TARGET_NAME} PRIVATE PkgConfig::WAYLAND_CLIENT)
elseif(APPLE)
    # Keep the engine loadable on systems predating MetalFX. Runtime checks gate
    # temporal scaling; the bridge uses manual Objective-C resource ownership.
    target_link_options(${BG2E_TARGET_NAME} PRIVATE "SHELL:-weak_framework MetalFX")
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/bg2e/gpu/metal/MetalFXBridge.mm"
        PROPERTIES COMPILE_OPTIONS "-fno-objc-arc;-fobjc-exceptions;-fblocks")
    target_link_libraries(${BG2E_TARGET_NAME} PRIVATE
        "-framework UniformTypeIdentifiers"
        "-framework Cocoa"
        "-framework AppKit"
        "-framework Metal"
        "-framework QuartzCore"
        "-framework OpenGL"
        "-framework Foundation"
        "-framework CoreServices"
    )
else()
    target_link_libraries(${BG2E_TARGET_NAME} PRIVATE "opengl32.lib")
endif()

target_link_libraries(${BG2E_TARGET_NAME} PRIVATE bg2e_physics)
target_link_libraries(${BG2E_TARGET_NAME} PRIVATE bg2e_manifold ${CMAKE_DL_LIBS})
target_link_libraries(${BG2E_TARGET_NAME} PRIVATE ${SDL2_LIBRARIES})
target_link_libraries(${BG2E_TARGET_NAME} PRIVATE ${VULKAN_LIB})

if(NOT APPLE)
    target_include_directories(${BG2E_TARGET_NAME} PRIVATE ${BG2E_FFX_INCLUDE_PATH})
    target_link_libraries(${BG2E_TARGET_NAME} PRIVATE ${BG2E_FFX_LINK_LIBRARIES})
endif()


set_target_properties(${BG2E_TARGET_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${PRODUCT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PRODUCT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${PRODUCT_DIR}"
)

if(APPLE)
    set_target_properties(${BG2E_TARGET_NAME} PROPERTIES
        MACOSX_RPATH TRUE
        INSTALL_NAME_DIR "@rpath"
        BUILD_WITH_INSTALL_NAME_DIR TRUE
        INSTALL_RPATH "@executable_path/../lib"
        BUILD_WITH_INSTALL_RPATH TRUE
    )
endif()

# Canonical engine libraries: retain relative draw/bake paths on both backends.
set(DST_SHADER_DIR "${PRODUCT_DIR}/shaders")
if(BG2E_PREBUILT_SHADER_DIR)
    add_custom_target(${BG2E_TARGET_NAME}_paired_shaders ALL
        COMMAND ${CMAKE_COMMAND} "-Dsource=${BG2E_PREBUILT_SHADER_DIR}"
            "-Ddestination=${DST_SHADER_DIR}" -P "${CMAKE_SOURCE_DIR}/scripts/sdk/SyncShaders.cmake"
        VERBATIM)
    add_dependencies(${BG2E_TARGET_NAME} ${BG2E_TARGET_NAME}_paired_shaders)
else()
    compile_paired_shader_tree(
        ${BG2E_TARGET_NAME}
        "${VULKAN_SDK}"
        "${CMAKE_SOURCE_DIR}/shaders/src/draw"
        "${DST_SHADER_DIR}/draw"
    )
    compile_paired_shader_tree(
        ${BG2E_TARGET_NAME}
        "${VULKAN_SDK}"
        "${CMAKE_SOURCE_DIR}/shaders/src/bake"
        "${DST_SHADER_DIR}/bake"
    )
endif()
# Direct installs retain the same paths as development/app/standalone resources.
install(DIRECTORY "${DST_SHADER_DIR}/draw" "${DST_SHADER_DIR}/bake"
    DESTINATION shaders COMPONENT RuntimeShaders
    FILES_MATCHING PATTERN "*.spv" PATTERN "*.metallib")

# Exported variables
set(BG2E_LIB_TARGET ${BG2E_TARGET_NAME} PARENT_SCOPE)
set(BG2E_RUNTIME_BINARY "$<TARGET_FILE:${BG2E_TARGET_NAME}>" PARENT_SCOPE)
set(BG2E_INCLUDE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/include" PARENT_SCOPE)
set(BG2E_SHADER_DIR ${DST_SHADER_DIR} PARENT_SCOPE)

install(FILES
    "${BG2E_MANIFOLD_DIR}/LICENSE"
    "${BG2E_MANIFOLD_DIR}/THIRD_PARTY_NOTICES.txt"
    DESTINATION licenses/manifold
    COMPONENT Distribution
)
