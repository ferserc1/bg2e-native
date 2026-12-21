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

#include <bg2e/lib/Library.hpp>

#include <set>
#include <stdexcept>
#include <utility>

namespace bg2e::lib::detail {

// The caller keeps the sibling list structurally unchanged until commit or rollback.
class DetachedNodes {
  public:
    DetachedNodes(NodeList& siblings, const std::set<std::size_t>& indices)
        : _siblings(siblings)
    {
        auto& nodes = _siblings._nodes;
        if (!indices.empty() && *indices.rbegin() >= nodes.size())
        {
            throw std::out_of_range("Library node index");
        }
        _removed.reserve(indices.size());
        for (auto it = indices.rbegin(); it != indices.rend(); ++it)
        {
            _removed.emplace_back(*it, std::move(nodes[*it]));
            nodes.erase(nodes.begin() + *it);
        }
    }

    DetachedNodes(const DetachedNodes&) = delete;
    DetachedNodes& operator=(const DetachedNodes&) = delete;

    ~DetachedNodes()
    {
        // Erase retained capacity. Restore in ascending order without allocating.
        auto& nodes = _siblings._nodes;
        for (auto it = _removed.rbegin(); it != _removed.rend(); ++it)
        {
            nodes.insert(nodes.begin() + it->first, std::move(it->second));
        }
    }

    void commit() noexcept
    {
        for (auto& entry : _removed)
        {
            NodeList::invalidateHandles(*entry.second);
        }
        _removed.clear();
    }

  private:
    NodeList& _siblings;
    std::vector<std::pair<std::size_t, std::unique_ptr<Node>>> _removed;
};

}
