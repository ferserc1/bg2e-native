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
#include <bg2e/ui/Numeric.hpp>
#include <bg2e/ui/Text.hpp>
#include <bg2e/ui/UserInterface.hpp>
#include <bg2e/ui/Value.hpp>

#include <algorithm>
#include <any>
#include <array>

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
    constexpr std::array names{"X", "Y", "Z"};
    bool changed = false;
    for (int axis = 0; axis < 3; ++axis)
    {
        changed = ui::Numeric::drag(std::string("Position ") + names[axis], &matrix[3][axis], 0.02f) || changed;
    }

    const auto frame = rotationFrame(matrix);
    glm::dvec3 angles;
    glm::extractEulerAngleXYZ(glm::dmat4(frame), angles.x, angles.y, angles.z);
    angles = glm::degrees(angles);
    bool rotated = false;
    for (int axis = 0; axis < 3; ++axis)
    {
        rotated = ui::Numeric::drag(std::string("Rotation ") + names[axis], &angles[axis], 0.25f) || rotated;
    }
    if (rotated)
    {
        const auto radians = glm::radians(angles);
        const auto rotation = glm::dmat3(glm::eulerAngleXYZ(radians.x, radians.y, radians.z)) * glm::transpose(frame);
        for (int axis = 0; axis < 3; ++axis)
        {
            matrix[axis] = glm::vec4(glm::vec3(rotation * glm::dvec3(matrix[axis])), 0);
        }
        changed = true;
    }

    for (int axis = 0; axis < 3; ++axis)
    {
        const auto handle = static_cast<int>(selected) / 2 == axis ?
            selected : static_cast<DimensionHandle>(2 * axis + 1);
        const auto gesture = DimensionGesture::begin(primitive, handle, world, {});
        if (gesture)
        {
            auto extent = gesture->anchor().extent;
            if (ui::Numeric::drag(std::string("Dimension ") + names[axis], &extent, 0.02f))
            {
                if (const auto transformed = gesture->setExtent(extent))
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

    const bool material = delegate->volumeMaterialTool();
    const bool groupsAvailable = delegate->volumeGroupsAvailable();
    if (ui::Button::button("Geometric Editing", false, !material || !groupsAvailable))
    {
        delegate->setVolumeMaterialTool(false);
    }
    if (ui::Button::button("Surface Materials", false, material || !groupsAvailable))
    {
        session.cancel();
        delegate->setVolumeMaterialTool(true);
    }
    const auto status = delegate->volumePreviewStatus();
    if (!status.empty())
    {
        ui::Text::text(status);
    }
    if (delegate->volumeMaterialTool())
    {
        drawVolumeMaterials(*delegate);
        return;
    }

    auto mode = static_cast<uint32_t>(delegate->volumeHandleMode());
    if (ui::Value::comboBox("Viewport tool", {"Translate", "Rotate", "Dimensions"}, mode))
    {
        delegate->setVolumeHandleMode(static_cast<workspaces::volume::HandleMode>(mode));
    }

    auto& preferences = delegate->snappingPreferences();
    auto snapping = preferences.settings();
    uint32_t alignment = snapping.mode == math::LinearSnapMode::Absolute ? 1 : 0;
    const bool snapChanged = ui::Button::checkBox("Linear snapping", &snapping.enabled);
    const bool stepChanged = ui::Numeric::number("Linear step", &snapping.step);
    const bool alignmentChanged = ui::Value::comboBox("Grid alignment", {"Relative", "Absolute (world axes)"}, alignment);
    snapping.mode = alignment == 1 ? math::LinearSnapMode::Absolute : math::LinearSnapMode::Relative;
    if ((snapChanged || stepChanged || alignmentChanged) && preferences.setSettings(snapping))
    {
        delegate->selection()->setLinearSnapSettings(snapping);
    }

    for (const auto kind : {PrimitiveKind::Cube, PrimitiveKind::Cylinder, PrimitiveKind::Sphere})
    {
        if (ui::Button::button(std::string("Add ") + kindName(kind)))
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

    const auto* draft = delegate->volumeDraft();
    std::optional<PrimitiveId> selected;
    std::optional<PrimitiveId> hovered;
    const auto viewportHovered = delegate->viewportHoveredVolumeOperand();
    for (const auto& operand : draft->recipe.operands())
    {
        ui::Group::pushId(std::to_string(operand.id));
        const auto label = operand.primitive.label.empty() ? kindName(operand.primitive.kind) : operand.primitive.label;
        if (ui::Button::button(label + " · " + operationName(operand.operation), false, operand.id == draft->activeOperand))
        {
            selected = operand.id;
        }
        if (ui::UserInterface::lastItemHovered())
        {
            hovered = operand.id;
        }
        if (operand.id == viewportHovered)
        {
            ui::Text::text("←", true);
        }
        ui::Group::popId();
    }
    delegate->hoverVolumeOperand(hovered);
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
    const auto index = static_cast<std::size_t>(active - operands.begin());
    const auto count = operands.size();
    const auto operation = active->operation;
    auto primitive = active->primitive;
    auto edit = [&](const std::function<bool(workspaces::volume::Draft&)>& action)
    {
        session.cancel();
        delegate->editVolumeDraft(action);
    };
    if (ui::Button::button("Move Up", false, index == 0))
    {
        edit([&](auto& next) { return next.recipe.move(id, index - 1); });
        return;
    }
    if (ui::Button::button("Move Down", true, index + 1 == count))
    {
        edit([&](auto& next) { return next.recipe.move(id, index + 1); });
        return;
    }
    if (ui::Button::button("Duplicate"))
    {
        edit([&](auto& next)
        {
            const auto copy = next.recipe.duplicate(id);
            if (copy)
            {
                next.activeOperand = copy;
            }
            return copy.has_value();
        });
        return;
    }
    if (ui::Button::button("Remove", true))
    {
        edit([&](auto& next)
        {
            if (!next.recipe.remove(id))
            {
                return false;
            }
            const auto& remaining = next.recipe.operands();
            next.activeOperand = remaining.empty() ? std::nullopt :
                std::optional{remaining[std::min(index, remaining.size() - 1)].id};
            return true;
        });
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
