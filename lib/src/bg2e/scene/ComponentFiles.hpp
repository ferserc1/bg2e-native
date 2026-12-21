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

#include <mutex>
#include <set>
#include <string>

namespace bg2e::scene::detail {

// Background inspection must not access the live factory registry or invoke plugin code.
class FilelessComponents {
  public:
    static FilelessComponents& get()
    {
        static FilelessComponents declarations;
        return declarations;
    }

    void add(const std::string& type)
    {
        std::lock_guard lock(_mutex);
        _types.insert(type);
    }
    void remove(const std::string& type)
    {
        std::lock_guard lock(_mutex);
        _types.erase(type);
    }
    bool contains(const std::string& type)
    {
        std::lock_guard lock(_mutex);
        return _types.contains(type);
    }

  private:
    std::mutex _mutex;
    std::set<std::string> _types;
};

}
