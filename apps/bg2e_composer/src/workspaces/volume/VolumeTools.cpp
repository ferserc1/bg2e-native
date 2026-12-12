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

#include "../../EditorUi.hpp"
#include "../../AppDelegate.hpp"

#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/geobuild/PrimitiveDimensions.hpp>
#include <bg2e/ui/Button.hpp>
#include <bg2e/ui/Group.hpp>
#include <bg2e/ui/Image.hpp>
#include <bg2e/ui/Layout.hpp>
#include <bg2e/ui/Text.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/ui/Value.hpp>
#include <bg2e/ui/Vector.hpp>

#include <algorithm>
#include <any>
#include <array>
#include <utility>

namespace bg2e_composer {

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;

struct TransformEdit {
    PrimitiveId operand;
    glm::mat4 transform;
};

const char* kindName(PrimitiveKind kind)
{
    switch (kind)
    {
    case PrimitiveKind::Cube: return "Cube";
    case PrimitiveKind::Cylinder: return "Cylinder";
    case PrimitiveKind::Sphere: return "Sphere";
    }
    return "";
}

const char* operationName(const std::optional<BooleanOperation>& operation)
{
    if (!operation)
    {
        return "Seed";
    }
    switch (*operation)
    {
    case BooleanOperation::Union: return "Union";
    case BooleanOperation::Subtract: return "Subtract";
    case BooleanOperation::Intersect: return "Intersect";
    }
    return "";
}

glm::dmat3 rotationFrame(const glm::mat4& transform)
{
    const auto x = glm::normalize(glm::dvec3(transform[0]));
    const auto z = glm::normalize(glm::cross(x, glm::dvec3(transform[1])));
    return {x, glm::cross(z, x), z};
}

bool transformControls(Primitive& primitive, const glm::dmat4& world, DimensionHandle selected)
{
    auto& matrix = primitive.localTransform;
    bool changed = ui::Vector::dragVec3("Position", &matrix[3].x, 0.02f);

    const auto frame = rotationFrame(matrix);
    glm::dvec3 angles;
    glm::extractEulerAngleXYZ(glm::dmat4(frame), angles.x, angles.y, angles.z);
    angles = glm::degrees(angles);
    if (ui::Vector::dragVec3("Rotation", angles, 0.25f))
    {
        const auto radians = glm::radians(angles);
        const auto rotation = glm::dmat3(glm::eulerAngleXYZ(radians.x, radians.y, radians.z)) * glm::transpose(frame);
        for (int axis = 0; axis < 3; ++axis)
        {
            matrix[axis] = glm::vec4(glm::vec3(rotation * glm::dvec3(matrix[axis])), 0);
        }
        changed = true;
    }

    std::array<DimensionHandle, 3> handles;
    glm::dvec3 originalExtents{0.0};
    for (int axis = 0; axis < 3; ++axis)
    {
        handles[axis] = static_cast<int>(selected) / 2 == axis ?
            selected : static_cast<DimensionHandle>(2 * axis + 1);
        if (const auto gesture = DimensionGesture::begin(primitive, handles[axis], world, {}))
        {
            originalExtents[axis] = gesture->anchor().extent;
        }
    }

    auto extents = originalExtents;
    if (ui::Vector::dragVec3("Dimension", extents, 0.02f))
    {
        for (int axis = 0; axis < 3; ++axis)
        {
            if (extents[axis] == originalExtents[axis])
            {
                continue;
            }

            // Start from the current matrix so edits to multiple axes compose.
            if (const auto gesture = DimensionGesture::begin(primitive, handles[axis], world, {}))
            {
                if (const auto transformed = gesture->setExtent(extents[axis]))
                {
                    matrix = *transformed;
                    changed = true;
                }
            }
        }
    }
    return changed;
}

}

void EditorUi::drawVolumeViewportTools(AppDelegate& delegate)
{
    using workspaces::volume::HandleMode;
    struct Tool {
        const char* label;
        HandleMode mode;
    };
    constexpr Tool tools[] = {
        {"Translate", HandleMode::Translate},
        {"Rotate", HandleMode::Rotate},
        {"Dimensions", HandleMode::Dimensions}
    };
    const auto activeMode = delegate.volumeHandleMode();
    const bool available = delegate.volumeHandleModeAvailable();
    bool sameLine = false;
    for (const auto& tool : tools)
    {
        if (bg2e::ui::Button::button(tool.label, sameLine, !available || tool.mode == activeMode))
        {
            delegate.requestVolumeHandleMode(tool.mode);
        }
        sameLine = true;
    }
}

void EditorUi::editVolumePrimitive(bool duplicate)
{
    const auto delegate = _delegate.lock();
    if (!delegate || !delegate->volumePrimitiveEditAvailable())
    {
        return;
    }
    if (_volumeTransformEdit)
    {
        _volumeTransformEdit->cancel();
    }
    delegate->editVolumeDraft([duplicate](auto& draft)
    {
        if (!draft.activeOperand)
        {
            return false;
        }
        const auto id = *draft.activeOperand;
        if (duplicate)
        {
            const auto copy = draft.recipe.duplicate(id);
            if (copy)
            {
                draft.activeOperand = copy;
            }
            return copy.has_value();
        }

        const auto& operands = draft.recipe.operands();
        const auto active = std::ranges::find(operands, id, &bg2e::geobuild::Operand::id);
        const auto index = static_cast<std::size_t>(active - operands.begin());
        if (!draft.recipe.remove(id))
        {
            return false;
        }
        const auto& remaining = draft.recipe.operands();
        draft.activeOperand = remaining.empty() ? std::nullopt :
            std::optional{remaining[std::min(index, remaining.size() - 1)].id};
        return true;
    });
}

void EditorUi::drawVolumeTools()
{
    using namespace bg2e;
    using namespace bg2e::geobuild;
    const auto delegate = _delegate.lock();
    if (!delegate || !delegate->volumeDraft())
    {
        return;
    }
    if (!_volumeTransformEdit)
    {
        _volumeTransformEdit = std::make_unique<ui::EditSession>(
            [weak = _delegate](ui::EditPhase phase, uint64_t, const std::string&, const std::any& value)
            {
                if (const auto owner = weak.lock())
                {
                    if (const auto* edit = std::any_cast<TransformEdit>(&value))
                    {
                        return owner->editVolumeTransform(phase, edit->operand, edit->transform);
                    }
                }
                return false;
            });
    }
    auto& session = *_volumeTransformEdit;
    session.beginFrame();
    struct FinishFrame {
        ui::EditSession& session;
        ~FinishFrame()
        {
            session.endFrame();
        }
    } finish{session};

    using Builder = scene::GeometryBuilderComponent;
    const auto* outputDraft = delegate->volumeDraft();
    auto outputIndex = static_cast<uint32_t>(outputDraft->destination);
    if (ui::Value::comboBox("Output", {"Drawable", "Collider", "Drawable + Collider"}, outputIndex))
    {
        session.cancel();
        delegate->editVolumeDraft([outputIndex](auto& next)
        {
            next.destination = static_cast<Builder::Destination>(outputIndex);
            return true;
        });
        return;
    }
    if (outputDraft->destination != Builder::Destination::Drawable)
    {
        auto collision = static_cast<uint32_t>(outputDraft->collision);
        if (ui::Value::comboBox("Collision", {"Triangle mesh (static)", "Convex hull"}, collision))
        {
            session.cancel();
            delegate->editVolumeDraft([collision](auto& next)
            {
                next.collision = static_cast<Builder::Collision>(collision);
                return true;
            });
            return;
        }
    }
    const bool material = delegate->volumeMaterialTool();
    const bool groupsAvailable = delegate->volumeGroupsAvailable();
    if (ui::Button::button("Geometric Editing", false, !material || !groupsAvailable))
    {
        delegate->setVolumeMaterialTool(false);
    }
    if (ui::Button::button("Surface Materials", true, material || !groupsAvailable))
    {
        session.cancel();
        delegate->setVolumeMaterialTool(true);
    }
    ui::Text::separator();
    const auto status = delegate->volumePreviewStatus();
    if (!status.empty())
    {
        ui::Text::text(status);
    }
    const auto viewStatus = delegate->volumeViewStatus();
    if (!viewStatus.empty())
    {
        ui::Text::text(viewStatus);
    }
    if (delegate->volumeMaterialTool())
    {
        drawVolumeMaterials(*delegate);
        return;
    }

    ui::Text::text("Add:");
    for (const auto kind : {PrimitiveKind::Cube, PrimitiveKind::Cylinder, PrimitiveKind::Sphere})
    {
        if (ui::Button::button(kindName(kind), true))
        {
            session.cancel();
            delegate->editVolumeDraft([kind](auto& draft)
            {
                const auto id = draft.recipe.add({.label = kindName(kind), .kind = kind});
                if (id)
                {
                    draft.activeOperand = id;
                }
                return id.has_value();
            });
        }
    }

    ui::Text::separator();
    const auto* draft = delegate->volumeDraft();
    std::optional<PrimitiveId> selected;
    std::optional<PrimitiveId> hovered;
    std::optional<std::pair<PrimitiveId, std::size_t>> move;
    const auto viewportHovered = delegate->viewportHoveredVolumeOperand();
    if (ui::Layout::beginTable("Volume primitives", {"Primitive", "Operation", "Actions"}))
    {
        const auto& operands = draft->recipe.operands();
        for (std::size_t index = 0; index < operands.size(); ++index)
        {
            const auto& operand = operands[index];
            ui::Group::pushId(std::to_string(operand.id));
            const auto trackHover = [&]
            {
                if (ui::UserInterface::lastItemHovered())
                {
                    hovered = operand.id;
                }
            };
            ui::Layout::nextTableColumn();
            ui::Text::text(kindName(operand.primitive.kind));
            trackHover();

            ui::Layout::nextTableColumn();
            ui::Text::text(operationName(operand.operation));
            trackHover();

            ui::Layout::nextTableColumn();
            const auto label = operand.primitive.label.empty() ? kindName(operand.primitive.kind) : operand.primitive.label;
            if (ui::Button::button(label + "###Select", false, operand.id == draft->activeOperand))
            {
                selected = operand.id;
            }
            trackHover();
            if (ui::Button::button("Up", true, index == 0))
            {
                move = std::pair{operand.id, index - 1};
            }
            trackHover();
            if (ui::Button::button("Down", true, index + 1 == operands.size()))
            {
                move = std::pair{operand.id, index + 1};
            }
            trackHover();
            if (operand.id == viewportHovered)
            {
                ui::Text::text("←", true);
            }
            ui::Group::popId();
        }
        ui::Layout::endTable();
    }

    delegate->hoverVolumeOperand(hovered);
    if (move)
    {
        session.cancel();
        const auto [operandId, destination] = *move;
        delegate->editVolumeDraft([&](auto& next) { return next.recipe.move(operandId, destination); });
        draft = delegate->volumeDraft();
    }
    if (selected)
    {
        session.cancel();
        delegate->selectVolumeOperand(*selected);
        draft = delegate->volumeDraft();
    }

    if (!draft->activeOperand)
    {
        return;
    }
    const auto id = *draft->activeOperand;
    const auto& operands = draft->recipe.operands();
    const auto active = std::ranges::find(operands, id, &Operand::id);
    if (active == operands.end())
    {
        return;
    }
    const auto operation = active->operation;
    auto primitive = active->primitive;
    auto edit = [&](const std::function<bool(workspaces::volume::Draft&)>& action)
    {
        session.cancel();
        delegate->editVolumeDraft(action);
    };
    ui::Text::separator();
    const auto label = primitive.label.empty() ? kindName(primitive.kind) : primitive.label;
    ui::Text::text("Selected Primitive: " + label);
    if (ui::Button::button("Duplicate"))
    {
        editVolumePrimitive(true);
        return;
    }
    if (ui::Button::button("Remove", true))
    {
        editVolumePrimitive(false);
        return;
    }
    if (ui::Button::button("Center All", true, !groupsAvailable || !delegate->volumePrimitiveEditAvailable()))
    {
        session.cancel();
        delegate->centerVolume();
        return;
    }
    if (operation)
    {
        auto selection = static_cast<uint32_t>(*operation);
        if (ui::Value::comboBox("Operation", {"Union", "Subtract", "Intersect"}, selection))
        {
            edit([&](auto& next) { return next.recipe.setOperation(id, static_cast<BooleanOperation>(selection)); });
            return;
        }
    }

    auto dimension = static_cast<uint32_t>(delegate->volumeDimensionHandle());
    if (delegate->volumeHandleMode() == workspaces::volume::HandleMode::Dimensions &&
        ui::Value::comboBox("Moving face", {"−X", "+X", "−Y", "+Y", "−Z", "+Z"}, dimension))
    {
        session.cancel();
        delegate->selectVolumeDimensionHandle(static_cast<DimensionHandle>(dimension));
    }
    const auto key = "volume-transform:" + std::to_string(id);
    bool changed = false;
    const auto interaction = ui::EditInteraction::draw([&]
    {
        changed = transformControls(primitive, glm::dmat4(delegate->volumeWorldMatrix()),
            delegate->volumeDimensionHandle());
    });
    session.submit(key, TransformEdit{id, primitive.localTransform}, changed, interaction);
}

void EditorUi::drawVolumeMaterials(AppDelegate& delegate)
{
    using namespace bg2e;
    using namespace bg2e::geobuild;
    const auto selected = delegate.selectedVolumeSurfaceCount();
    if (!selected)
    {
        ui::Text::text("Select surfaces in the viewport to change their material.");
        return;
    }

    ui::Text::text(std::to_string(selected) + (selected == 1 ? " surface selected" : " surfaces selected"));
    ui::Text::text("Shift-click to add or remove surfaces.");

    const auto current = delegate.volumeSelectionMaterial();
    // Keep the choice and its label together. The mixed state is display-only.
    std::vector<std::string> labels{"Default material"};
    std::vector<std::optional<GroupId>> materials{std::nullopt};
    std::uint32_t choice = 0;
    for (const auto& group : delegate.volumeDraft()->groups.groups)
    {
        if (current && *current == group.id)
        {
            choice = static_cast<std::uint32_t>(labels.size());
        }
        labels.push_back(group.label.empty() ? "Material " + std::to_string(group.id) : group.label);
        materials.push_back(group.id);
    }
    if (!current)
    {
        choice = static_cast<std::uint32_t>(labels.size());
        labels.push_back("Mixed materials");
    }
    if (ui::Value::comboBox("Material for selected surfaces", labels, choice) && choice < materials.size())
    {
        delegate.applyVolumeMaterial(materials[choice]);
    }
    if (const auto applied = delegate.volumeSelectionMaterial())
    {
        const auto color = workspaces::volume::groupPreviewColor(*applied);
        ui::Image::icon(base::PlatformTools::assetPath() / "white_texture.png", 16.0f,
            {.tint = {color.r, color.g, color.b, color.a}, .tooltip = "Material preview color"});
    }

    ui::Value::text("New material name", _newVolumeMaterialName);
    const bool available = delegate.volumeMaterialNameAvailable(_newVolumeMaterialName);
    if (!available && _newVolumeMaterialName.find_first_not_of(" \t\r\n") != std::string::npos)
    {
        ui::Text::text("That material name is already in use.");
    }
    if (ui::Button::button("Create and apply material", false, !available) &&
        delegate.createAndApplyVolumeMaterial(_newVolumeMaterialName))
    {
        _newVolumeMaterialName.clear();
    }
}

}
