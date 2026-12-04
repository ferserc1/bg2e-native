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

namespace bg2e::ui {

class UserInterface;

namespace skins {

// Opacity is the fraction of the window background that is opaque, in [0, 1].
// Both constructors throw std::invalid_argument for values outside this range or non-finite values.
class BG2E_API Dark final {
  public:
    explicit Dark(float windowOpacity = 0.8f);

  private:
    friend class bg2e::ui::UserInterface;
    float _windowOpacity;
};

class BG2E_API Light final {
  public:
    explicit Light(float windowOpacity = 0.8f);

  private:
    friend class bg2e::ui::UserInterface;
    float _windowOpacity;
};

}
}
