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

#include <bg2e/common.hpp>

#include <functional>
#include <memory>
#include <string>

namespace bg2e::ui {

// Draw on the UI thread every frame while open. A modal captures application
// input while visible, including when its content is busy.
class BG2E_API ModalDialog {
  public:
    ModalDialog();
    ~ModalDialog();
    ModalDialog(const ModalDialog&) = delete;
    ModalDialog& operator=(const ModalDialog&) = delete;

    void setTitle(const std::string& title);
    void setSize(int width, int height);
    void setBusy(bool busy);
    bool isBusy() const;

    void open();
    void close();
    bool isOpen() const;
    void draw(const std::function<void()>& content);

    static bool blocksInput();

  private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}
