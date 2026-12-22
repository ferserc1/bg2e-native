include("${CMAKE_CURRENT_LIST_DIR}/plugins.cmake")

# Build all shaders in the folder SRC_PATH to the folder DST_PATH
function(build_shaders
    TARGET_NAME
    VULKAN_SDK_PATH
    SRC_PATH
    DST_PATH
)
    set(COMPILED_SHADERS "")

    set(GLSLANG_PATH "${VULKAN_SDK_PATH}/bin/glslang")
    message(STATUS "glslang command: ${GLSLANG_PATH}")
    file(GLOB SHADERS_SRC CONFIGURE_DEPENDS "${SRC_PATH}/*.glsl")

    message(STATUS "build shaders from ${SRC_PATH} into ${DST_PATH}")

    file(MAKE_DIRECTORY "${DST_PATH}")

    foreach(SH ${SHADERS_SRC})
        get_filename_component(NAME "${SH}" NAME)
        string(REPLACE ".glsl" "" BASE "${NAME}")
        set(SPV "${DST_PATH}/${BASE}.spv")

        add_custom_command(
            OUTPUT ${SPV}
            COMMAND "${GLSLANG_PATH}" -V "${SH}" -o "${SPV}"
            DEPENDS ${SH}
            COMMENT "Building shader ${SH}"
            VERBATIM
        )

        list(APPEND COMPILED_SHADERS ${SPV})
    endforeach()

    add_custom_target(${TARGET_NAME}_shaders ALL DEPENDS ${COMPILED_SHADERS})

    add_dependencies(${TARGET_NAME} ${TARGET_NAME}_shaders)
endfunction()

function(compile_shaders
    TARGET_NAME
    VULKAN_SDK_PATH
    SRC_PATH
    DST_PATH
)
    set(COMPILED_SHADERS "")

    set(GLSLANG_PATH "${VULKAN_SDK_PATH}/bin/glslang")
    file(GLOB SHADERS_SRC CONFIGURE_DEPENDS "${SRC_PATH}/*.glsl")

    file(MAKE_DIRECTORY "${DST_PATH}")

    foreach(SH ${SHADERS_SRC})
        get_filename_component(NAME "${SH}" NAME)
        string(REPLACE ".glsl" "" BASE "${NAME}")
        set(SPV "${DST_PATH}/${BASE}.spv")

        string(FIND "${NAME}" ".rgen." IS_RGEN)
        string(FIND "${NAME}" ".rmiss." IS_RMISS)
        string(FIND "${NAME}" ".rchit." IS_RCHIT)
        string(FIND "${NAME}" ".rahit." IS_RAHIT)
        string(FIND "${NAME}" ".rint." IS_RINT)

        if(IS_RGEN GREATER -1 OR IS_RMISS GREATER -1 OR IS_RCHIT GREATER -1 OR IS_RAHIT GREATER -1 OR IS_RINT GREATER -1)
            add_custom_command(
                OUTPUT ${SPV}
                COMMAND "${GLSLANG_PATH}" -V --target-env vulkan1.2 "${SH}" -o "${SPV}"
                DEPENDS ${SH}
                COMMENT "Building RT shader ${SH}"
                VERBATIM
            )
        else()
            add_custom_command(
                OUTPUT ${SPV}
                COMMAND "${GLSLANG_PATH}" -V "${SH}" -o "${SPV}"
                DEPENDS ${SH}
                COMMENT "Building shader ${SH}"
                VERBATIM
            )
        endif()

        list(APPEND COMPILED_SHADERS ${SPV})
    endforeach()

    add_custom_target(${TARGET_NAME}_shaders ALL DEPENDS ${COMPILED_SHADERS})

    add_dependencies(${TARGET_NAME} ${TARGET_NAME}_shaders)
endfunction()

# Like compile_shaders() but for ShaderLib-style builds: the SPIR-V entry-point
# is renamed to <stage>Main (e.g. vertMain, fragMain, compMain) using glslang -e,
# so the naming convention matches Metal (.metallib) ShaderLibs.
# The GLSL source still uses void main() as required by the GLSL spec.
function(compile_shaders_shaderlib
    TARGET_NAME
    VULKAN_SDK_PATH
    SRC_PATH
    DST_PATH
)
    set(COMPILED_SHADERS "")

    set(GLSLANG_PATH "${VULKAN_SDK_PATH}/bin/glslang")
    file(GLOB SHADERS_SRC CONFIGURE_DEPENDS "${SRC_PATH}/*.glsl")

    file(MAKE_DIRECTORY "${DST_PATH}")

    foreach(SH ${SHADERS_SRC})
        get_filename_component(NAME "${SH}" NAME)
        string(REPLACE ".glsl" "" BASE "${NAME}")
        set(SPV "${DST_PATH}/${BASE}.spv")

        if("${NAME}" MATCHES "\\.vert\\.glsl$")
            set(ENTRY_POINT "vertMain")
        elseif("${NAME}" MATCHES "\\.frag\\.glsl$")
            set(ENTRY_POINT "fragMain")
        elseif("${NAME}" MATCHES "\\.comp\\.glsl$")
            set(ENTRY_POINT "compMain")
        elseif("${NAME}" MATCHES "\\.rgen\\.glsl$")
            set(ENTRY_POINT "rgenMain")
        elseif("${NAME}" MATCHES "\\.rmiss\\.glsl$")
            set(ENTRY_POINT "rmissMain")
        elseif("${NAME}" MATCHES "\\.rchit\\.glsl$")
            set(ENTRY_POINT "rchitMain")
        elseif("${NAME}" MATCHES "\\.rahit\\.glsl$")
            set(ENTRY_POINT "rahitMain")
        elseif("${NAME}" MATCHES "\\.rint\\.glsl$")
            set(ENTRY_POINT "rintMain")
        else()
            set(ENTRY_POINT "main")
        endif()

        string(FIND "${NAME}" ".rgen." IS_RGEN)
        string(FIND "${NAME}" ".rmiss." IS_RMISS)
        string(FIND "${NAME}" ".rchit." IS_RCHIT)
        string(FIND "${NAME}" ".rahit." IS_RAHIT)
        string(FIND "${NAME}" ".rint." IS_RINT)

        if(IS_RGEN GREATER -1 OR IS_RMISS GREATER -1 OR IS_RCHIT GREATER -1 OR IS_RAHIT GREATER -1 OR IS_RINT GREATER -1)
            add_custom_command(
                OUTPUT ${SPV}
                COMMAND "${GLSLANG_PATH}" -V --target-env vulkan1.2 -e "${ENTRY_POINT}" "${SH}" -o "${SPV}"
                DEPENDS ${SH}
                COMMENT "Building RT ShaderLib shader ${SH} (entry: ${ENTRY_POINT})"
                VERBATIM
            )
        else()
            add_custom_command(
                OUTPUT ${SPV}
                COMMAND "${GLSLANG_PATH}" -V -e "${ENTRY_POINT}" "${SH}" -o "${SPV}"
                DEPENDS ${SH}
                COMMENT "Building ShaderLib shader ${SH} (entry: ${ENTRY_POINT})"
                VERBATIM
            )
        endif()

        list(APPEND COMPILED_SHADERS ${SPV})
    endforeach()

    add_custom_target(${TARGET_NAME}_shaders ALL DEPENDS ${COMPILED_SHADERS})

    add_dependencies(${TARGET_NAME} ${TARGET_NAME}_shaders)
endfunction()

# Compile Metal shaders from SRC_PATH (*.metal) to DST_PATH (*.metallib)
# MACOSX Build tools must be installed (Command Line Tools or Xcode)
# No-op on non-Apple platforms.
function(compile_metal_shaders
    TARGET_NAME
    SRC_PATH
    DST_PATH
)
    if(NOT APPLE)
        return()
    endif()

    file(GLOB MSL_SRC CONFIGURE_DEPENDS "${SRC_PATH}/*.metal")

    if(NOT MSL_SRC)
        return()
    endif()

    set(COMPILED_METAL_LIBS "")

    file(MAKE_DIRECTORY "${DST_PATH}")

    foreach(MSH ${MSL_SRC})
        get_filename_component(NAME "${MSH}" NAME)
        string(REPLACE ".metal" "" BASE "${NAME}")
        set(AIR "${DST_PATH}/${BASE}.air")
        set(MTLIB "${DST_PATH}/${BASE}.metallib")

        add_custom_command(
            OUTPUT ${AIR}
            COMMAND xcrun -sdk macosx metal "-mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}"
                -c -o "${AIR}" "${MSH}"
            DEPENDS ${MSH}
            COMMENT "Compiling metal shader ${MSH}"
            VERBATIM
        )

        add_custom_command(
            OUTPUT ${MTLIB}
            COMMAND xcrun -sdk macosx metallib -o "${MTLIB}" "${AIR}"
            DEPENDS ${AIR}
            COMMENT "Building metal library ${MTLIB}"
            VERBATIM
        )

        list(APPEND COMPILED_METAL_LIBS ${MTLIB})
    endforeach()

    add_custom_target(${TARGET_NAME}_metal_shaders ALL DEPENDS ${COMPILED_METAL_LIBS})

    add_dependencies(${TARGET_NAME} ${TARGET_NAME}_metal_shaders)
endfunction()

# Copy a library to the macOS application bundle
#  usage: bundle_library(
#              TARGET_NAME my_app
#              LIB_PATH ${SDL2_LIBRARY}
#              SUBPATH lib  # optional, default: lib
#       )
function(bundle_lib)
    if(APPLE)
        set(options)
        set(oneValueArgs TARGET_NAME LIB_PATH SUBPATH)
        cmake_parse_arguments(BL "${options}" "${oneValueArgs}" "" ${ARGN})

        # Default value
        if(NOT BL_SUBPATH)
            set(BL_SUBPATH "lib")
        endif()

        add_custom_command(
            TARGET ${BL_TARGET_NAME}
            POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/../${BL_SUBPATH}"
            COMMAND ${CMAKE_COMMAND} -E copy
                "${BL_LIB_PATH}"
                "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/../${BL_SUBPATH}"
        )
    endif()
endfunction()

# Copy a list of libraries to the same destination directory inside the macOS application bundle
#  usage:
#  bundle_libs(
#      ${TARGET_NAME}
#      "lib"                       # destination inside the bundle
#      "${VULKAN_SDK_PATH}/lib/libMoltenVK.dylib"
#      "${VULKAN_SDK_PATH}/lib/libVkLayer_khronos_validation.dylib"
#      "${VULKAN_SDK_PATH}/lib/libvulkan.1.dylib"
#  )
function(bundle_libs TARGET_NAME SUBPATH)
    # The rest of the arguments are the libs
    set(LIB_LIST ${ARGN})

    if(APPLE)
        add_custom_command(
            TARGET ${TARGET_NAME}
            POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:${TARGET_NAME}>/../${SUBPATH}"
        )

        foreach(LIB_PATH IN LISTS LIB_LIST)
            add_custom_command(
                TARGET ${TARGET_NAME}
                POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy
                "${LIB_PATH}"
                "$<TARGET_FILE_DIR:${TARGET_NAME}>/../${SUBPATH}"
            )
        endforeach()
    endif()
endfunction()

# Copy a directory into the resources folder. The resources folder is the 
# "Content/Resources" folder of the macOS bundle, and the application
# binary folder in Linux and Windows.
#  usage: bundle_library(
#              TARGET_NAME my_app
#              SRC_PATH ${BG2E_SHADERS}
#              SUBPATH "shaders"  # Path inside the resources folder
#       )
function(bundle_resources)
    set(options)
    set(oneValueArgs TARGET_NAME SRC_PATH SUBPATH)
    cmake_parse_arguments(BL "${options}" "${oneValueArgs}" "" ${ARGN})

    # Default value
    if(NOT BL_SUBPATH)
        set(BL_SUBPATH "Resources")
    endif()

    get_target_property(APP_RESOURCE_OUTPUT ${BL_TARGET_NAME} RUNTIME_OUTPUT_DIRECTORY)
    # Windows apps share a configuration-specific runtime directory, and Linux
    # apps share their assets directory. Use one copy target per shared destination.
    # TARGET_FILE_DIR does not add an app dependency under CMP0112 (NEW).
    get_target_property(RESOURCE_RUNTIME_DIR ${BL_TARGET_NAME} RUNTIME_OUTPUT_DIRECTORY)
    if(IS_ABSOLUTE "${RESOURCE_RUNTIME_DIR}" AND
        ((WIN32 AND CMAKE_CONFIGURATION_TYPES) OR
         (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND "${BL_SRC_PATH}" STREQUAL "${ASSETS_PATH}")))
        set(RESOURCE_KEY "${BL_SRC_PATH}|${RESOURCE_RUNTIME_DIR}|${BL_SUBPATH}")
        foreach(CONFIG IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${CONFIG}" CONFIG_UPPER)
            get_target_property(CONFIG_RUNTIME_DIR ${BL_TARGET_NAME} RUNTIME_OUTPUT_DIRECTORY_${CONFIG_UPPER})
            string(APPEND RESOURCE_KEY "|${CONFIG}=${CONFIG_RUNTIME_DIR}")
        endforeach()
        string(SHA256 RESOURCE_HASH "${RESOURCE_KEY}")
        set(RESOURCE_TARGET "bg2e_runtime_resources_${RESOURCE_HASH}")
        if(NOT TARGET ${RESOURCE_TARGET})
            set(RESOURCE_DST "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/${BL_SUBPATH}")
            if("${BL_SRC_PATH}" STREQUAL "${BG2E_SHADER_DIR}")
                add_custom_target(${RESOURCE_TARGET}
                    COMMAND ${CMAKE_COMMAND} "-Dsource=${BL_SRC_PATH}" "-Ddestination=${RESOURCE_DST}"
                        -P "${CMAKE_SOURCE_DIR}/scripts/sdk/SyncShaders.cmake"
                    DEPENDS ${BG2E_LIB_TARGET}_paired_shaders
                    VERBATIM)
            else()
                add_custom_target(${RESOURCE_TARGET}
                    COMMAND ${CMAKE_COMMAND} -E copy_directory "${BL_SRC_PATH}" "${RESOURCE_DST}"
                    VERBATIM)
            endif()
        endif()
        add_dependencies(${BL_TARGET_NAME} ${RESOURCE_TARGET})
        return()
    endif()

    if(APPLE AND BG2E_PACKAGE_APPS AND "${BL_SRC_PATH}" STREQUAL "${ASSETS_PATH}")
        # Installed bundles may be reused without relinking after asset-only edits.
        add_custom_target(${BL_TARGET_NAME}_package_assets
            COMMAND ${CMAKE_COMMAND} "-Dsource=${BL_SRC_PATH}"
                "-Ddestination=$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/../Resources/${BL_SUBPATH}"
                -P "${CMAKE_SOURCE_DIR}/scripts/sdk/SyncAssets.cmake" VERBATIM)
        add_dependencies(${BL_TARGET_NAME} ${BL_TARGET_NAME}_package_assets)
        return()
    endif()

    if("${BL_SRC_PATH}" STREQUAL "${BG2E_SHADER_DIR}")
        if(APPLE)
            set(ENGINE_SHADER_DST "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/../Resources/${BL_SUBPATH}")
        else()
            set(ENGINE_SHADER_DST "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/${BL_SUBPATH}")
        endif()
        if(APPLE OR CMAKE_CONFIGURATION_TYPES OR NOT "${BL_SRC_PATH}" STREQUAL "${APP_RESOURCE_OUTPUT}/${BL_SUBPATH}")
            foreach(TREE IN ITEMS draw bake)
                add_custom_command(TARGET ${BL_TARGET_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_directory
                        "${BL_SRC_PATH}/${TREE}" "${ENGINE_SHADER_DST}/${TREE}"
                    VERBATIM)
            endforeach()
        endif()
    else()
        if (APPLE)
            message(STATUS "Copy resources from ${BL_SRC_PATH} to ${BL_SUBPATH} inside bundle")

            add_custom_command(
                TARGET ${BL_TARGET_NAME}
                POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                    "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/../Resources/${BL_SUBPATH}"
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${BL_SRC_PATH}"
                    "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/../Resources/${BL_SUBPATH}"
            )
        else()
            message(STATUS "Copy resources from ${BL_SRC_PATH}")

            add_custom_command(
                TARGET ${BL_TARGET_NAME}
                POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                    "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/${BL_SUBPATH}"
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${BL_SRC_PATH}"
                    "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/${BL_SUBPATH}"
            )
        endif()

    endif()

    # Shader-only edits do not relink an app, so POST_BUILD alone leaves bundle
    # resources stale. Refresh both paired native trees on each app build.
    if(TARGET ${BG2E_LIB_TARGET}_paired_shaders AND "${BL_SRC_PATH}" STREQUAL "${BG2E_SHADER_DIR}"
        AND (APPLE OR CMAKE_CONFIGURATION_TYPES OR NOT "${BL_SRC_PATH}" STREQUAL "${APP_RESOURCE_OUTPUT}/${BL_SUBPATH}"))
        if(APPLE)
            set(PAIRED_RESOURCE_DST "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/../Resources/${BL_SUBPATH}")
        else()
            set(PAIRED_RESOURCE_DST "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>/${BL_SUBPATH}")
        endif()
        # TARGET_FILE_DIR does not add an app dependency under CMP0112 (NEW).
        add_custom_target(${BL_TARGET_NAME}_draw_resources
            COMMAND ${CMAKE_COMMAND} "-Dsource=${BL_SRC_PATH}" "-Ddestination=${PAIRED_RESOURCE_DST}"
                -P "${CMAKE_SOURCE_DIR}/scripts/sdk/SyncShaders.cmake"
            DEPENDS ${BG2E_LIB_TARGET}_paired_shaders VERBATIM)
        add_dependencies(${BL_TARGET_NAME} ${BL_TARGET_NAME}_draw_resources)
    endif()
endfunction()

# Copy Vulkan resources to the macOS bundle.
# Does nothing on other systems, but can be called
# without using if(APPLE)
function(copy_vulkan_resources
    TARGET_NAME
    VULKAN_SDK_PATH
)
    if (APPLE)
        # Get vulkan dylib file name
        file(GLOB LIBVULKAN_FILES "${VULKAN_SDK_PATH}/lib/libvulkan.*.dylib")
        list(GET LIBVULKAN_FILES 0 LIBVULKAN_FULL)
        get_filename_component(LIBVULKAN_NAME "${LIBVULKAN_FULL}" NAME)

        # Config files
        bundle_resources(
            TARGET_NAME ${TARGET_NAME}
            SRC_PATH "${VULKAN_SDK_PATH}/share/vulkan/icd.d"
            SUBPATH "vulkan/icd.d"
        )
        bundle_resources(
            TARGET_NAME ${TARGET_NAME}
            SRC_PATH "${VULKAN_SDK_PATH}/share/vulkan/explicit_layer.d"
            SUBPATH "vulkan/explicit_layer.d"
        )

        # Main Vulkan libraries
        bundle_lib(
            TARGET_NAME ${TARGET_NAME}
            LIB_PATH "${VULKAN_SDK_PATH}/lib/${LIBVULKAN_NAME}"
            SUBPATH "lib"
        )

        # MoltanVk and layers
        bundle_libs(${TARGET_NAME} "lib"
            "${VULKAN_SDK_PATH}/lib/libMoltenVK.dylib"
            "${VULKAN_SDK_PATH}/lib/libVkLayer_khronos_validation.dylib"
            "${VULKAN_SDK_PATH}/lib/libVkLayer_khronos_shader_object.dylib"
            "${VULKAN_SDK_PATH}/lib/libVkLayer_khronos_profiles.dylib"
            "${VULKAN_SDK_PATH}/lib/libVkLayer_gfxreconstruct.dylib"
            "${VULKAN_SDK_PATH}/lib/libVkLayer_api_dump.dylib"
        )

        # Keep the link relative so the bundle can be moved or distributed.
        add_custom_command(
            TARGET ${TARGET_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E create_symlink
            "${LIBVULKAN_NAME}"
            "$<TARGET_FILE_DIR:${TARGET_NAME}>/../lib/libvulkan.1.dylib"
        )
    endif(APPLE)
endfunction()

# Bundle the application with its resources and libraries
#  usage: bundle_app(
#              TARGET_NAME my_app
#              SHADERS_SRC ${BG2E_SHADERS}  # optional
#       )
function(bundle_app)
    set(options)
    set(oneValueArgs TARGET_NAME SHADERS_SRC OUTPUT_DIRECTORY)
    cmake_parse_arguments(BL "${options}" "${oneValueArgs}" "SOURCES" ${ARGN})

    if(BL_SOURCES)
        set(APP_SOURCE_FILES ${BL_SOURCES})
    else()
        file(GLOB APP_SOURCE_FILES "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
    endif()
    file(GLOB APP_HEADER_FILES
        "${CMAKE_CURRENT_LIST_DIR}/src/*.hpp"
    )

    set(APP_HEADER_PATH "${CMAKE_CURRENT_LIST_DIR}/src")

    if(APPLE)
        add_executable(${BL_TARGET_NAME} MACOSX_BUNDLE ${APP_SOURCE_FILES})
    else()
        add_executable(${BL_TARGET_NAME} ${APP_SOURCE_FILES})
    endif()

    target_include_directories(${BL_TARGET_NAME} PUBLIC
        ${APP_HEADER_PATH}
        ${BG2E_INCLUDE_PATH}
        ${VULKAN_INCLUDE_PATH}
    )
    target_link_libraries(${BL_TARGET_NAME} PRIVATE
        ${BG2E_LIB_TARGET}
        ${VULKAN_LIB}  # Some apps need to access Vulkan directly
    )

    if(WIN32)
        target_link_libraries(${BL_TARGET_NAME} PRIVATE ${SDL2_LIBRARIES})
    endif()

    if(BL_OUTPUT_DIRECTORY)
        get_filename_component(APP_OUTPUT "${BL_OUTPUT_DIRECTORY}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    else()
        set(APP_OUTPUT "${PRODUCT_DIR}")
    endif()
    # Set output properties BEFORE resource targets establish their writer keys.
    set_target_properties(${BL_TARGET_NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${APP_OUTPUT}"
        LIBRARY_OUTPUT_DIRECTORY "${APP_OUTPUT}"
        ARCHIVE_OUTPUT_DIRECTORY "${APP_OUTPUT}"
        VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>")
    if(BL_OUTPUT_DIRECTORY AND CMAKE_CONFIGURATION_TYPES)
        foreach(CONFIG IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${CONFIG}" CONFIG_UPPER)
            set_target_properties(${BL_TARGET_NAME} PROPERTIES
                RUNTIME_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${APP_OUTPUT}/${CONFIG}")
        endforeach()
    endif()
    bg2e_stage_engine_runtime(APP_TARGET ${BL_TARGET_NAME} ENGINE_TARGET ${BG2E_LIB_TARGET})

    # Compile the shaders if SHADERS_SRC is set
    if(BL_SHADERS_SRC)
        set(APP_SHADERS_DST_PATH "${CMAKE_CURRENT_BINARY_DIR}/${BL_TARGET_NAME}_resources/app_shaders")
        message(STATUS "Building app shaders: ${APP_SHADERS_DST_PATH}")
        add_custom_command(
            TARGET ${BL_TARGET_NAME}
            POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_SHADERS_DST_PATH}"
        )
        compile_shaders(${BL_TARGET_NAME} ${VULKAN_SDK} ${BL_SHADERS_SRC} ${APP_SHADERS_DST_PATH})
        bundle_resources(TARGET_NAME ${BL_TARGET_NAME} SRC_PATH ${APP_SHADERS_DST_PATH} SUBPATH "shaders/${BL_TARGET_NAME}")
    endif()


    bundle_lib(TARGET_NAME ${BL_TARGET_NAME} LIB_PATH ${SDL2_LIBRARY})
    bundle_lib(TARGET_NAME ${BL_TARGET_NAME} LIB_PATH "$<TARGET_FILE:${BG2E_LIB_TARGET}>")

    # Engine shaders
    bundle_resources(TARGET_NAME ${BL_TARGET_NAME} SRC_PATH ${BG2E_SHADER_DIR} SUBPATH "shaders")

    # Assets
    bundle_resources(TARGET_NAME ${BL_TARGET_NAME} SRC_PATH ${ASSETS_PATH} SUBPATH "assets")

    # Vulkan resources
    copy_vulkan_resources(${BL_TARGET_NAME} ${VULKAN_SDK})

    # Setup rpath in macOS app bundle
    if (APPLE)
        target_link_libraries(${BL_TARGET_NAME} PRIVATE
            "-framework AppKit"
            "-framework Cocoa"
            "-framework Foundation"
            "-framework UniformTypeIdentifiers"
        )

        set_target_properties(${BL_TARGET_NAME} PROPERTIES
            INSTALL_RPATH "@executable_path/../lib"
            BUILD_WITH_INSTALL_RPATH TRUE
        )
    endif()
endfunction()

# Same as bundle_app, but links SDL2 directly (for apps that use SDL2 API)
function(bundle_app_sdl)
    set(options)
    set(oneValueArgs TARGET_NAME SHADERS_SRC OUTPUT_DIRECTORY)
    cmake_parse_arguments(BL "${options}" "${oneValueArgs}" "" ${ARGN})

    file(GLOB APP_SOURCE_FILES
        "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp"
    )
    file(GLOB APP_HEADER_FILES
        "${CMAKE_CURRENT_LIST_DIR}/src/*.hpp"
    )

    set(APP_HEADER_PATH "${CMAKE_CURRENT_LIST_DIR}/src")

    if(APPLE)
        add_executable(${BL_TARGET_NAME} MACOSX_BUNDLE ${APP_SOURCE_FILES})
    else()
        add_executable(${BL_TARGET_NAME} ${APP_SOURCE_FILES})
    endif()

    target_include_directories(${BL_TARGET_NAME} PUBLIC
        ${APP_HEADER_PATH}
        ${BG2E_INCLUDE_PATH}
        ${VULKAN_INCLUDE_PATH}
    )
    target_link_libraries(${BL_TARGET_NAME} PRIVATE
        ${BG2E_LIB_TARGET}
        ${VULKAN_LIB}
        ${SDL2_LIBRARIES}
    )

    if(BL_OUTPUT_DIRECTORY)
        get_filename_component(APP_OUTPUT "${BL_OUTPUT_DIRECTORY}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    else()
        set(APP_OUTPUT "${PRODUCT_DIR}")
    endif()
    # Set output properties BEFORE resource targets establish their writer keys.
    set_target_properties(${BL_TARGET_NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${APP_OUTPUT}"
        LIBRARY_OUTPUT_DIRECTORY "${APP_OUTPUT}"
        ARCHIVE_OUTPUT_DIRECTORY "${APP_OUTPUT}"
        VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:${BL_TARGET_NAME}>")
    if(BL_OUTPUT_DIRECTORY AND CMAKE_CONFIGURATION_TYPES)
        foreach(CONFIG IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(TOUPPER "${CONFIG}" CONFIG_UPPER)
            set_target_properties(${BL_TARGET_NAME} PROPERTIES
                RUNTIME_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${APP_OUTPUT}/${CONFIG}")
        endforeach()
    endif()
    bg2e_stage_engine_runtime(APP_TARGET ${BL_TARGET_NAME} ENGINE_TARGET ${BG2E_LIB_TARGET})

    # Compile the shaders if SHADERS_SRC is set
    if(BL_SHADERS_SRC)
        set(APP_SHADERS_DST_PATH "${CMAKE_CURRENT_BINARY_DIR}/${BL_TARGET_NAME}_resources/app_shaders")
        message(STATUS "Building app shaders: ${APP_SHADERS_DST_PATH}")
        add_custom_command(
            TARGET ${BL_TARGET_NAME}
            POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_SHADERS_DST_PATH}"
        )
        compile_shaders(${BL_TARGET_NAME} ${VULKAN_SDK} ${BL_SHADERS_SRC} ${APP_SHADERS_DST_PATH})
        bundle_resources(TARGET_NAME ${BL_TARGET_NAME} SRC_PATH ${APP_SHADERS_DST_PATH} SUBPATH "shaders/${BL_TARGET_NAME}")
    endif()


    bundle_lib(TARGET_NAME ${BL_TARGET_NAME} LIB_PATH ${SDL2_LIBRARY})
    bundle_lib(TARGET_NAME ${BL_TARGET_NAME} LIB_PATH "$<TARGET_FILE:${BG2E_LIB_TARGET}>")

    # Engine shaders
    bundle_resources(TARGET_NAME ${BL_TARGET_NAME} SRC_PATH ${BG2E_SHADER_DIR} SUBPATH "shaders")

    # Assets
    bundle_resources(TARGET_NAME ${BL_TARGET_NAME} SRC_PATH ${ASSETS_PATH} SUBPATH "assets")

    # Vulkan resources
    copy_vulkan_resources(${BL_TARGET_NAME} ${VULKAN_SDK})

    # Setup rpath in macOS app bundle
    if (APPLE)
        target_link_libraries(${BL_TARGET_NAME} PRIVATE
            "-framework AppKit"
            "-framework Cocoa"
            "-framework Foundation"
            "-framework UniformTypeIdentifiers"
        )

        set_target_properties(${BL_TARGET_NAME} PROPERTIES
            INSTALL_RPATH "@executable_path/../lib"
            BUILD_WITH_INSTALL_RPATH TRUE
        )
    endif()
endfunction()

# Paired native sources, with relative pipeline paths preserved at deployment.
# Unlike the historical ShaderLib helper above, GLSL keeps its actual main entry.
function(compile_paired_shader_tree TARGET_NAME VULKAN_SDK_PATH SRC_PATH DST_PATH)
    # Each source tree has its own output target; retain a single public aggregate
    # dependency for the engine and bundle refresh targets.
    get_filename_component(TREE_NAME "${SRC_PATH}" NAME)
    set(TREE_TARGET "${TARGET_NAME}_${TREE_NAME}_paired_shaders")
    file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS "${SRC_PATH}/*.glsl" "${SRC_PATH}/*.metal")
    # The Metal compiler consumes includes from both trees (e.g. bake -> draw).
    # GLSL and Metal depfiles record the actual transitive includes.
    set(GLSLANG "${VULKAN_SDK_PATH}/bin/glslang")
    if(WIN32)
        set(GLSLANG "${GLSLANG}.exe")
    endif()
    if(APPLE)
        execute_process(COMMAND xcrun -sdk macosx --find metal
            OUTPUT_VARIABLE METAL_COMPILER OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND xcrun -sdk macosx --find metallib
            OUTPUT_VARIABLE METALLIB_LINKER OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    endif()
    set(OUTPUTS "")
    foreach(SOURCE IN LISTS SOURCES)
        if(NOT SOURCE MATCHES "\\.(vert|frag|comp|rgen|rmiss|rchit|rahit|rint)\\.(glsl|metal)$")
            continue()
        endif()
        file(RELATIVE_PATH RELATIVE "${SRC_PATH}" "${SOURCE}")
        get_filename_component(DIRECTORY "${RELATIVE}" DIRECTORY)
        get_filename_component(NAME "${RELATIVE}" NAME_WLE)
        set(OUTPUT_DIR "${DST_PATH}/${DIRECTORY}")
        if(SOURCE MATCHES "\\.glsl$")
            set(OUTPUT "${OUTPUT_DIR}/${NAME}.spv")
            set(DEP_DIR "${CMAKE_CURRENT_BINARY_DIR}/paired_deps/${TREE_TARGET}/${DIRECTORY}")
            set(DEP_FILE "${DEP_DIR}/${NAME}.d")
            add_custom_command(OUTPUT "${OUTPUT}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${OUTPUT_DIR}" "${DEP_DIR}"
                COMMAND "${GLSLANG}" -V --target-env vulkan1.2
                    "-I${SRC_PATH}" "${SOURCE}" -o "${OUTPUT}" --depfile "${DEP_FILE}"
                DEPENDS "${SOURCE}" "${GLSLANG}"
                DEPFILE "${DEP_FILE}"
                COMMENT "Compiling paired GLSL ${RELATIVE}" VERBATIM)
            list(APPEND OUTPUTS "${OUTPUT}")
        elseif(APPLE)
            set(AIR "${CMAKE_CURRENT_BINARY_DIR}/paired_air/${TREE_TARGET}/${DIRECTORY}/${NAME}.air")
            get_filename_component(AIR_DIR "${AIR}" DIRECTORY)
            set(OUTPUT "${OUTPUT_DIR}/${NAME}.metallib")
            add_custom_command(OUTPUT "${AIR}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${AIR_DIR}"
                COMMAND xcrun -sdk macosx metal "-mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}"
                    -I "${SRC_PATH}" -c "${SOURCE}" -o "${AIR}" -MMD -MF "${AIR}.d" -MT "${AIR}"
                DEPENDS "${SOURCE}" "${METAL_COMPILER}"
                DEPFILE "${AIR}.d"
                COMMENT "Compiling paired Metal ${RELATIVE}" VERBATIM)
            add_custom_command(OUTPUT "${OUTPUT}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${OUTPUT_DIR}"
                COMMAND xcrun -sdk macosx metallib "${AIR}" -o "${OUTPUT}"
                DEPENDS "${AIR}" "${METALLIB_LINKER}"
                COMMENT "Linking paired Metal ${RELATIVE}" VERBATIM)
            list(APPEND OUTPUTS "${OUTPUT}")
        endif()
    endforeach()
    # Do not publish obsolete compiled stages from an incremental build.
    file(GLOB_RECURSE OLD_OUTPUTS "${DST_PATH}/*.spv" "${DST_PATH}/*.metallib")
    foreach(OLD_OUTPUT IN LISTS OLD_OUTPUTS)
        if(NOT OLD_OUTPUT IN_LIST OUTPUTS)
            file(REMOVE "${OLD_OUTPUT}" "${OLD_OUTPUT}.d")
        endif()
    endforeach()
    add_custom_target(${TREE_TARGET} ALL DEPENDS ${OUTPUTS})
    if(NOT TARGET ${TARGET_NAME}_paired_shaders)
        add_custom_target(${TARGET_NAME}_paired_shaders)
    endif()
    add_dependencies(${TARGET_NAME}_paired_shaders ${TREE_TARGET})
    add_dependencies(${TARGET_NAME} ${TARGET_NAME}_paired_shaders)
endfunction()
