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

#include <cstdint>
#include <string>

namespace bg2e::ui {

// Use one stable prefix per panel. Recreate the generator or reset it before
// drawing the same sequence of widgets on the next frame.
class BG2E_API LabelGenerator {
public:
    explicit LabelGenerator(const std::string& prefix);

    // Automatic IDs depend on the caption and call order.
    std::string operator()(const std::string& text = {});
    // A unique key keeps the ID stable across caption and layout changes.
    // Keyed calls leave the automatic sequence untouched.
    std::string operator()(const std::string& text, const std::string& key) const;

    void reset();

private:
    std::string _prefix;
    std::uint64_t _counter = 0;
};

}
