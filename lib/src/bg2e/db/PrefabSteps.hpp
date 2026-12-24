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

#include "PrefabGeometry.hpp"
#include <bg2e/scene/Node.hpp>

#include <coroutine>
#include <utility>

namespace bg2e::db::detail {

// A resource occupies one equal interval. Within it, split each submesh by
// codec phase and interpolate at the existing 4096-element cancellation points.
inline GeometryProgress geometryRange(const scene::SceneProgressCallback& notify,
    const GeometryProgress& check, size_t index, size_t count, size_t parts, bool encoding)
{
    return [=](size_t part, std::string_view phase, size_t done, size_t total)
    {
        if (notify && count && parts)
        {
            const int slot = phase == "index" ? (encoding ? 5 : 0) : phase == "vertex" ? 1 :
                phase == "normal" ? 2 : phase == "texCoord0" ? 3 : phase == "texCoord1" ? 4 :
                phase == "tangents" ? 5 : 0;
            const double fraction = total ? double(done) / total : 0;
            const double position = (part + (slot + fraction) / 6.0) / parts;
            notify(std::string(encoding ? "Encode " : "Decode ") + std::string(phase),
                int(10000 * (index + position) / count), 10000);
        }
        return !check || check(part, phase, done, total);
    };
}

// A suspended frame owns its locals, including temporary cache registrations.
// Resume and destroy on the owning thread. Direct calls drain the same frames.
class PrefabSteps {
  public:
    struct promise_type {
        bool success = false;

        PrefabSteps get_return_object()
        {
            return PrefabSteps(std::coroutine_handle<promise_type>::from_promise(*this));
        }
        std::suspend_always initial_suspend() noexcept
        {
            return {};
        }
        std::suspend_always final_suspend() noexcept
        {
            return {};
        }
        std::suspend_always yield_value(int) noexcept
        {
            return {};
        }
        void return_value(bool result) noexcept
        {
            success = result;
        }
        void unhandled_exception() noexcept
        {
            success = false;
        }
    };

    using Handle = std::coroutine_handle<promise_type>;

    explicit PrefabSteps(Handle frame) : _frame(frame)
    {
    }
    PrefabSteps(PrefabSteps&& other) noexcept : _frame(std::exchange(other._frame, {}))
    {
    }
    ~PrefabSteps()
    {
        if (_frame)
        {
            _frame.destroy();
        }
    }

    bool advance()
    {
        if (!_frame.done())
        {
            _frame.resume();
        }
        return !_frame.done();
    }
    bool success() const
    {
        return _frame.done() && _frame.promise().success;
    }
    bool finish()
    {
        while (advance())
        {
        }
        return success();
    }

  private:
    Handle _frame;
};

}
