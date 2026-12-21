# Fail during staging if upstream host code no longer has the expected hook.
function(replace_host_text path anchor replacement)
    file(READ "${path}" code)
    string(FIND "${code}" "${anchor}" index)
    if(index EQUAL -1)
        message(FATAL_ERROR "Host template changed. Review ${path} near ${anchor}")
    endif()
    string(REPLACE "${anchor}" "${replacement}" code "${code}")
    file(WRITE "${path}" "${code}")
endfunction()

function(adapt_host app host)
    set(delegate "${app}/src/AppDelegate.cpp")
    set(main "${app}/src/main.cpp")
    if(host STREQUAL "composer")
        set(hook "AppDelegate::createScene()")
        replace_host_text("${main}" [=[bg2e::app::MainLoop loop("org.bg2e.apps.draw.bg2e-composer");]=]
            [=[bg2e::app::MainLoop loop("org.bg2e.apps.draw.bg2e-composer", bg2e::app::ApplicationMode::SdkComposer);]=])
        replace_host_text("${main}" "#include <bg2e/app/MainLoop.hpp>"
            "#include <bg2e/app/MainLoop.hpp>\n#include <bg2e/app/MessageBox.hpp>")
        replace_host_text("${main}" [=[bg2e_deep_trace("composer", "fatal", error.what());]=]
            [=[bg2e_deep_trace("composer", "fatal", error.what());
        bg2e::app::MessageBox::showError("bg2 engine Composer", error.what());]=])
    else()
        set(hook "AppDelegate::initScene()")
        replace_host_text("${main}" "#include <exception>" [=[#include <exception>
#ifdef BG2E_PACKAGE_PLAYER
#include <PackageCheck.hpp>
#endif]=])
        replace_host_text("${main}" [=[        bg2e::app::MainLoop loop("org.bg2e.apps.draw.bg2e-player");]=]
            [=[#ifdef BG2E_PACKAGE_PLAYER
        bg2e::app::MainLoop loop(APPLICATION_ID, bg2e::app::ApplicationMode::PackagedPlayer);
        if (argc == 2 && std::string_view(argv[1]) == "--bg2e-verify-package")
        {
            return application::verifyPackage();
        }
#else
        bg2e::app::MainLoop loop(APPLICATION_ID, bg2e::app::ApplicationMode::SdkPlayer);
#endif]=])
        replace_host_text("${main}" [=[        bg2e::app::MessageBox::showError("bg2e Player", error.what());]=]
            [=[#ifdef BG2E_PACKAGE_PLAYER
        if (argc == 2 && std::string_view(argv[1]) == "--bg2e-verify-package")
        {
            return 1;
        }
#endif
        bg2e::app::MessageBox::showError("bg2e Player", error.what());]=])
        replace_host_text("${main}" [=["bg2e Player"]=] APPLICATION_TITLE)
        replace_host_text("${main}" [=["bg2e_player: "]=] [=[APPLICATION_TITLE ": "]=])
        replace_host_text("${delegate}" [=["Cannot open scene"]=] [=[APPLICATION_TITLE " - Cannot open scene"]=])
        replace_host_text("${app}/src/Application.cpp" [=["draw.bg2e_player.graphics"]=]
            [=[APPLICATION_ID ".graphics"]=])
    endif()
    replace_host_text("${delegate}" [=[#include "AppDelegate.hpp"]=]
        [=[#include "AppDelegate.hpp"
#include <RequiredPlugin.hpp>]=])
    replace_host_text("${delegate}" "${hook}\n{" "${hook}\n{\n    application::requirePlugin();")
endfunction()
