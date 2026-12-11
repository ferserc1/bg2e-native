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

namespace bg2e::json {
class JsonNode;
}

namespace bg2e::ui {

class BG2E_API JsonViewer {
  public:
    // The ID identifies the viewer within its parent. A null value displays
    // JSON null. Height is in logical pixels; zero grows with the content.
    // The root counts as the first expanded level. Use -1 to expand all levels.
    static void draw(const char* id, const json::JsonNode* value,
        float maxHeight = 400.0f, int expandedLevels = 3);
};

}
