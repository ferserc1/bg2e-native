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

#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include "GeometryCommands.hpp"

#include <bg2e/base/Log.hpp>
#include <bg2e/geo/modifiers.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>
#include <bg2e/math/glm.hpp>

namespace bg2e_composer::command::geometry {
namespace {
using Mesh = bg2e::draw::Drawable::Mesh;

bool finite(const glm::vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool finite(const glm::mat4& matrix)
{
    for (int column = 0; column < 4; ++column)
    {
        if (!finite(glm::vec3(matrix[column])) || !std::isfinite(matrix[column].w))
        {
            return false;
        }
    }
    return true;
}

void validateData(const Mesh& mesh)
{
    if (mesh.vertices.empty() || mesh.indices.empty() || mesh.submeshes.empty() ||
        mesh.vertices.size() > UINT32_MAX || mesh.indices.size() > UINT32_MAX)
    {
        throw std::invalid_argument("Geometry edit requires nonempty 32-bit triangle geometry");
    }
    for (const auto& vertex : mesh.vertices)
    {
        if (!finite(vertex.position) || !finite(vertex.normal) || !finite(vertex.tangent) ||
            !std::isfinite(vertex.texCoord0.x) || !std::isfinite(vertex.texCoord0.y) ||
            !std::isfinite(vertex.texCoord1.x) || !std::isfinite(vertex.texCoord1.y))
        {
            throw std::invalid_argument("Geometry edit requires finite vertex attributes");
        }
    }
    for (auto index : mesh.indices)
    {
        if (index >= mesh.vertices.size())
        {
            throw std::invalid_argument("Geometry index is out of range");
        }
    }
    for (const auto& submesh : mesh.submeshes)
    {
        if (!submesh.indexCount || submesh.indexCount % 3 || submesh.firstIndex > mesh.indices.size() ||
            submesh.indexCount > mesh.indices.size() - submesh.firstIndex)
        {
            throw std::invalid_argument("Invalid geometry submesh range");
        }
    }
}

bool equal(const Mesh& a, const Mesh& b)
{
    if (a.indices != b.indices || a.vertices.size() != b.vertices.size() || a.submeshes.size() != b.submeshes.size())
    {
        return false;
    }
    for (size_t i = 0; i < a.submeshes.size(); ++i)
    {
        if (a.submeshes[i].firstIndex != b.submeshes[i].firstIndex || a.submeshes[i].indexCount != b.submeshes[i].indexCount)
        {
            return false;
        }
    }
    for (size_t i = 0; i < a.vertices.size(); ++i)
    {
        const auto& x = a.vertices[i];
        const auto& y = b.vertices[i];
        if (x.position != y.position || x.normal != y.normal || x.tangent != y.tangent ||
            x.texCoord0 != y.texCoord0 || x.texCoord1 != y.texCoord1)
        {
            return false;
        }
    }
    return true;
}

const char* name(Operation operation)
{
    switch (operation)
    {
    case Operation::ApplyTransform: return "Apply Transform";
    case Operation::ApplyScale: return "Apply Scale";
    case Operation::ZUpToYUp: return "Convert geometry from Z up to Y up";
    case Operation::Center: return "Center geometry";
    case Operation::PutOnFloor: return "Put geometry on floor";
    case Operation::CentimetersToMeters: return "Convert geometry from centimeters to meters";
    case Operation::MetersToCentimeters: return "Convert geometry from meters to centimeters";
    }
    throw std::invalid_argument("Unknown geometry operation");
}
}

GeometryEdit::GeometryEdit(const std::shared_ptr<StageScene>& stage,
    const std::vector<std::weak_ptr<bg2e::scene::Node>>& nodes, Operation operation, std::function<void()> stopProducers)
    : _stage(stage), _stopProducers(std::move(stopProducers)), _operation(operation), _info{name(operation), "geometry.transform"}
{
    planSelectedNodes(stage, nodes);
    if (!_targets.empty())
    {
        validate();
        prepareInitial();
    }
}

GeometryEdit::GeometryEdit(const std::shared_ptr<StageScene>& stage,
    const bg2e::manipulation::SelectionItem& target, const Mesh& prepared, std::function<void()> stopProducers, std::function<bool()> sourceValid)
    : _stage(stage), _stopProducers(std::move(stopProducers)), _sourceValid(std::move(sourceValid)), _replacement(true), _info{"Replace prepared geometry", "geometry.replace"}
{
    validateData(prepared);
    captureTargets(stage, {target});
    if (_groups.size() != 1 || prepared.submeshes.size() != _groups.front().mesh.lock()->submeshes.size())
    {
        throw std::invalid_argument("Prepared geometry must preserve submesh membership");
    }
    _groups.front().after = std::make_shared<Mesh>(prepared);
    prepareInitial();
}

TransformGeometry::TransformGeometry(const std::shared_ptr<StageScene>& stage,
    const std::vector<std::weak_ptr<bg2e::scene::Node>>& nodes, Operation operation, std::function<void()> stopProducers)
    : GeometryEdit(stage, nodes, operation, std::move(stopProducers))
{
}

ReplaceGeometry::ReplaceGeometry(const std::shared_ptr<StageScene>& stage,
    const bg2e::manipulation::SelectionItem& target, const bg2e::draw::Drawable::Mesh& prepared, std::function<void()> stopProducers, std::function<bool()> sourceValid)
    : GeometryEdit(stage, target, prepared, std::move(stopProducers), std::move(sourceValid))
{
}

GeometryEdit::Pose& GeometryEdit::pose(const std::shared_ptr<bg2e::scene::Node>& node)
{
    auto [it, inserted] = _poses.try_emplace(node.get());
    auto& edit = it->second;
    if (inserted)
    {
        edit.node = node;
        if (auto* transform = node->transform())
        {
            edit.transform = std::static_pointer_cast<bg2e::scene::TransformComponent>(transform->shared_from_this());
            edit.before = edit.after = transform->matrix();
        }
        else
        {
            edit.added = true;
            edit.transform = std::make_shared<bg2e::scene::TransformComponent>();
        }
    }
    return edit;
}

const char* GeometryEdit::planBake(const std::shared_ptr<bg2e::scene::Node>& node,
    const bg2e::draw::Drawable& drawable, Target& target, Group& group)
{
    using bg2e::scene::TransformComponent;
    const auto pending = _poses.find(node.get());
    if (!node->transform())
    {
        return "requires a TransformComponent";
    }
    const auto matrix = pending == _poses.end() ? node->transform()->matrix() : pending->second.after;
    const auto determinant = glm::determinant(glm::dmat3(matrix));
    if (!finite(matrix) || !std::isfinite(determinant) || determinant == 0)
    {
        return "the node transform is singular or non-finite";
    }
    glm::mat4 remaining(1);
    group.bake = matrix;
    if (_operation == Operation::ApplyScale)
    {
        const auto scale = TransformComponent::extractScale(matrix);
        if (!finite(scale) || glm::compMin(scale) == 0)
        {
            return "the node axis lengths are zero or non-finite";
        }
        remaining = matrix;
        group.bake = glm::scale(glm::mat4(1), scale);
        for (int axis = 0; axis < 3; ++axis)
        {
            remaining[axis] /= scale[axis];
        }
    }
    if (group.bake == glm::mat4(1))
    {
        return nullptr;
    }
    for (uint32_t sub = 0; sub < drawable.submeshesCount(); ++sub)
    {
        const auto frame = drawable.submeshTransform(sub);
        if (!finite(frame) || glm::determinant(glm::dmat4(frame)) == 0)
        {
            return "a submesh coordinate frame is singular or non-finite";
        }
        group.frames.push_back(frame);
    }
    pose(node).after = remaining;
    for (const auto& child : node->children())
    {
        auto& childPose = pose(child);
        childPose.after = group.bake * childPose.after;
        target.children.push_back(child);
    }
    return nullptr;
}

void GeometryEdit::planSelectedNodes(const std::shared_ptr<StageScene>& stage,
    const std::vector<std::weak_ptr<bg2e::scene::Node>>& nodes)
{
    using namespace bg2e::scene;
    if (!stage || !stage->document().root)
    {
        throw std::invalid_argument("Geometry editing requires an open document");
    }
    // A selected child's effective local matrix includes any bake from its parent.
    std::vector<std::pair<size_t, std::shared_ptr<Node>>> ordered;
    std::set<Node*> seen;
    for (const auto& weak : nodes)
    {
        if (auto node = weak.lock(); node && stage->contains(node.get()) && seen.insert(node.get()).second)
        {
            size_t depth = 0;
            for (auto parent = node->parent(); parent; parent = parent->parent())
            {
                ++depth;
            }
            ordered.emplace_back(depth, node);
        }
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b)
    {
        return a.first < b.first;
    });
    const bool bake = _operation == Operation::ApplyTransform || _operation == Operation::ApplyScale;
    for (const auto& entry : ordered)
    {
        const auto& node = entry.second;
        auto component = node->drawable();
        auto drawable = component ? component->drawable() : nullptr;
        auto builder = node->getComponent<GeometryBuilderComponent>();
        const char* reason = nullptr;
        if (node->drawableInstance())
        {
            reason = "DrawableInstance geometry belongs to its owner";
        }
        else if (node->getComponent<PrimitiveDrawableComponent>())
        {
            reason = "use Drawable > Convert to Drawable before editing procedural geometry";
        }
        else if (!drawable || !drawable->mesh() || !drawable->isLoaded())
        {
            reason = "requires a loaded Drawable";
        }
        else if (builder && builder->outputOwner() == component)
        {
            reason = "the Drawable is generated by GeometryBuilderComponent";
        }
        else if (node->getComponent<TextComponent>())
        {
            reason = "the Drawable is generated by TextComponent";
        }
        Group group;
        Target target{node, drawable, _groups.size()};
        if (!reason && bake)
        {
            reason = planBake(node, *drawable, target, group);
        }
        if (reason)
        {
            bg2e_log_warning << name(_operation) << " skipped node '" << node->name()
                << "' (" << reason << ")" << bg2e_log_end;
            continue;
        }
        if (bake && group.bake == glm::mat4(1))
        {
            continue;
        }
        group.mesh = drawable->mesh();
        _groups.push_back(std::move(group));
        _targets.push_back(std::move(target));
    }
    _effective = !_poses.empty();
}

void GeometryEdit::captureTargets(const std::shared_ptr<StageScene>& stage,
    const std::vector<bg2e::manipulation::SelectionItem>& targets)
{
    if (!stage || !stage->document().root)
    {
        throw std::invalid_argument("Geometry editing requires an open document");
    }
    for (const auto& item : targets)
    {
        auto node = item.node.lock();
        auto drawable = item.lockMesh();
        if (!node || !stage->contains(node.get()) || !drawable || !drawable->mesh())
        {
            throw std::invalid_argument("Geometry target is stale");
        }
        const auto found = std::find_if(_groups.begin(), _groups.end(), [&](const auto& group)
        {
            return group.mesh.lock() == drawable->mesh();
        });
        if (found == _groups.end())
        {
            Group group;
            group.mesh = drawable->mesh();
            _groups.push_back(std::move(group));
        }
    }
    std::set<bg2e::draw::Drawable*> seen;
    const auto visit = [&](const auto& self, const std::shared_ptr<bg2e::scene::Node>& node) -> void
    {
        auto drawable = node->drawable() ? node->drawable()->drawable() : nullptr;
        if (drawable)
        {
            for (size_t i = 0; i < _groups.size(); ++i)
            {
                if (_groups[i].mesh.lock() == drawable->mesh() && seen.insert(drawable.get()).second)
                {
                    _targets.push_back({node, drawable, i});
                }
            }
        }
        for (const auto& child : node->children())
        {
            self(self, child);
        }
    };
    visit(visit, stage->document().root);
    validate();
}

void GeometryEdit::validate() const
{
    auto stage = _stage.lock();
    if (!stage || _groups.empty() || _targets.empty())
    {
        throw std::logic_error("Geometry command has no live targets");
    }
    for (const auto& [key, edit] : _poses)
    {
        auto node = edit.node.lock();
        auto expected = edit.added && !_applied ? nullptr : edit.transform.get();
        if (!node || !stage->contains(node.get()) || node->transform() != expected ||
            (expected && expected->matrix() != (_applied ? edit.after : edit.before)) || !finite(edit.after))
        {
            throw std::logic_error("Geometry target transform changed or is invalid");
        }
    }
    for (const auto& group : _groups)
    {
        auto mesh = group.mesh.lock();
        if (!mesh)
        {
            throw std::logic_error("Geometry storage identity is stale");
        }
        validateData(*mesh);
    }
    for (const auto& target : _targets)
    {
        auto node = target.node.lock();
        auto drawable = target.drawable.lock();
        if (!node || !stage->contains(node.get()) || !drawable || !node->drawable() ||
            node->drawable()->drawable() != drawable || drawable->mesh() != _groups[target.group].mesh.lock() ||
            !drawable->isLoaded() || !drawable->drawMesh() ||
            !equal(*drawable->mesh(), drawable->drawMesh()->meshData()))
        {
            throw std::logic_error("Geometry identity or raster realization changed");
        }
        const auto& frames = _groups[target.group].frames;
        if (!frames.empty())
        {
            if (node->children().size() != target.children.size() ||
                !std::equal(target.children.begin(), target.children.end(), node->children().begin(),
                    [](const auto& captured, const auto& child)
                    {
                        return captured.lock() == child;
                    }) || frames.size() != drawable->submeshesCount())
            {
                throw std::logic_error("Geometry target children or submesh membership changed");
            }
            for (uint32_t sub = 0; sub < frames.size(); ++sub)
            {
                if (frames[sub] != drawable->submeshTransform(sub))
                {
                    throw std::logic_error("Submesh coordinate frame changed");
                }
            }
        }
        const auto& tracing = drawable->rayTracingMeshes();
        if (tracing.size() != (drawable->rayTracingEnabled() ? drawable->submeshesCount() : 0))
        {
            throw std::logic_error("Geometry acceleration membership changed");
        }
        for (size_t sub = 0; sub < tracing.size(); ++sub)
        {
            const auto& blas = tracing[sub];
            const auto range = drawable->mesh()->submeshes[sub];
            if (!blas || !blas->isBuilt() || blas->device() != drawable->engine()->device() ||
                blas->description().vertexBuffer != drawable->drawMesh()->vertexBuffer() ||
                blas->description().indexBuffer != drawable->drawMesh()->indexBuffer() ||
                blas->description().firstIndex != range.firstIndex || blas->description().indexCount != range.indexCount)
            {
                throw std::logic_error("Geometry acceleration realization changed");
            }
        }
    }
    // New live aliases cannot silently keep an old raster representation.
    const auto visit = [&](const auto& self, const std::shared_ptr<bg2e::scene::Node>& node) -> void
    {
        auto drawable = node->drawable() ? node->drawable()->drawable() : nullptr;
        if (drawable)
        {
            for (const auto& group : _groups)
            {
                if (drawable->mesh() == group.mesh.lock() && std::none_of(_targets.begin(), _targets.end(), [&](const auto& target)
                    { return target.drawable.lock() == drawable; }))
                {
                    throw std::logic_error("Geometry acquired a new document raster owner");
                }
            }
        }
        for (const auto& child : node->children())
        {
            self(self, child);
        }
    };
    visit(visit, stage->document().root);
}

void GeometryEdit::prepareInitial()
{
    if (_stopProducers)
    {
        _stopProducers();
    }
    for (auto& group : _groups)
    {
        auto source = group.mesh.lock();
        group.before = std::make_shared<Mesh>(*source);
        if (!_replacement)
        {
            auto next = std::make_shared<Mesh>(*source);
            using namespace bg2e::geo;
            const auto applyModifier = [&](auto modifier)
            {
                modifier.setMesh(next.get());
                modifier.apply();
            };
            switch (_operation)
            {
            case Operation::Center:
                applyModifier(CenterGeometryModifier<Mesh>{});
                break;
            case Operation::PutOnFloor:
                applyModifier(PutOnFloorGeometryModifier<Mesh>{});
                break;
            case Operation::ZUpToYUp:
                applyModifier(ConvertAxisModifier<Mesh>(ConvertAxisModifier<Mesh>::Mode::ZtoY, false));
                break;
            case Operation::CentimetersToMeters:
                applyModifier(ScalePositionsModifier<Mesh>(0.01f));
                break;
            case Operation::MetersToCentimeters:
                applyModifier(ScalePositionsModifier<Mesh>(100.0f));
                break;
            case Operation::ApplyTransform:
            case Operation::ApplyScale:
                applyModifier(BakeGeometryTransformModifier<Mesh>(group.bake, group.frames));
                break;
            }
            group.after = std::move(next);
        }
        validateData(*group.after);
        _effective = _effective || !equal(*group.before, *group.after);
    }
    if (!_effective)
    {
        return;
    }
    for (auto& target : _targets)
    {
        target.alternate = target.drawable.lock()->prepareGeometry(*_groups[target.group].after);
    }
}


const bg2e::app::CommandInfo& GeometryEdit::info() const noexcept
{
    return _info;
}

bg2e::app::CommandResult GeometryEdit::execute() noexcept
{
    return apply(true, true);
}

bg2e::app::CommandResult GeometryEdit::undo() noexcept
{
    return apply(false, false);
}

bg2e::app::CommandResult GeometryEdit::redo() noexcept
{
    return apply(true, false);
}

bg2e::app::CommandResult GeometryEdit::publishPoses(bool forward) noexcept
{
    using namespace bg2e::app;
    const auto write = [](Pose& edit, bool apply)
    {
        auto node = edit.node.lock();
        if (!node)
        {
            throw std::logic_error("Geometry target node expired");
        }
        if (edit.added)
        {
            if (apply && node->transform() != edit.transform.get())
            {
                node->addComponent(edit.transform);
            }
            else if (!apply && node->transform() == edit.transform.get())
            {
                node->removeComponent(edit.transform);
            }
        }
        edit.transform->setMatrix(apply ? edit.after : edit.before);
    };
    for (auto it = _poses.begin(); it != _poses.end(); ++it)
    {
        try
        {
            write(it->second, forward);
        }
        catch (...)
        {
            try
            {
                // Include the failing attachment in case it changed membership.
                for (auto undo = std::make_reverse_iterator(std::next(it)); undo != _poses.rend(); ++undo)
                {
                    write(undo->second, !forward);
                }
                return {CommandStatus::Failed, "Could not publish geometry target transforms"};
            }
            catch (...)
            {
                return {CommandStatus::Faulted, "Could not restore geometry target transforms"};
            }
        }
    }
    return {CommandStatus::Applied, {}};
}

bg2e::app::CommandResult GeometryEdit::apply(bool forward, bool initial) noexcept
{
    using namespace bg2e::app;
    if ((initial && _captured) || (!initial && (!_captured || _applied == forward)))
    {
        return {CommandStatus::Rejected, "Geometry command has no matching replay state"};
    }
    try
    {
        if (initial && _sourceValid && !_sourceValid())
        {
            return {CommandStatus::Rejected, "Prepared geometry job or source revision changed"};
        }
        if (_targets.empty() && initial)
        {
            return {};
        }
        validate();
        if (!_effective && initial)
        {
            return {};
        }
        std::vector<std::shared_ptr<Mesh>> sources;
        std::vector<Mesh> candidates;
        for (const auto& group : _groups)
        {
            auto source = group.mesh.lock();
            if (!equal(*source, *(_applied ? group.after : group.before)))
            {
                return {CommandStatus::Rejected, "Geometry contents changed outside this command"};
            }
            sources.push_back(source);
            candidates.push_back(*(forward ? group.after : group.before));
        }
        if (_stopProducers)
        {
            _stopProducers();
        }
        std::vector<std::shared_ptr<bg2e::draw::Drawable>> drawables;
        for (const auto& target : _targets)
        {
            auto drawable = target.drawable.lock();
            if (!drawable->canExchangeGeometry(target.alternate))
            {
                return {CommandStatus::Rejected, "Prepared geometry owner changed"};
            }
            drawables.push_back(drawable);
        }
        // Drain all readers of the old CPU/raster/BLAS version before exchange.
        drawables.front()->engine()->device()->waitIdleForResourceUpdate();
        const auto poses = publishPoses(forward);
        if (!poses.accepted())
        {
            return poses;
        }
        // Every fallible allocation/upload has completed. Retain displaced CPU
        // data locally and complete GPU versions in the command throughout publication.
        for (size_t i = 0; i < sources.size(); ++i)
        {
            using std::swap;
            swap(*sources[i], candidates[i]);
        }
        for (size_t i = 0; i < drawables.size(); ++i)
        {
            if (!drawables[i]->exchangeGeometry(_targets[i].alternate))
            {
                bool recovered = publishPoses(!forward).accepted();
                for (size_t j = 0; j < i; ++j)
                {
                    recovered = drawables[j]->exchangeGeometry(_targets[j].alternate) && recovered;
                }
                for (size_t j = 0; j < sources.size(); ++j)
                {
                    using std::swap;
                    swap(*sources[j], candidates[j]);
                }
                return {recovered ? CommandStatus::Failed : CommandStatus::Faulted, "Geometry batch publication failed"};
            }
        }
        _captured = true;
        _applied = forward;
        return {CommandStatus::Applied, {}};
    }
    catch (...)
    {
        return {CommandStatus::Failed, "Geometry preparation failed; live data and bindings are unchanged"};
    }
}

}
