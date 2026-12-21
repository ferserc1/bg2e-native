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

#include <cctype>
#include <utility>

namespace bg2e::lib::detail {

enum class EditPolicy
{
    Standalone,
    SharedCatalog
};

class StandaloneEditStrategy {
  public:
    struct Candidate {
        std::filesystem::path source;
        std::string name;
        std::filesystem::path folder;
        bool destinationExists = false;
        bool sharedDestination = false;
    };

    enum class Decision
    {
        CopyPackage,
        ReportCollision
    };

    static Candidate propose(const std::filesystem::path& source, const std::string& requestedName)
    {
        auto name = requestedName.empty() ? source.stem().string() : requestedName;
        auto folder = modelFolder(name);
        return {source, std::move(name), std::move(folder)};
    }

    // Each eligible entry owns a complete package, even for repeated sources.
    // Reject every participant in a destination conflict, independent of order.
    static Decision decide(const Candidate& candidate)
    {
        return candidate.destinationExists || candidate.sharedDestination
            ? Decision::ReportCollision : Decision::CopyPackage;
    }

    static std::filesystem::path modelFolder(std::string name)
    {
        for (auto& ch : name)
        {
            if (static_cast<unsigned char>(ch) < 32 || std::string_view("/\\:<>\"|?*").find(ch) != std::string_view::npos)
            {
                ch = '_';
            }
        }
        while (!name.empty() && (name.back() == '.' || name.back() == ' '))
        {
            name.pop_back();
        }
        if (name.empty())
        {
            name = "Model";
        }
        const auto device = modelId(name.substr(0, name.find('.')));
        if (device == "CON" || device == "PRN" || device == "AUX" || device == "NUL" ||
            (device.size() == 4 && (device.starts_with("COM") || device.starts_with("LPT")) &&
                device.back() >= '0' && device.back() <= '9'))
        {
            name.insert(name.begin(), '_');
        }
        return std::filesystem::path(name);
    }

    static std::unique_ptr<ModelNode> makeModel(const std::string& name, const std::filesystem::path& file)
    {
        auto node = std::make_unique<ModelNode>();
        node->setName(name);
        node->setId(modelId(name));
        node->setFile(ResourceReference(file));
        return node;
    }

  private:
    static std::string modelId(const std::string& name)
    {
        auto id = name;
        for (auto& ch : id)
        {
            const auto byte = static_cast<unsigned char>(ch);
            ch = std::isspace(byte) ? '_' : static_cast<char>(std::toupper(byte));
        }
        return id;
    }
};

}
