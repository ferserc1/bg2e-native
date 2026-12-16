include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/Versions.cmake")

include("${CMAKE_CURRENT_LIST_DIR}/UnitFiles.cmake")

function(sdk_collect build stage os config commit)
    include("${build}/native-${config}.cmake")
    set(products "${build}/products")
    set(profile "${products}/sdk")
    set(unit "${stage}/sdk/platforms/${os}_${ARCH}_${config}")
    bg2e_check_platform_versions("${stage}/sdk/version.json" "${profile}/version.json")
    file(COPY "${profile}/include" "${profile}/bg2e-sdk.cmake" DESTINATION "${unit}")
    file(COPY "${products}/shaders/draw" "${products}/shaders/bake"
        DESTINATION "${unit}/shaders" FILES_MATCHING PATTERN "*.spv" PATTERN "*.metallib")

    set(DESTINATION "${unit}/lib")
    include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../cmake/stage_engine_runtime.cmake")
    if(os STREQUAL "windows")
        file(COPY "${LINK_FILE}" DESTINATION "${unit}/lib")
    elseif(os STREQUAL "macos")
        sdk_require("${SDL_LIBRARY}")
        file(COPY "${SDK_ROOT}/share/vulkan/icd.d" "${SDK_ROOT}/share/vulkan/explicit_layer.d"
            DESTINATION "${unit}/share/vulkan")
        file(COPY "${SDK_ROOT}/lib/libvulkan.1.dylib" DESTINATION "${unit}/lib" FOLLOW_SYMLINK_CHAIN)
        file(GLOB dylibs "${SDK_ROOT}/lib/libVkLayer_*.dylib")
        foreach(lib IN LISTS dylibs ITEMS "${SDK_ROOT}/lib/libMoltenVK.dylib")
            get_filename_component(name "${lib}" NAME)
            file(COPY_FILE "${lib}" "${unit}/lib/${name}")
        endforeach()
    endif()

    file(READ "${profile}/version.json" versions)
    file(WRITE "${unit}/build-info.json"
        "{\"versions\":${versions},\"commit\":${commit},\"os\":\"${os}\","
        "\"architecture\":\"${ARCH}\",\"configuration\":\"${config}\","
        "\"compiler\":{\"id\":\"${COMPILER_ID}\",\"version\":\"${COMPILER_VERSION}\"},"
        "\"runtime\":\"${RUNTIME}\",\"deploymentTarget\":${DEPLOYMENT}}\n")
    sdk_validate_unit("${unit}" "${os}")
endfunction()
