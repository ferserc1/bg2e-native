application_host(bg2e_composer)
file(GLOB_RECURSE tools CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/editor/*.cpp" "${PROJECT_SOURCE_DIR}/editor/*.hpp"
    "${PROJECT_SOURCE_DIR}/editor/*.c" "${PROJECT_SOURCE_DIR}/editor/*.h")
if("${PROJECT_SOURCE_DIR}/editor/RegisterProjectTools.cpp" IN_LIST tools)
    get_target_property(stock bg2e_composer SOURCES)
    list(REMOVE_ITEM stock "${CMAKE_CURRENT_SOURCE_DIR}/src/RegisterProjectTools.cpp")
    set_property(TARGET bg2e_composer PROPERTY SOURCES "${stock}")
endif()
if(tools)
    target_sources(bg2e_composer PRIVATE ${tools})
endif()
target_include_directories(bg2e_composer PRIVATE "${PROJECT_SOURCE_DIR}/shared" "${PROJECT_SOURCE_DIR}/editor")
set_target_properties(bg2e_composer PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.bg2e.apps.draw.bg2e-composer"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.bg2e.apps.draw.bg2e-composer"
    MACOSX_BUNDLE_BUNDLE_NAME "bg2e Composer (draw)")
