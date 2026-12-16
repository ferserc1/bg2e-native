application_host(bg2e_player)
set_target_properties(bg2e_player PROPERTIES
    OUTPUT_NAME "${product_name}"
    MACOSX_BUNDLE_GUI_IDENTIFIER "${product_id}"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${product_id}"
    MACOSX_BUNDLE_BUNDLE_NAME "${product_title}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${product_version}")

target_compile_definitions(bg2e_player PRIVATE
    APPLICATION_ID="${product_id}" APPLICATION_TITLE="${product_title}" APPLICATION_VERSION="${product_version}")
set_target_properties(bg2e_player PROPERTIES MACOSX_BUNDLE_BUNDLE_VERSION "${product_version}")
set(icon "${PROJECT_SOURCE_DIR}/packaging/${product_icon}")
file(GLOB icons CONFIGURE_DEPENDS "${icon}.ico" "${icon}.icns" "${icon}.png")
if(APPLE AND EXISTS "${icon}.icns")
    target_sources(bg2e_player PRIVATE "${icon}.icns")
    set_source_files_properties("${icon}.icns" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(bg2e_player PROPERTIES MACOSX_BUNDLE_ICON_FILE "${product_icon}.icns")
elseif(WIN32)
    string(REPLACE "." "," numeric_version "${product_version}")
    set(icon_resource "")
    if(EXISTS "${icon}.ico")
        set(icon_resource "1 ICON \"${icon}.ico\"")
    endif()
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Player.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/Player.rc" @ONLY)
    target_sources(bg2e_player PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/Player.rc")
elseif(UNIX AND NOT APPLE AND EXISTS "${icon}.png")
    add_custom_target(player_icon
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:bg2e_player>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${icon}.png"
            "$<TARGET_FILE_DIR:bg2e_player>/${product_name}.png" VERBATIM)
    add_dependencies(bg2e_player player_icon)
endif()
