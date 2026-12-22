cmake_minimum_required(VERSION 3.23)
include("${CMAKE_CURRENT_LIST_DIR}/BuildCache.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/VulkanRoot.cmake")
file(REAL_PATH "${CMAKE_CURRENT_LIST_DIR}/../.." engine)
application_vulkan_root("${VULKAN_SDK}" sdk)
set(ENV{VULKAN_SDK} "${sdk}")
if(NOT configuration MATCHES "^(Debug|Release)$")
    message(FATAL_ERROR "Expected Debug or Release")
endif()
script_build_root("${engine}" cache)
script_generator(generator Release)
if(CMAKE_HOST_WIN32 AND DEFINED ENV{BG2E_SCRIPT_ROOT})
    file(TO_CMAKE_PATH "$ENV{BG2E_SCRIPT_ROOT}/" engine)
endif()
if(NOT DEFINED clean_shaders)
    set(clean_shaders "${clean_build}")
endif()
set(shader_build "${cache}/shaders")
prepare_build_cache("${shader_build}" "${engine}" "${sdk}" "${generator}" "${clean_shaders}")
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${engine}/scripts/sdk/shaders" -B "${shader_build}"
    -G "${generator}" ${generator_options} "-DVULKAN_SDK=${sdk}"
    -DCMAKE_BUILD_TYPE=Release
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${shader_build}" --config Release
    --target bg2e_shader_cache --parallel COMMAND_ERROR_IS_FATAL ANY)
script_generator(generator "${configuration}")
set(build "${cache}/${configuration}")
prepare_build_cache("${build}" "${engine}" "${sdk}" "${generator}" "${clean_build}")
if(generator STREQUAL "Ninja")
    # Application post-build copies share runtime directories.
    set(link_options -DCMAKE_JOB_POOLS=bg2e_package_link=1 -DCMAKE_JOB_POOL_LINK=bg2e_package_link)
endif()
if(distribution)
    set(distribution ON)
    set(target bg2e_distribution)
else()
    set(distribution OFF)
    set(target bg2e)
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${engine}" -B "${build}" -G "${generator}" ${generator_options}
    "-DPRODUCT_DIR=${build}/products" "-DVULKAN_SDK=${sdk}"
    "-DCMAKE_BUILD_TYPE=${configuration}"
    "-DBG2E_PREBUILT_SHADER_DIR=${shader_build}/products" -DBG2E_EXPORT_NATIVE_SDK=ON
    -DBG2E_BUILD_EXAMPLES=OFF -DBG2E_BUILD_TESTS=OFF "-DBG2E_PACKAGE_APPS=${distribution}"
    ${link_options} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --config "${configuration}"
    --target "${target}" --parallel COMMAND_ERROR_IS_FATAL ANY)
