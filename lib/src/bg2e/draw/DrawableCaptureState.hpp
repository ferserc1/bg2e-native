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

#include <bg2e/draw/DrawableCache.hpp>

#include <optional>

namespace bg2e::draw::detail {

// Private companion to the original material and transform definitions.
struct DrawableCaptureState {
    // Snapshot the incoming definitions before applying owner edits and
    // uploading the final geometry. No source path or lookup alias is created.
    static DrawableCacheResult registerEmbedded(DrawableCache& cache, std::shared_ptr<Drawable> resource,
        const std::string& displayName, const std::function<void(Drawable&)>& prepareOwner);

    // No value means that the resident geometry is missing or needs refresh.
    static std::optional<bool> originalTracing(const DrawableResourceHandle& handle) noexcept;
};

}
