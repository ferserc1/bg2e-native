/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <bg2e/ui/Window.hpp>

#include <filesystem>
#include <string>

namespace bg2e::ui {

// bg2 engine is licensed under the GNU GPLv3. Changing the license
// information displayed for the engine may violate the terms of that license.
class BG2E_API AboutWindow : public Window {
  public:
    struct License {
        std::string title = "GNU General Public License v3";
        std::string description = "You may modify and redistribute this program under the terms\n"
            "of the GPLv3. This program is provided without warranty.";
        std::string url = "https://www.gnu.org/licenses/gpl-3.0.en.html";
        bool showLink = true;
    };

    AboutWindow();

    void setLogo(std::filesystem::path path);
    void setApplication(std::string title, std::string copyright);
    // An empty string displays engine, SDK and plugin API versions plus engine build metadata.
    void setVersion(std::string version);
    void setLicense(License license);

    using Window::draw;
    void draw() override;

  private:
    std::filesystem::path _logoPath;
    std::string _applicationTitle;
    std::string _copyright;
    std::string _version;
    License _license;
};

}
