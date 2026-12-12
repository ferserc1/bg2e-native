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

#include <bg2e/scene/GeometryBuilderComponent.hpp>

#include <bg2e/json/NodeReader.hpp>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace bg2e::scene {

namespace {

using namespace geobuild;
using namespace json;

constexpr std::uint32_t schemaVersion = 1;
constexpr std::string_view exhaustedCounter = "18446744073709551616";

using Destination = GeometryBuilderComponent::Destination;
using Collision = GeometryBuilderComponent::Collision;
constexpr std::pair<Destination, std::string_view> destinations[]{
    {Destination::Drawable, "drawable"}, {Destination::Collider, "collider"}, {Destination::Both, "both"}
};
constexpr std::pair<Collision, std::string_view> collisions[]{
    {Collision::TriangleMesh, "triangleMesh"}, {Collision::ConvexHull, "convexHull"}
};
constexpr std::pair<PrimitiveKind, std::string_view> kinds[]{
    {PrimitiveKind::Cube, "cube"}, {PrimitiveKind::Cylinder, "cylinder"}, {PrimitiveKind::Sphere, "sphere"}
};
constexpr std::pair<BooleanOperation, std::string_view> operations[]{
    {BooleanOperation::Union, "union"}, {BooleanOperation::Subtract, "subtract"},
    {BooleanOperation::Intersect, "intersect"}
};
constexpr std::pair<SourcePatch, std::string_view> patches[]{
    {SourcePatch::NegativeX, "negativeX"}, {SourcePatch::PositiveX, "positiveX"},
    {SourcePatch::NegativeY, "negativeY"}, {SourcePatch::PositiveY, "positiveY"},
    {SourcePatch::NegativeZ, "negativeZ"}, {SourcePatch::PositiveZ, "positiveZ"},
    {SourcePatch::CylinderBottom, "cylinderBottom"}, {SourcePatch::CylinderTop, "cylinderTop"},
    {SourcePatch::CylinderSide, "cylinderSide"}, {SourcePatch::SphereExterior, "sphereExterior"}
};

[[noreturn]] void invalid(std::string_view field)
{
    throw std::invalid_argument("Invalid geometry builder field: " + std::string(field));
}

template <typename T>
T required(std::optional<T> value, std::string_view field)
{
    if (!value)
    {
        invalid(field);
    }
    return std::move(*value);
}

template <typename Enum, std::size_t Size>
std::string enumName(Enum value, const std::pair<Enum, std::string_view> (&names)[Size])
{
    for (const auto& [candidate, name] : names)
    {
        if (candidate == value)
        {
            return std::string(name);
        }
    }
    invalid("enum");
}

template <typename Enum, std::size_t Size>
Enum readEnum(std::string_view value, const std::pair<Enum, std::string_view> (&names)[Size],
    std::string_view field)
{
    for (const auto& [candidate, name] : names)
    {
        if (name == value)
        {
            return candidate;
        }
    }
    invalid(field);
}

template <typename Integer>
Integer readUnsigned(std::string_view text, std::string_view field, int base = 10)
{
    if (text.empty())
    {
        invalid(field);
    }
    Integer value{};
    const auto end = text.data() + text.size();
    const auto [last, error] = std::from_chars(text.data(), end, value, base);
    if (last != end || error != std::errc{})
    {
        invalid(field);
    }
    return value;
}

template <typename Integer = std::uint64_t>
Integer readUnsigned(const ObjectReader& reader, const char* field)
{
    return readUnsigned<Integer>(required(reader.getString(field), field), field);
}

std::string nextId(std::uint64_t last)
{
    return last == std::numeric_limits<std::uint64_t>::max() ? std::string(exhaustedCounter) :
        std::to_string(last + 1);
}

std::uint64_t readLastIssuedId(const ObjectReader& reader, const char* field)
{
    const auto text = required(reader.getString(field), field);
    if (text == exhaustedCounter)
    {
        return std::numeric_limits<std::uint64_t>::max();
    }
    const auto next = readUnsigned<std::uint64_t>(text, field);
    if (next == 0)
    {
        invalid(field);
    }
    return next - 1;
}

std::shared_ptr<JsonNode> writePrimitive(const Operand& operand)
{
    const auto& primitive = operand.primitive;
    JsonObject tessellation;
    if (primitive.kind != PrimitiveKind::Cube)
    {
        tessellation["radialSegments"] = JSON(std::to_string(primitive.tessellation.radialSegments));
    }
    if (primitive.kind == PrimitiveKind::Sphere)
    {
        tessellation["latitudeSegments"] = JSON(std::to_string(primitive.tessellation.latitudeSegments));
    }
    return JSON(JsonObject{
        {"id", JSON(std::to_string(operand.id))}, {"name", JSON(primitive.label)},
        {"kind", JSON(enumName(primitive.kind, kinds))},
        {"operation", JSON(operand.operation ? enumName(*operand.operation, operations) : "seed")},
        {"transform", JSON(primitive.localTransform)}, {"tessellation", JSON(std::move(tessellation))}
    });
}

Operand readPrimitive(const ObjectReader& reader)
{
    Operand operand{};
    operand.id = readUnsigned(reader, "id");
    auto& primitive = operand.primitive;
    primitive.label = required(reader.getString("name"), "name");
    primitive.kind = readEnum(required(reader.getString("kind"), "kind"), kinds, "kind");
    const auto operation = required(reader.getString("operation"), "operation");
    if (operation != "seed")
    {
        operand.operation = readEnum(operation, operations, "operation");
    }
    primitive.localTransform = required(reader.getGlmMat4("transform"), "transform");
    const auto tessellation = required(reader.getObject("tessellation"), "tessellation");
    const std::size_t fields = primitive.kind == PrimitiveKind::Cube ? 0 :
        primitive.kind == PrimitiveKind::Cylinder ? 1 : 2;
    if (tessellation.size() != fields)
    {
        invalid("tessellation");
    }
    if (primitive.kind != PrimitiveKind::Cube)
    {
        primitive.tessellation.radialSegments = readUnsigned<std::uint32_t>(tessellation, "radialSegments");
    }
    if (primitive.kind == PrimitiveKind::Sphere)
    {
        primitive.tessellation.latitudeSegments = readUnsigned<std::uint32_t>(tessellation, "latitudeSegments");
    }
    return operand;
}

template <std::size_t Corners>
JsonList writeCoordinates(const std::vector<std::array<SignaturePoint, Corners>>& elements)
{
    JsonList list;
    list.reserve(elements.size());
    for (const auto& element : elements)
    {
        JsonList vertices;
        for (const auto& point : element)
        {
            JsonList coordinates;
            for (const auto value : point)
            {
                if (!std::isfinite(value))
                {
                    invalid("signature coordinate");
                }
                // JsonNode stores numbers as float. Preserve every double bit
                // using a fixed-width hex string in signature encoding v1.
                coordinates.push_back(JSON(std::format("{:016x}", std::bit_cast<std::uint64_t>(
                    value == 0.0 ? 0.0 : value))));
            }
            vertices.push_back(JSON(std::move(coordinates)));
        }
        list.push_back(JSON(std::move(vertices)));
    }
    return list;
}

template <std::size_t Corners>
std::vector<std::array<SignaturePoint, Corners>> readCoordinates(const ArrayReader& list, const char* field)
{
    std::vector<std::array<SignaturePoint, Corners>> result;
    result.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto vertices = required(list.getArray(i), field);
        if (vertices.size() != Corners)
        {
            invalid(field);
        }
        auto& element = result.emplace_back();
        for (std::size_t vertex = 0; vertex < Corners; ++vertex)
        {
            const auto coordinates = required(vertices.getArray(vertex), field);
            if (coordinates.size() != element[vertex].size())
            {
                invalid(field);
            }
            for (std::size_t axis = 0; axis < element[vertex].size(); ++axis)
            {
                const auto text = required(coordinates.getString(axis), field);
                if (text.size() != 16)
                {
                    invalid(field);
                }
                const auto value = std::bit_cast<double>(readUnsigned<std::uint64_t>(text, field, 16));
                if (!std::isfinite(value))
                {
                    invalid(field);
                }
                element[vertex][axis] = value == 0.0 ? 0.0 : value;
            }
        }
        if (!std::ranges::is_sorted(element))
        {
            invalid(field);
        }
    }
    if (!std::ranges::is_sorted(result))
    {
        invalid(field);
    }
    return result;
}

bool matchesKind(SourcePatch patch, PrimitiveKind kind)
{
    switch (kind)
    {
    case PrimitiveKind::Cube:
        return patch >= SourcePatch::NegativeX && patch <= SourcePatch::PositiveZ;
    case PrimitiveKind::Cylinder:
        return patch >= SourcePatch::CylinderBottom && patch <= SourcePatch::CylinderSide;
    case PrimitiveKind::Sphere:
        return patch == SourcePatch::SphereExterior;
    }
    return false;
}

SavedSurfaceGroups readGroups(const ObjectReader& reader, const Recipe& recipe)
{
    SavedSurfaceGroups result;
    result.lastGroupId = readLastIssuedId(reader, "nextGroupId");
    std::unordered_set<GroupId> groupIds;
    const auto groups = required(reader.getArray("groups"), "groups");
    GroupId previous = 0;
    for (std::size_t i = 0; i < groups.size(); ++i)
    {
        const auto group = required(groups.getObject(i), "groups");
        const auto id = readUnsigned(group, "id");
        if (id <= previous || id > result.lastGroupId)
        {
            invalid("group ID or creation order");
        }
        previous = id;
        groupIds.insert(id);
        result.groups.push_back({id, required(group.getString("name"), "name")});
    }

    std::unordered_map<PrimitiveId, PrimitiveKind> kindsById;
    for (const auto& operand : recipe.operands())
    {
        kindsById.emplace(operand.id, operand.primitive.kind);
    }
    const auto assignments = required(reader.getArray("assignments"), "assignments");
    for (std::size_t i = 0; i < assignments.size(); ++i)
    {
        const auto entry = required(assignments.getObject(i), "assignments");
        const auto group = readUnsigned(entry, "groupId");
        const auto operand = readUnsigned(entry, "primitiveId");
        const auto patch = readEnum(required(entry.getString("patch"), "patch"), patches, "patch");
        const auto kind = kindsById.find(operand);
        if (!groupIds.contains(group) || kind == kindsById.end() || !matchesKind(patch, kind->second))
        {
            invalid("assignment provenance or group");
        }
        const auto signature = required(entry.getObject("signature"), "signature");
        if (signature.getInteger<std::uint32_t>("version") != SavedSurfaceGroups::currentSignatureVersion)
        {
            invalid("signature version");
        }
        auto edges = readCoordinates<2>(required(signature.getArray("boundary"), "boundary"), "boundary");
        auto triangles = readCoordinates<3>(required(signature.getArray("triangles"), "triangles"), "triangles");
        if (edges.empty() && triangles.empty())
        {
            invalid("empty region signature");
        }
        result.assignments.push_back({{{operand, patch}, std::move(edges), std::move(triangles)}, group});
    }
    return result;
}

// Retain unknown/malformed recipe data for lossless re-save without sharing
// mutable JSON with the caller or a serialized result.
std::shared_ptr<JsonNode> copyJson(const JsonNode& node)
{
    if (node.isObject())
    {
        JsonObject copy;
        for (const auto& [key, value] : node.objectValue())
        {
            copy.emplace(key, value ? copyJson(*value) : std::make_shared<JsonNode>());
        }
        return JSON(std::move(copy));
    }
    if (node.isList())
    {
        JsonList copy;
        copy.reserve(node.listValue().size());
        for (const auto& value : node.listValue())
        {
            copy.push_back(value ? copyJson(*value) : std::make_shared<JsonNode>());
        }
        return JSON(std::move(copy));
    }
    return std::make_shared<JsonNode>(node);
}

}

void GeometryBuilderComponent::deserialize(std::shared_ptr<JsonNode> data, const std::filesystem::path&)
{
    const ObjectReader reader(data);
    if (ownerNode() || !reader.isValid() || reader.getString("type") != staticTypeName())
    {
        throw std::invalid_argument("Expected a detached GeometryBuilderComponent representation");
    }

    Destination destination = Destination::Drawable;
    Collision collision = Collision::TriangleMesh;
    bool ownsDrawable = true;
    bool ownsCollider = false;
    Recipe recipe;
    SavedSurfaceGroups groups;
    std::string diagnostic;
    std::shared_ptr<const JsonNode> unusableRepresentation;
    const auto& object = data->objectValue();
    const bool legacyEmpty = std::ranges::all_of(object, [](const auto& entry)
    {
        return entry.first == "type" || entry.first == "priority";
    });
    if (!legacyEmpty)
    {
        try
        {
            if (reader.getInteger<std::uint32_t>("schemaVersion") != schemaVersion)
            {
                throw std::invalid_argument("Unsupported geometry builder schema version");
            }
            if (object.contains("destination"))
            {
                destination = readEnum(required(reader.getString("destination"), "destination"), destinations, "destination");
                collision = readEnum(required(reader.getString("collision"), "collision"), collisions, "collision");
                const bool empty = object.contains("emptyOutput") && required(reader.getBool("emptyOutput"), "emptyOutput");
                ownsDrawable = !empty && destination != Destination::Collider;
                ownsCollider = !empty && destination != Destination::Drawable;
            }
            const auto primitives = required(reader.getArray("primitives"), "primitives");
            std::vector<Operand> operands;
            operands.reserve(primitives.size());
            for (std::size_t i = 0; i < primitives.size(); ++i)
            {
                operands.push_back(readPrimitive(required(primitives.getObject(i), "primitives")));
            }
            auto parsed = required(Recipe::restore(std::move(operands),
                readLastIssuedId(reader, "nextPrimitiveId")), "primitive IDs, operations or transform");
            groups = readGroups(reader, parsed);
            recipe = std::move(parsed);
        }
        catch (const std::invalid_argument& error)
        {
            diagnostic = error.what();
            unusableRepresentation = copyJson(*data);
        }
    }

    deserializeCommon(data);
    _destination = destination;
    _collision = collision;
    _ownsDrawable = ownsDrawable;
    _ownsCollider = ownsCollider;
    _recipe = std::move(recipe);
    _groups = std::move(groups);
    _recipeDiagnostic = std::move(diagnostic);
    _unusableRepresentation = std::move(unusableRepresentation);
}

std::shared_ptr<JsonNode> GeometryBuilderComponent::serializeReferences(const std::filesystem::path& basePath)
{
    return serialize(basePath);
}

std::shared_ptr<JsonNode> GeometryBuilderComponent::serialize(const std::filesystem::path& basePath)
{
    auto result = Component::serialize(basePath);
    if (_unusableRepresentation)
    {
        auto preserved = copyJson(*_unusableRepresentation);
        preserved->objectValue()["priority"] = result->objectValue().at("priority");
        return preserved;
    }
    if (_groups.signatureVersion != SavedSurfaceGroups::currentSignatureVersion)
    {
        invalid("signature version");
    }

    JsonList primitives;
    for (const auto& operand : _recipe.operands())
    {
        primitives.push_back(writePrimitive(operand));
    }
    JsonList groups;
    for (const auto& group : _groups.groups)
    {
        groups.push_back(JSON(JsonObject{{"id", JSON(std::to_string(group.id))}, {"name", JSON(group.label)}}));
    }
    JsonList assignments;
    for (const auto& entry : _groups.assignments)
    {
        const auto& region = entry.region;
        assignments.push_back(JSON(JsonObject{
            {"groupId", JSON(std::to_string(entry.group))}, {"primitiveId", JSON(std::to_string(region.source.operandId))},
            {"patch", JSON(enumName(region.source.patch, patches))},
            {"signature", JSON(JsonObject{
                {"version", JSON(_groups.signatureVersion)},
                {"boundary", JSON(writeCoordinates(region.boundary))},
                {"triangles", JSON(writeCoordinates(region.triangles))}
            })}
        }));
    }

    auto& object = result->objectValue();
    object["schemaVersion"] = JSON(schemaVersion);
    object["destination"] = JSON(enumName(_destination, destinations));
    object["collision"] = JSON(enumName(_collision, collisions));
    if (!_ownsDrawable && !_ownsCollider)
    {
        object["emptyOutput"] = JSON(true);
    }
    object["primitives"] = JSON(std::move(primitives));
    object["groups"] = JSON(std::move(groups));
    object["assignments"] = JSON(std::move(assignments));
    object["nextPrimitiveId"] = JSON(nextId(_recipe.lastIssuedId()));
    object["nextGroupId"] = JSON(nextId(_groups.lastGroupId));
    return result;
}

}
