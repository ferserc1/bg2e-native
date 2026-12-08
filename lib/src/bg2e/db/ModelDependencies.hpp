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

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace bg2e::db::detail {

std::string lowercaseExtension(const std::filesystem::path& file);
bool hasModelDependencyReader(const std::string& extension);

// A warning sink supports best-effort inspection. Packaging passes no warning
// sink and requires relocatable references.
std::set<std::filesystem::path> readModelFiles(const std::filesystem::path& model,
    std::vector<std::string>* warnings = nullptr);

}
