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

#include "LibraryPaths.hpp"

#include <bg2e/lib/Library.hpp>
#include <bg2e/json/NodeReader.hpp>

#include <map>
#include <optional>
#include <set>
#include <tuple>

namespace bg2e::lib::detail {

class SharedEditStrategy {
  public:
    struct Identity {
        std::filesystem::path source;
        std::string live;
        uint64_t revision;

        bool operator<(const Identity& other) const
        {
            return std::tie(source, live, revision) < std::tie(other.source, other.live, other.revision);
        }
    };

    static Identity identify(const std::filesystem::path& source, const std::string& live, uint64_t revision)
    {
        if (live.empty())
        {
            return {source, {}, 0};
        }
        return {{}, live, revision};
    }

    struct Registered {
        const ModelNode* model;
        std::string idPath;
    };

    SharedEditStrategy(const Library& library, const std::filesystem::path& directory)
        : _library(library), _directory(directory)
    {
        index(library.root(), {});
    }

    Registered requireLink(const std::string& idPath) const
    {
        validateId(idPath);
        const auto* model = dynamic_cast<const ModelNode*>(_library.findByIdPath(idPath));
        if (!model)
        {
            throw std::invalid_argument("No addressable destination model at " + idPath);
        }
        return {model, idPath};
    }

    // The database verifies availability and package contents after selection.
    std::optional<Registered> candidate(const Identity& identity, const std::string& link,
        const std::map<Identity, std::filesystem::path>& copies) const
    {
        if (!link.empty())
        {
            return requireLink(link);
        }
        if (identity.live.empty())
        {
            if (const auto direct = _registered.find(identity.source); direct != _registered.end())
            {
                return direct->second;
            }
        }
        if (const auto prior = copies.find(identity); prior != copies.end())
        {
            if (const auto found = _registered.find(prior->second); found != _registered.end())
            {
                return found->second;
            }
        }
        return std::nullopt;
    }

    // Only the group's marker gives permission to extend it. Hidden status
    // alone does not distinguish an editor-owned group from a user's group.
    const GroupNode* generatedGroup() const
    {
        const GroupNode* result = nullptr;
        const auto& root = _library.root();
        for (std::size_t i = 0; i < root.size(); ++i)
        {
            const auto& node = root.at(i);
            if (node.id() != "drawables")
            {
                continue;
            }
            const auto* group = dynamic_cast<const GroupNode*>(&node);
            if (result || !group || !node.metadata() ||
                json::ObjectReader(node.metadata()).getString("bg2eGenerated") != "drawables")
            {
                throw std::invalid_argument("Reserved root ID 'drawables' is ambiguous or already in use");
            }
            result = group;
        }
        return result;
    }

    static std::unique_ptr<GroupNode> makeGroup()
    {
        auto group = std::make_unique<GroupNode>();
        group->setId("drawables");
        group->setName("Shared Drawables");
        group->setHidden(true);
        group->setMetadata(json::JSON(json::JsonObject{{"bg2eGenerated", json::JSON("drawables")}}));
        return group;
    }

    std::string reserveId(const NodeList& siblings, const std::string& name)
    {
        auto& ids = _reserved[&siblings];
        if (ids.empty())
        {
            for (std::size_t i = 0; i < siblings.size(); ++i)
            {
                ids.insert(siblings.at(i).id());
            }
        }
        std::string stem;
        for (const unsigned char ch : name)
        {
            if (ch >= 'a' && ch <= 'z')
            {
                stem += static_cast<char>(ch - 'a' + 'A');
            }
            else if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))
            {
                stem += static_cast<char>(ch);
            }
            else if (!stem.empty() && stem.back() != '_')
            {
                stem += '_';
            }
        }
        if (stem.empty())
        {
            stem = "MODEL";
        }
        auto id = stem;
        for (std::size_t suffix = 2; !ids.insert(id).second; ++suffix)
        {
            id = stem + "_" + std::to_string(suffix);
        }
        return id;
    }

    std::unique_ptr<ModelNode> makeModel(const NodeList& siblings, const std::string& name,
        const std::filesystem::path& file, bool hidden)
    {
        auto model = std::make_unique<ModelNode>();
        model->setName(name);
        model->setId(reserveId(siblings, name));
        model->setHidden(hidden);
        model->setFile(ResourceReference(file));
        return model;
    }

  private:
    void index(const NodeList& list, const std::string& prefix)
    {
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const auto& node = list.at(i);
            const auto path = prefix + node.id();
            if (node.id().find('/') != std::string::npos)
            {
                continue;
            }
            try
            {
                validateId(path);
            }
            catch (const std::invalid_argument&)
            {
                continue;
            }
            if (const auto* group = dynamic_cast<const GroupNode*>(&node))
            {
                index(group->children(), path + "/");
            }
            else if (const auto* model = dynamic_cast<const ModelNode*>(&node);
                model && _library.findByIdPath(path) == model)
            {
                const auto& file = model->file().path();
                if (!file.empty() && !file.has_root_path())
                {
                    _registered.try_emplace((_directory / file).lexically_normal(), Registered{model, path});
                }
            }
        }
    }

    const Library& _library;
    std::filesystem::path _directory;
    std::map<std::filesystem::path, Registered> _registered;
    std::map<const NodeList*, std::set<std::string>> _reserved;
};

}
