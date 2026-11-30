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

#include <bg2e/json/JsonParser.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/Node.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace bg2e::json;
using namespace bg2e::scene;

void require(bool condition)
{
    if (!condition)
    {
        throw std::runtime_error("Geometry builder serialization contract failed");
    }
}

std::shared_ptr<JsonNode> reparse(const std::shared_ptr<JsonNode>& data)
{
    JsonParser parser(data->serialize());
    return parser.parse();
}

auto read(const std::shared_ptr<JsonNode>& data)
{
    auto component = std::make_unique<GeometryBuilderComponent>();
    component->deserialize(reparse(data), {});
    return component;
}

void checkWall()
{
    Recipe recipe;
    Primitive wall{.label = "Wall"};
    wall.localTransform[0][0] = 6.0f;
    wall.localTransform[1][1] = 3.0f;
    wall.localTransform[2][2] = 0.3f;
    const auto wallId = recipe.add(wall).value();
    const auto deleted = recipe.add({}).value();
    require(recipe.remove(deleted));
    Primitive cutter{.label = "Opening"};
    cutter.localTransform[1][1] = 4.0f;
    const auto cutId = recipe.add(cutter, BooleanOperation::Subtract).value();
    auto evaluateRegions = [](const Recipe& definition)
    {
        return extractLogicalRegions(std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(definition)));
    };
    const auto revision = evaluateRegions(recipe);
    std::vector<RegionId> fronts;
    for (RegionId id = 0; id < revision->regions.size(); ++id)
    {
        const auto source = revision->regions[id].source;
        if (source.operandId == wallId && source.patch == SourcePatch::PositiveZ)
        {
            fronts.push_back(id);
        }
    }
    require(fronts.size() == 2);
    SurfaceGroups groups(revision);
    const auto first = groups.createGroup("Concrete").value();
    const auto erased = groups.createGroup("Temporary").value();
    require(groups.removeGroup(erased));
    const auto second = groups.createGroup("Stone").value();
    require(groups.assign(*revision, std::span(fronts).first(1), first));
    require(groups.assign(*revision, std::span(fronts).last(1), second));

    GeometryBuilderComponent original(recipe, groups.save(recipe));
    const auto data = original.serializeReferences({});
    const auto copy = read(data);
    require(copy->recipeDiagnostic().empty());
    require(copy->serializeReferences({})->serialize() == data->serialize());
    require(copy->recipe().find(wallId)->primitive.localTransform == wall.localTransform);
    require(copy->recipe().find(cutId)->operation == BooleanOperation::Subtract);
    require(!copy->recipe().find(deleted));
    auto edited = copy->recipe();
    require(edited.add({}) == cutId + 1);
    const auto reopenedRevision = evaluateRegions(copy->recipe());
    auto reopened = SurfaceGroups::restore(reopenedRevision, copy->recipe(), copy->surfaceGroups());
    for (const auto group : {first, second})
    {
        const auto position = std::ranges::find(reopened.assignments(), std::optional{group});
        require(position != reopened.assignments().end());
        const auto current = static_cast<RegionId>(position - reopened.assignments().begin());
        const auto previous = group == first ? fronts.front() : fronts.back();
        require(reopenedRevision->regions[current].boundsMin == revision->regions[previous].boundsMin);
    }
    require(reopened.createGroup("New") == second + 1);
}

void checkLargeValues()
{
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    Primitive sphere{.label = "Sphere", .kind = PrimitiveKind::Sphere, .tessellation = {48, 24}};
    const auto recipe = Recipe::restore({{max, sphere, std::nullopt}}, max).value();
    SavedSurfaceGroups groups;
    groups.lastGroupId = max;
    groups.groups.push_back({max, "Large ID"});
    const auto preciseCoordinate = std::nextafter(0.5, 1.0);
    const SignatureTriangle triangle{{{0, 0, 0}, {0, preciseCoordinate, 0}, {1, 0, 0}}};
    groups.assignments.push_back({{{max, SourcePatch::SphereExterior}, {}, {triangle}}, max});
    GeometryBuilderComponent original(recipe, groups);
    const auto copy = read(original.serialize({}));
    require(copy->recipeDiagnostic().empty());
    require(copy->recipe().lastIssuedId() == max);
    require(copy->recipe().operands()[0].id == max);
    require(copy->recipe().operands()[0].primitive.tessellation.radialSegments == 48);
    require(copy->recipe().operands()[0].primitive.tessellation.latitudeSegments == 24);
    require(copy->surfaceGroups().lastGroupId == max);
    require(copy->surfaceGroups().assignments[0].region.triangles[0] == triangle);
    auto exhausted = copy->recipe();
    require(!exhausted.add({}));
}

void checkDiagnostics()
{
    GeometryBuilderComponent empty;
    auto data = empty.serialize({});
    const auto copy = read(data);
    require(copy->recipe().operands().empty() && copy->recipeDiagnostic().empty());
    require(copy->serialize({})->serialize() == data->serialize());

    data->objectValue()["schemaVersion"] = JSON(99);
    data->objectValue()["futurePayload"] = JSON("preserved");
    auto owner = JSON(JsonObject{{"type", JSON("Drawable")}, {"path", JSON("baked.bg2")}});
    Node sceneNode;
    sceneNode.deserialize(reparse(JSON(JsonObject{{"components", JSON(JsonList{owner, data})}})), {});
    auto* builder = sceneNode.getComponent<GeometryBuilderComponent>();
    require(builder && !builder->recipeDiagnostic().empty());
    require(builder->outputOwner() && builder->outputOwner()->resourcePath().filename() == "baked.bg2");
    const auto issues = validateNodeComponents(sceneNode);
    require(!issues.empty());
    const ObjectReader preserved(builder->serialize({}));
    require(preserved.getInteger<int>("schemaVersion") == 99);
    require(preserved.getString("futurePayload") == "preserved");

    auto malformed = empty.serialize({});
    malformed->objectValue()["assignments"] = JSON(JsonList{JSON(JsonObject{
        {"groupId", JSON("1")}, {"primitiveId", JSON("1")}, {"patch", JSON("positiveX")}
    })});
    const auto invalid = read(malformed);
    require(!invalid->recipeDiagnostic().empty());
    require(invalid->recipe().operands().empty() && invalid->surfaceGroups().assignments.empty());

    Recipe recipe;
    require(recipe.add({}).has_value());
    GeometryBuilderComponent populated(recipe, {});
    auto duplicate = populated.serialize({});
    auto& primitiveList = duplicate->objectValue().at("primitives")->listValue();
    primitiveList.push_back(primitiveList.front());
    require(!read(duplicate)->recipeDiagnostic().empty());
}

}

int main()
{
    checkWall();
    checkLargeValues();
    checkDiagnostics();
}
