# Keep inputs separate so linuxdeploy never rewrites the SDK or build products.
function(prepare_linux_appdir appdir inputs)
    if(EXISTS "${appdir}" OR IS_SYMLINK "${appdir}" OR EXISTS "${inputs}" OR IS_SYMLINK "${inputs}")
        message(FATAL_ERROR "Refusing existing AppImage stage")
    endif()
    set(bin "${appdir}/usr/bin")
    set(doc "${appdir}/usr/share/doc/${product_name}")
    file(MAKE_DIRECTORY "${inputs}/plugins" "${bin}/plugins")
    file(COPY "${executable}" "${engine_file}" DESTINATION "${inputs}")
    file(COPY "${module}" DESTINATION "${inputs}/plugins")
    release_content("${root}" "${unit}" "${bin}" "${appdir}/usr/scene" "${doc}/licenses")
    release_report("${root}" "${unit}" "${doc}/build-info.json")

    set(icon "${root}/packaging/${product_icon}.png")
    if(NOT EXISTS "${icon}")
        set(icon "${root}/sdk/assets/material-editor-icon.png")
    endif()
    sdk_require("${icon}")
    file(READ "${icon}" signature LIMIT 8 HEX)
    if(NOT signature STREQUAL "89504e470d0a1a0a")
        message(FATAL_ERROR "Expected a PNG icon: ${icon}")
    endif()
    file(COPY_FILE "${icon}" "${inputs}/${product_name}.png")
    file(WRITE "${inputs}/${product_name}.desktop"
        "[Desktop Entry]\nType=Application\nName=${product_title}\nExec=${product_name}\n"
        "Icon=${product_name}\nCategories=Graphics;3DGraphics;\nTerminal=false\n")
endfunction()

function(stage_linux_product destination)
    if(NOT slot MATCHES "^linux_(arm64|x86_64)_Release$")
        message(FATAL_ERROR "Expected a native Linux Release unit")
    endif()
    set(inputs "${work}/inputs")
    set(appdir "${destination}.AppDir")
    prepare_linux_appdir("${appdir}" "${inputs}")
    get_filename_component(plugin "${module}" NAME)
    execute_process(COMMAND bash "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/DeployAppImage.sh"
        "${root}/scripts/linuxdeploy" "${appdir}" "${product_name}" "${plugin}" "${name}.AppImage"
        WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)

    # Exercise AppRun and direct executable discovery away from the build tree.
    foreach(var LD_LIBRARY_PATH LD_PRELOAD VULKAN_SDK VK_ICD_FILENAMES VK_DRIVER_FILES
                VK_LAYER_PATH APPDIR APPIMAGE APPIMAGE_EXTRACT_AND_RUN)
        unset(ENV{${var}})
    endforeach()
    set(image "${work}/squashfs-root")
    foreach(path usr/scene-config.json usr/bin/shaders/draw/raster/gbuffer.frag.spv
            usr/share/doc/${product_name}/licenses/LICENSE usr/bin/plugins/${plugin})
        sdk_require("${image}/${path}")
    endforeach()
    check_release_catalog("${image}/usr/bin/library")
    set(ENV{HOME} "${work}/home")
    file(MAKE_DIRECTORY "$ENV{HOME}")
    foreach(dir CONFIG CACHE DATA STATE)
        set(ENV{XDG_${dir}_HOME} "$ENV{HOME}/${dir}")
    endforeach()
    check_release_player("${image}/usr/bin/${product_name}" "${product_id}")
    check_release_player("${image}/AppRun" "${product_id}")
endfunction()
