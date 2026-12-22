# Internal entry point. The caller supplies an existing, private scratch parent
# and a new stage path below it. Only a successful stage may be published.
cmake_minimum_required(VERSION 3.23)
include("${CMAKE_CURRENT_LIST_DIR}/Payload.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/BuildCache.cmake")
file(REAL_PATH "${CMAKE_CURRENT_LIST_DIR}/../.." engine)

function(source_state output)
    set(id null)
    if(EXISTS "${engine}/.git")
        execute_process(COMMAND git -C "${engine}" rev-parse --verify HEAD
            OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
            RESULT_VARIABLE status)
        if(status STREQUAL "0" AND head MATCHES "^[0-9a-f]+$")
            set(id "\"${head}\"")
        endif()
    endif()
    # Local change guard only. Never persist or compare this across exports.
    file(GLOB_RECURSE inputs RELATIVE "${engine}" "${engine}/lib/*" "${engine}/assets/*"
        "${engine}/shaders/src/*" "${engine}/cmake/*" "${engine}/scripts/sdk/*"
        "${engine}/doc/*" "${engine}/scripts/templates/*" "${engine}/apps/bg2e_composer/src/*"
        "${engine}/apps/bg2e_player/src/*" "${engine}/apps/third_party/cpp-httplib/*")
    list(FILTER inputs EXCLUDE REGEX "^doc/(.*/)?([.]obsidian/|[.]DS_Store$)")
    set(state "${id}")
    foreach(input IN LISTS inputs ITEMS CMakeLists.txt version.json LICENSE scripts/linux_deploy_deps.sh)
        file(TIMESTAMP "${engine}/${input}" modified "%s.%f" UTC)
        file(SIZE "${engine}/${input}" bytes)
        list(APPEND state "${input}|${modified}|${bytes}")
    endforeach()
    set(${output} "${state}" PARENT_SCOPE)
    set(commit "${id}" PARENT_SCOPE)
endfunction()

function(export_common stage)
    file(COPY "${engine}/version.json" "${engine}/lib/include" "${engine}/assets"
        DESTINATION "${stage}/sdk")
    foreach(helper FindVulkan FindSDL2 plugins Versions)
        file(COPY "${engine}/cmake/${helper}.cmake" DESTINATION "${stage}/cmake/sdk")
    endforeach()
    foreach(helper ApplicationSdk Product StageScene SceneConfig VulkanRoot Toolchain UnitFiles ValidateUnit
            StageFiles stage_engine_runtime Release BuildRelease BuildCache WindowsRelease MacOSRelease LinuxRelease)
        file(COPY "${engine}/scripts/sdk/${helper}.cmake" DESTINATION "${stage}/cmake/sdk")
    endforeach()
    file(COPY "${engine}/scripts/sdk/RequiredPlugin.hpp" "${engine}/scripts/sdk/PackageCheck.hpp"
        "${engine}/scripts/sdk/WindowsBuildDrive.ps1" "${engine}/scripts/sdk/PackageWindows.ps1" "${engine}/scripts/sdk/PackageMacOS.sh"
        "${engine}/scripts/sdk/PackageAppImage.sh" "${engine}/scripts/sdk/DeployAppImage.sh"
        DESTINATION "${stage}/cmake/sdk")
    file(COPY "${engine}/LICENSE" DESTINATION "${stage}/licenses")
    set(third "${engine}/lib/third_party")
    file(GLOB notices "${third}/*/LICENSE*" "${third}/*/THIRD_PARTY_NOTICES.txt")
    foreach(notice IN LISTS notices)
        get_filename_component(dir "${notice}" DIRECTORY)
        get_filename_component(name "${dir}" NAME)
        file(COPY "${notice}" DESTINATION "${stage}/licenses/${name}")
    endforeach()
    foreach(probe bg2e.hpp bg2e/version.hpp bg2e/plugin/Sdk.hpp bg2e/db/detail/EditableScene.hpp
            bg2e/db/LibraryResolver.hpp bg2e/db/LibraryPrefab.hpp bg2e/db/LibraryResourceManager.hpp
            bg2e/scene/ComponentEditing.hpp bg2e/ui/ComponentInspector.hpp)
        sdk_require("${stage}/sdk/include/${probe}")
    endforeach()
    foreach(notice jolt/LICENSE manifold/LICENSE manifold/THIRD_PARTY_NOTICES.txt)
        sdk_require("${stage}/licenses/${notice}")
    endforeach()
endfunction()

function(build_native)
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        set(os linux)
    elseif(CMAKE_HOST_APPLE)
        set(os macos)
    elseif(CMAKE_HOST_WIN32)
        set(os windows)
    else()
        message(FATAL_ERROR "Unsupported native host")
    endif()
    set(ENV{VULKAN_SDK} "${SDK_ROOT}")
    source_state(before)
    export_common("${WORK}/stage")
    script_build_root("${engine}" cache)
    set(clean_shaders "${CLEAN_BUILD}")
    foreach(config IN LISTS configs)
        set(build "${cache}/${config}")
        execute_process(COMMAND "${CMAKE_COMMAND}" "-DVULKAN_SDK=${SDK_ROOT}"
            "-Dconfiguration=${config}" "-Dclean_build=${CLEAN_BUILD}" "-Dclean_shaders=${clean_shaders}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/BuildEngine.cmake" COMMAND_ERROR_IS_FATAL ANY)
        set(clean_shaders OFF)
        sdk_collect("${build}" "${WORK}/stage" "${os}" "${config}" "${commit}")
        source_state(after)
        if(NOT before STREQUAL after)
            message(FATAL_ERROR "Engine inputs changed during SDK export. Retry from stable sources.")
        endif()
    endforeach()
endfunction()

function(export_sdk stage sdk configuration)
    bg2e_read_versions("${engine}/version.json" source)
    if(NOT IS_ABSOLUTE "${stage}" OR EXISTS "${stage}" OR IS_SYMLINK "${stage}"
        OR NOT IS_ABSOLUTE "${sdk}" OR NOT IS_DIRECTORY "${sdk}")
        message(FATAL_ERROR "Expected a new absolute staging path and an absolute Vulkan SDK directory")
    endif()
    cmake_path(GET stage PARENT_PATH parent)
    file(REAL_PATH "${parent}" parent)
    cmake_path(IS_PREFIX engine "${parent}" NORMALIZE inside)
    if(inside OR NOT IS_DIRECTORY "${parent}" OR NOT configuration MATCHES "^(Debug|Release)?$")
        message(FATAL_ERROR "Invalid export location or configuration")
    endif()
    string(RANDOM LENGTH 24 token)
    set(work "${parent}/.bg2e-${token}")
    if(EXISTS "${work}" OR IS_SYMLINK "${work}")
        message(FATAL_ERROR "Scratch path already exists")
    endif()
    file(MAKE_DIRECTORY "${work}")
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DWORK=${work}" "-DSDK_ROOT=${sdk}"
        "-DCLEAN_BUILD=${clean_build}" "-DCONFIGURATION=${configuration}" -P "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
        RESULT_VARIABLE status)
    # NO_REPLACE uses a hard link on some platforms and fails for directories.
    # The caller owns the scratch parent exclusively.
    if(EXISTS "${stage}" OR IS_SYMLINK "${stage}")
        set(status "Staging path appeared during export")
    elseif(status STREQUAL "0")
        file(RENAME "${work}/stage" "${stage}" RESULT status)
    endif()
    file(REMOVE_RECURSE "${work}")
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "Native SDK export failed: ${status}")
    endif()
endfunction()

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
    if(NOT IS_DIRECTORY "${WORK}" OR NOT IS_DIRECTORY "${SDK_ROOT}" OR
       NOT CONFIGURATION MATCHES "^(Debug|Release)?$")
        message(FATAL_ERROR "Use export_sdk from the application project tools")
    endif()
    get_filename_component(work_name "${WORK}" NAME)
    file(GLOB existing "${WORK}/*")
    if(existing OR NOT work_name MATCHES "^[.]bg2e-[a-zA-Z0-9]+$" OR IS_SYMLINK "${WORK}")
        message(FATAL_ERROR "Expected an empty private SDK build directory")
    endif()
    set(configs Debug Release)
    if(CONFIGURATION)
        set(configs "${CONFIGURATION}")
    endif()
    build_native()
endif()
