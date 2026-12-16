# Script-mode regression checks. No generator, compiler or installed SDK needed.
cmake_minimum_required(VERSION 3.23)
include("${CMAKE_CURRENT_LIST_DIR}/Payload.cmake")
if(DEFINED check_unit)
    sdk_validate_unit("${check_unit}" "${platform}")
    return()
endif()

string(RANDOM LENGTH 20 token)
set(unit "${CMAKE_CURRENT_BINARY_DIR}/sdk fixture ñ-${token}")
if(EXISTS "${unit}" OR IS_SYMLINK "${unit}")
    message(FATAL_ERROR "Fixture directory already exists")
endif()
set(shared include/bg2e/plugin/BuildConfig.hpp include/bg2e/VersionConfig.hpp
    bg2e-sdk.cmake build-info.json shaders/draw/raster/gbuffer.frag.spv
    shaders/bake/uv_surface/surface.frag.spv)
set(linux lib/libbg2e.so)
set(windows lib/bg2e.dll lib/bg2e.lib lib/SDL2.dll)
set(macos lib/libSDL2-2.0.0.dylib lib/libbg2e.dylib lib/libMoltenVK.dylib lib/libvulkan.1.dylib
    share/vulkan/icd.d/MoltenVK_icd.json shaders/draw/raster/gbuffer.frag.metallib
    shaders/bake/uv_surface/surface.frag.metallib)
foreach(path IN LISTS shared linux windows macos)
    file(WRITE "${unit}/${path}" "fixture")
endforeach()
file(WRITE "${unit}/share/vulkan/icd.d/MoltenVK_icd.json"
    [=[{"ICD":{"library_path":"../../../lib/libMoltenVK.dylib"}}]=])
file(WRITE "${unit}/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json"
    [=[{"layer":{"library_path":"../../../lib/libVkLayer_khronos_validation.dylib"}}]=])
file(WRITE "${unit}/lib/libVkLayer_khronos_validation.dylib" "fixture")
list(APPEND macos share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json lib/libVkLayer_khronos_validation.dylib)
foreach(os linux windows macos)
    sdk_validate_unit("${unit}" "${os}")
    foreach(path IN LISTS shared ${os})
        file(RENAME "${unit}/${path}" "${unit}/hidden")
        execute_process(COMMAND "${CMAKE_COMMAND}" "-Dcheck_unit=${unit}" "-Dplatform=${os}"
            -P "${CMAKE_CURRENT_LIST_FILE}" RESULT_VARIABLE status ERROR_VARIABLE error)
        file(RENAME "${unit}/hidden" "${unit}/${path}")
        if(path MATCHES "libSDL2")
            string(FIND "${error}" "SDL2 runtime" found)
        else()
            string(FIND "${error}" "${path}" found)
        endif()
        if(status STREQUAL "0" OR found EQUAL -1)
            message(FATAL_ERROR "Missing diagnostic for ${os} ${path}: ${error}")
        endif()
    endforeach()
endforeach()
file(REMOVE_RECURSE "${unit}")
message(STATUS "Native SDK file checks passed")
