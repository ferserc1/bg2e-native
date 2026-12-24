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

#include <bg2e/geo/Mesh.hpp>
#include <bg2e/json/JsonNode.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace bg2e::db::detail {

enum class GeometryResult
{
    Success,
    Cancelled,
    Failed
};

// Return false to cancel. Counts are local to the current submesh and phase.
// The final tangent phase spans the whole mesh.
using GeometryProgress = std::function<bool(size_t submesh, std::string_view phase,
    size_t processed, size_t total)>;

// Produce one object per submesh with only its buffers field populated.
// Both operations leave the caller's output intact on failure or cancellation.
[[nodiscard]] GeometryResult encodePrefabGeometry(std::string_view id, const geo::Mesh& mesh,
    json::JsonList& submeshes, std::string& error, const GeometryProgress& progress = {});

[[nodiscard]] GeometryResult decodePrefabGeometry(std::string_view id, const json::JsonList& submeshes,
    geo::Mesh& mesh, std::string& error, const GeometryProgress& progress = {});

}
