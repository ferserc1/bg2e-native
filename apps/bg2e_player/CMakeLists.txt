cmake_minimum_required(VERSION 3.18)

set(APP_TARGET_NAME bg2e_player)
bundle_app_sdl(TARGET_NAME ${APP_TARGET_NAME})
target_include_directories(${APP_TARGET_NAME} PRIVATE ${SDL2_INCLUDE_DIRS})

if(APPLE)
    set(APP_BUNDLE_IDENTIFIER "org.bg2e.apps.draw.bg2e-player")
    set_target_properties(${APP_TARGET_NAME} PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "${APP_BUNDLE_IDENTIFIER}"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${APP_BUNDLE_IDENTIFIER}"
        MACOSX_BUNDLE_BUNDLE_NAME "bg2e Player"
    )
endif()
