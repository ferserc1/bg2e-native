# Import the installed native configurations, including IDE builds without presets.
include("${CMAKE_CURRENT_LIST_DIR}/plugins.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/ValidateUnit.cmake")
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/Toolchain.cmake")
if(APPLE AND CMAKE_GENERATOR MATCHES "^(Xcode|Ninja)$")
    set(os macos)
    set(library libbg2e.dylib)
elseif(WIN32 AND CMAKE_GENERATOR STREQUAL "Visual Studio 17 2022" AND cpu STREQUAL "x86_64")
    set(os windows)
    set(library bg2e.dll)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_GENERATOR STREQUAL "Ninja")
    set(os linux)
    set(library libbg2e.so)
else()
    message(FATAL_ERROR "Use Xcode or Ninja on macOS, VS 2022 x64 on Windows, or Ninja on Linux")
endif()
set(sdk "${PROJECT_SOURCE_DIR}/sdk")
set(prefix "${os}_${cpu}")
get_property(multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(multi_config)
    # Xcode and Visual Studio choose the configuration at build time. Keep
    # their original cache entry so adding a unit enables it on reconfigure.
    file(GLOB available CONFIGURE_DEPENDS LIST_DIRECTORIES true
        "${sdk}/platforms/${prefix}_Debug" "${sdk}/platforms/${prefix}_Release")
    set(configs "")
    foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
        if(config MATCHES "^(Debug|Release)$" AND "${sdk}/platforms/${prefix}_${config}" IN_LIST available)
            list(APPEND configs "${config}")
        endif()
    endforeach()
    if(NOT configs)
        message(FATAL_ERROR "No matching SDK for ${prefix} (${CMAKE_CONFIGURATION_TYPES}). Run Add platform for Debug or Release.")
    endif()
    set(CMAKE_CONFIGURATION_TYPES "${configs}")
    set(slot "${prefix}_$<CONFIG>")
else()
    if(NOT CMAKE_BUILD_TYPE MATCHES "^(Debug|Release)$")
        message(FATAL_ERROR "Select Debug or Release for Ninja")
    endif()
    set(configs "${CMAKE_BUILD_TYPE}")
    set(slot "${prefix}_${CMAKE_BUILD_TYPE}")
endif()
message(STATUS "Native SDK ${prefix}: ${configs}")
set(compiler_id "${CMAKE_CXX_COMPILER_ID}")
set(compiler_version "${CMAKE_CXX_COMPILER_VERSION}")
set(deployment_target "${CMAKE_OSX_DEPLOYMENT_TARGET}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${sdk}/version.json")
add_custom_target(validate_sdk
    COMMAND "${CMAKE_COMMAND}" "-Dsdk=${sdk}" "-Dslot=${os}_${cpu}_$<CONFIG>"
        "-Dcompiler_id=${compiler_id}" "-Dcompiler_version=${compiler_version}"
        "-Druntime=${runtime}" "-Ddeployment_target=${deployment_target}"
        -P "${CMAKE_CURRENT_LIST_DIR}/ValidateUnit.cmake"
    VERBATIM)
set(BG2E_INCLUDE_PATH "${sdk}/include")
add_library(bg2e SHARED IMPORTED GLOBAL)
add_dependencies(bg2e validate_sdk)
set(abi_options "")
foreach(config IN LISTS configs)
    set(unit "${sdk}/platforms/${prefix}_${config}")
    validate_application_sdk("${sdk}" "${prefix}_${config}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${unit}/build-info.json" "${unit}/include/bg2e/VersionConfig.hpp"
        "${unit}/include/bg2e/plugin/BuildConfig.hpp")
    include("${unit}/bg2e-sdk.cmake")
    string(TOUPPER "${config}" upper)
    set_property(TARGET bg2e PROPERTY IMPORTED_LOCATION_${upper} "${unit}/lib/${library}")
    if(WIN32)
        set_property(TARGET bg2e PROPERTY IMPORTED_IMPLIB_${upper} "${unit}/lib/bg2e.lib")
    endif()
    foreach(option IN LISTS BG2E_PLUGIN_ABI_OPTIONS)
        list(APPEND abi_options "$<$<CONFIG:${config}>:${option}>")
    endforeach()
endforeach()
set(native_include "${sdk}/platforms/${slot}/include")
set_target_properties(bg2e PROPERTIES
    IMPORTED_CONFIGURATIONS "${configs}"
    INTERFACE_INCLUDE_DIRECTORIES "${native_include};${BG2E_INCLUDE_PATH}"
    BG2E_SDK_INCLUDE_DIRECTORY "${native_include}"
    BG2E_PLUGIN_ABI_OPTIONS "${abi_options}"
    INTERFACE_COMPILE_OPTIONS "${abi_options}"
    MSVC_RUNTIME_LIBRARY "${BG2E_SDK_MSVC_RUNTIME}")

if(APPLE AND CMAKE_GENERATOR STREQUAL "Ninja")
    # The exported engine retains libc++ debug hardening for both Xcode and
    # Ninja builds. Ninja's -g alone leaves it disabled. Match the engine for
    # every C++ consumer, including both hosts and the plugin module.
    target_compile_definitions(bg2e INTERFACE
        "$<$<AND:$<CONFIG:Debug>,$<COMPILE_LANGUAGE:CXX,OBJCXX>>:_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG>")
endif()

if(BG2E_PACKAGE_PLAYER)
    include("${CMAKE_CURRENT_LIST_DIR}/Release.cmake")
    cmake_language(DEFER CALL configure_release_stage)
    set(host_output "${CMAKE_BINARY_DIR}/runtime")
else()
    set(host_output "${PROJECT_SOURCE_DIR}/bin/${slot}")
endif()

function(application_host target)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "src/*.cpp" "src/*.hpp" "src/*.c" "src/*.h")
    if(APPLE)
        add_executable(${target} MACOSX_BUNDLE ${sources})
    else()
        add_executable(${target} ${sources})
    endif()
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${BG2E_INCLUDE_PATH}" ${VULKAN_INCLUDE_PATH} ${SDL2_INCLUDE_DIRS})
    target_link_libraries(${target} PRIVATE bg2e ${VULKAN_LIB} ${SDL2_LIBRARIES})
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${host_output}/$<0:>"
        VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:${target}>")
    if(APPLE)
        target_link_libraries(${target} PRIVATE "-framework AppKit" "-framework Cocoa"
            "-framework Foundation" "-framework UniformTypeIdentifiers")
    endif()
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/cmake/sdk")
    target_compile_definitions(${target} PRIVATE APPLICATION_PLUGIN_ID="${product_id}.plugin")
    add_dependencies(${target} validate_sdk)
    if(NOT BG2E_PACKAGE_PLAYER)
        add_dependencies(${target} stage_scene)
    endif()
    if(NOT target STREQUAL "bg2e_composer")
        # bg2e_add_plugin supplies the Composer dependency.
        bg2e_stage_engine_runtime(APP_TARGET ${target} ENGINE_TARGET bg2e)
    endif()
endfunction()
