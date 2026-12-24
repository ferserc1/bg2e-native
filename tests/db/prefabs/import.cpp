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

#include <bg2e/db/PrefabImport.hpp>
#include <bg2e/db/detail/EditableScene.hpp>
#include <bg2e/db/detail/PrefabOperation.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/utils/utils.hpp>

#include <fstream>

namespace bg2e::db::tests {
namespace {
namespace fs = std::filesystem;

bool importCases(const fs::path& scratch, const fs::path& fixtures)
{
    using json::JSON;
    using json::ObjectReader;
    auto anchor = loadPrefab(fixtures / "Anchor");
    if (!anchor || anchor->parent() || !anchor->transform() || !anchor->children().empty() ||
        anchor->identifier() == "anchor" || anchor->worldPosition().x != 3.f)
    {
        return false;
    }

    std::string error;
    auto document = readPrefabDocument(fixtures / "Triangles", error);
    if (!document)
    {
        return false;
    }
    const auto root = *ObjectReader(document).getArray("scene")->getObject(0);
    const auto children = *root.getArray("children");
    const auto owner = *children.getObject(0)->getArray("components")->getObject(1);
    const auto linked = *children.getObject(1)->getArray("components")->getObject(1);
    const auto solo = *children.getObject(2)->getArray("components")->getObject(1);
    auto& components = children.getObject(1)->getArray("components")->node()->listValue();
    components.insert(components.begin(), JSON(json::JsonObject{{"type", JSON("UnavailablePlugin")},
        {"path", JSON("opaque")}, {"targetNodeId", JSON("unresolved-plugin-link")}}));
    root.getArray("components")->node()->listValue().push_back(components.front());
    auto& transform = root.getArray("components")->getNode(0)->objectValue();
    transform["targetNodeId"] = JSON("linked");
    transform["sourceNodeId"] = JSON("root");
    transform["nodeId"] = JSON("owner");
    transform["nodeIds"] = JSON(json::JsonList{JSON("solo"), JSON("owner")});
    linked.node()->objectValue()["priority"] = JSON(17);
    document->objectValue()["mainCamera"] = JSON("linked");
    document->objectValue()["mainPlayer"] = JSON("owner");
    const auto folder = scratch / "Demo";
    const auto write = [&]()
    {
        return writePrefabDocument(document, folder, error);
    };
    if (!write())
    {
        return false;
    }
    detail::PrefabOperation staged(folder, nullptr, {}, {});
    if (!staged.finish() || !staged.candidate() || staged.report().warnings.size() != 2 ||
        staged.report().warnings.front().find("UnavailablePlugin") == std::string::npos)
    {
        return false;
    }
    int last = -1;
    int completions = 0;
    bool ordered = true;
    auto first = std::dynamic_pointer_cast<detail::PrefabRoot>(loadPrefab(folder,
        [&](const std::string&, int done, int total)
        {
            ordered = ordered && done >= last && done >= 0 && done <= total && total == 10000;
            completions += done == total;
            last = done;
        }));
    auto second = std::dynamic_pointer_cast<detail::PrefabRoot>(loadPrefab(folder / "Demo.bg2prefab"));
    if (!first || !second || !ordered || completions != 1 || last != 10000 || first->name() != "Triangles" || first->parent() ||
        first->children().size() != 3 || !first->transform() || first->components().size() != 1 ||
        first->resources.size() != 2 || first->placements.size() != 3 || first->nodeIds.size() != 4 ||
        first->nodeIds.at("linked") != first->children()[1]->identifier() ||
        first->nodeIds.at("root") != first->identifier())
    {
        return false;
    }
    for (const auto& [id, fresh] : first->nodeIds)
    {
        if (fresh == id || fresh == second->nodeIds.at(id))
        {
            return false;
        }
    }
    const auto& shared = first->resources.at("mesh-1");
    auto* instance = first->children()[1]->getComponent<scene::DrawableInstanceComponent>();
    auto* drawable = first->children()[0]->getComponent<scene::DrawableComponent>();
    if (!drawable || !drawable->resourcePath().empty() || !instance || !instance->resourcePath().empty() ||
        instance->priority() != 17 || !first->children()[1]->transform() || first->children()[1]->components().size() != 2 ||
        !shared.owner || shared.mesh->vertices.size() != 3 || shared.original.parts[0].material.roughness() != 0.9f ||
        shared.owner->parts[0].material.roughness() != 0.4f || first->resources.at("mesh-2").owner ||
        shared.mesh->vertices.data() == second->resources.at("mesh-1").mesh->vertices.data())
    {
        return false;
    }

    // A provider can be installed but fail to construct its component.
    auto& registry = scene::ComponentFactoryRegistry::get();
    const auto provider = base::allocateRegistrationOwner();
    const auto registered = registry.registerComponent("BrokenPrefabProbe", []() -> scene::Component*
    {
        return nullptr;
    }, provider);
    if (registered != scene::ComponentFactoryRegistry::RegistrationResult::Registered)
    {
        return false;
    }
    const auto sceneArray = *ObjectReader(document).getArray("scene");
    auto& rootComponents = root.getArray("components")->node()->listValue();
    rootComponents.insert(rootComponents.begin(), JSON(json::JsonObject{{"type", JSON("BrokenPrefabProbe")}}));
    rootComponents.insert(rootComponents.begin(), JSON(42));
    auto& branch = children.getObject(1)->node()->objectValue();
    branch["type"] = JSON("FutureNode");
    branch["children"] = JSON(json::JsonList{JSON(7), JSON(json::JsonObject{{"name", JSON("Survivor")}})});
    const auto partial = write() ? loadPrefab(folder) : nullptr;
    const auto legacy = detail::importLegacyPrefab(sceneArray, folder, LibraryResolver(nullptr, folder), {}, nullptr, false);
    registry.removeOwner(provider);
    for (const auto& result : {partial, legacy})
    {
        if (!result || !result->transform() || result->children().size() != 3 ||
            !result->children()[1]->transform() || result->children()[1]->children().size() != 1 ||
            result->children()[1]->children().front()->name() != "Survivor")
        {
            return false;
        }
    }
    branch["children"] = JSON(json::JsonList{});
    branch["type"] = JSON("Node");
    rootComponents.erase(rootComponents.begin(), rootComponents.begin() + 2);

    detail::PreparedPrefab prepared;
    transform["targetNodeId"]->setValue("outside");
    const auto unresolved = write() ? loadPrefab(folder) : nullptr;
    if (!unresolved || unresolved->transform() || unresolved->children().size() != 3 ||
        !unresolved->children()[1]->drawableInstance())
    {
        return false;
    }
    transform["targetNodeId"]->setValue("linked");
    const auto auditRejected = [&]()
    {
        return write() && !detail::preparePrefab(folder, prepared, error, {}, {}, nullptr,
            detail::PrefabReadMode::Audit) && !error.empty();
    };
    linked.getNode("drawableId")->setValue("missing");
    if (!auditRejected())
    {
        return false;
    }
    const auto missing = loadPrefab(folder);
    if (!missing || missing->children().size() != 3 || missing->children()[1]->drawableInstance() ||
        !missing->children()[1]->transform() || !missing->children()[0]->drawable() ||
        !missing->children()[2]->drawableInstance())
    {
        return false;
    }
    linked.getNode("drawableId")->setValue("mesh-1");
    children.getObject(2)->getNode("id")->setValue("owner");
    if (!auditRejected())
    {
        return false;
    }
    children.getObject(2)->getNode("id")->setValue("solo");
    solo.node()->objectValue()["path"] = JSON("model.bg2");
    if (!auditRejected())
    {
        return false;
    }
    solo.node()->objectValue().erase("path");
    auto& soloComponents = children.getObject(2)->getArray("components")->node()->listValue();
    soloComponents.push_back(owner.node());
    if (!auditRejected())
    {
        return false;
    }
    soloComponents.pop_back();
    auto& patch = linked.getArray("submeshes")->getObject(0)->getObject("material")->node()->objectValue();
    patch["normalTexture"] = JSON("../outside.png");
    std::ofstream(scratch / "outside.png") << "outside";
    if (!auditRejected())
    {
        return false;
    }
    patch["normalTexture"] = JSON("images/normal.png");
    if (!auditRejected())
    {
        return false;
    }
    std::error_code ec;
    fs::create_directory(folder / "images", ec);
    std::ofstream(folder / "images/normal.png") << "deferred image";
    if (ec || !detail::preparePrefab(folder, prepared, error))
    {
        return false;
    }
    auto buffers = ObjectReader(document).getObject("drawables")->getObject("mesh-1")
        ->getArray("submeshes")->getObject(0)->getObject("buffers");
    buffers->getNode("vertex")->setValue("AAAA");
    if (!auditRejected() || !prepared.tree)
    {
        return false;
    }
    const auto damaged = loadPrefab(folder);
    if (!damaged || damaged->children().size() != 3 || damaged->children()[0]->drawable() ||
        damaged->children()[1]->drawableInstance() || !damaged->children()[2]->drawableInstance())
    {
        return false;
    }
    // A failed second preparation must not invalidate an earlier candidate.
    const auto fields = *ObjectReader(prepared.tree).getArray("components")->getObject(0);
    auto retained = detail::constructPrefab(std::move(prepared), error);
    return retained && !prepared.tree && retained->resources.at("mesh-1").mesh->vertices.size() == 3 &&
        !retained->placements.back().component.expired() &&
        fields.getString("targetNodeId") == retained->children()[1]->identifier() &&
        fields.getString("nodeId") == retained->children()[0]->identifier() &&
        fields.getString("sourceNodeId") == retained->identifier() &&
        fields.getArray("nodeIds")->getString(0) == retained->children()[2]->identifier() &&
        fields.getArray("nodeIds")->getString(1) == retained->children()[0]->identifier();
}
}

// Run inside the engine test harness, with lib/src on the include path.
bool runPrefabImportProbe(const std::filesystem::path& parent, const std::filesystem::path& fixtures)
{
    std::error_code ec;
    const auto scratch = std::filesystem::canonical(parent, ec) / utils::uniqueId();
    if (ec || !std::filesystem::create_directory(scratch, ec))
    {
        return false;
    }
    const bool passed = importCases(scratch, fixtures);
    std::filesystem::remove_all(scratch, ec);
    return passed && !ec;
}

}
