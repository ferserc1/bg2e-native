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
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/app/MainLoop.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/ShaderData.hpp>
#include <bg2e/geo/all.hpp>
#include <bg2e/gpu/Device.hpp>
#include <bg2e/json/JsonParser.hpp>
#include <bg2e/json/NodeReader.hpp>
#include <bg2e/reflection/Registration.hpp>
#include <bg2e/utils/MaterialSerializer.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <type_traits>

namespace bg2e::scene {
namespace {

using Type = PrimitiveType;
using Parameters = PrimitiveParameters;
constexpr std::string_view names[] = {"cube", "plane", "sphere", "cone", "cylinder", "torus"};

// The same field list controls persistence and geometry invalidation.
template<class Visitor>
void fields(const Parameters& p, Visitor visit)
{
    if (p.type == Type::Cube || p.type == Type::Plane)
    {
        visit("width", &Parameters::width);
        visit("depth", &Parameters::depth);
    }
    if (p.type == Type::Cube || p.type == Type::Cone || p.type == Type::Cylinder)
    {
        visit("height", &Parameters::height);
    }
    if (p.type == Type::Sphere || p.type == Type::Cone || p.type == Type::Cylinder)
    {
        visit("radius", &Parameters::radius);
    }
    if (p.type == Type::Cone || p.type == Type::Cylinder)
    {
        visit("slices", &Parameters::slices);
    }
    if (p.type == Type::Sphere)
    {
        visit("longitudes", &Parameters::longitudes);
        visit("latitudes", &Parameters::latitudes);
    }
    if (p.type == Type::Torus)
    {
        visit("majorRadius", &Parameters::majorRadius);
        visit("minorRadius", &Parameters::minorRadius);
        visit("majorSegments", &Parameters::majorSegments);
        visit("minorSegments", &Parameters::minorSegments);
    }
    visit("invertFaces", &Parameters::invertFaces);
}

Parameters active(const Parameters& p)
{
    Parameters result;
    result.type = p.type;
    fields(p, [&](const char*, auto member)
    {
        result.*member = p.*member;
    });
    return result;
}

std::shared_ptr<draw::Drawable::Mesh> generate(const Parameters& p)
{
    using Mesh = std::shared_ptr<draw::Drawable::Mesh>;
    switch (p.type)
    {
    case Type::Cube:
        return Mesh(geo::createCube(p.width, p.height, p.depth, p.invertFaces));
    case Type::Plane:
        return Mesh(geo::createPlane(p.width, p.depth, p.invertFaces));
    case Type::Sphere:
    {
        // The sphere generator leaves its bottom cap unchanged on inversion.
        auto sphere = Mesh(geo::createSphere(p.radius, p.longitudes, p.latitudes));
        if (p.invertFaces)
        {
            for (size_t i = 0; i + 2 < sphere->indices.size(); i += 3)
            {
                std::swap(sphere->indices[i], sphere->indices[i + 2]);
            }
        }
        return sphere;
    }
    case Type::Cone:
        return Mesh(geo::createCone(p.radius, p.height, p.slices, p.invertFaces));
    case Type::Cylinder:
        return Mesh(geo::createCylinder(p.radius, p.height, p.slices, p.invertFaces));
    case Type::Torus:
        return Mesh(geo::createTorus(p.majorRadius, p.minorRadius, p.majorSegments, p.minorSegments, p.invertFaces));
    }
    return {};
}

std::string_view role(Type type, uint32_t index)
{
    constexpr std::string_view cube[] = {"front", "back", "right", "left", "bottom", "top"};
    constexpr std::string_view cylinder[] = {"top", "bottom", "body"};
    if (type == Type::Cube && index < std::size(cube))
    {
        return cube[index];
    }
    if (type == Type::Cylinder && index < std::size(cylinder))
    {
        return cylinder[index];
    }
    if (type == Type::Cone)
    {
        return index == 0 ? "base" : "body";
    }
    return "surface";
}

std::shared_ptr<draw::Drawable> build(const Parameters& p, const draw::Drawable* previous = nullptr,
    Type oldType = Type::Cube, std::shared_ptr<draw::Drawable::Mesh> mesh = {})
{
    auto result = std::make_shared<draw::Drawable>();
    result->setMesh(mesh ? std::move(mesh) : generate(p));
    result->setName(std::string(names[static_cast<size_t>(p.type)]));
    if (previous)
    {
        result->setTransform(previous->transform());
        result->setRayTracingEnabled(previous->authoredRayTracingEnabled());
    }
    for (uint32_t i = 0; i < result->submeshesCount(); ++i)
    {
        result->setSubmeshName(std::string(role(p.type, i)), i);
        if (!previous)
        {
            continue;
        }
        uint32_t source = 0;
        for (uint32_t j = 0; j < previous->submeshesCount(); ++j)
        {
            if (role(oldType, j) == role(p.type, i))
            {
                source = j;
                result->setSubmeshName(previous->submeshName(j), i);
                result->setSubmeshGroupName(previous->submeshGroupName(j), i);
                result->setSubmeshTransform(previous->localSubmeshTransform(j), i);
                result->setSubmeshVisibility(previous->submeshVisibility(j), i);
                break;
            }
        }
        result->setMaterial(previous->material(source), i);
    }
    return result;
}

reflection::TypeRegistration<PrimitiveDrawableComponent> registration([](auto& type)
{
    type.displayName("Procedural Primitive");
});

}

BG2E_SCENE_REGISTER_COMPONENT(PrimitiveDrawableComponent);

PrimitiveDrawableComponent::PrimitiveDrawableComponent() : PrimitiveDrawableComponent(Parameters{})
{
}

PrimitiveDrawableComponent::PrimitiveDrawableComponent(Type type) : PrimitiveDrawableComponent(Parameters{type})
{
}

PrimitiveDrawableComponent::PrimitiveDrawableComponent(const Parameters& p)
{
    _invalid = !valid(p);
    _parameters = _invalid ? Parameters{} : p;
    _published = _parameters;
    _drawable = build(_parameters);
}

bool PrimitiveDrawableComponent::valid(const Parameters& p)
{
    const auto positive = [](float value)
    {
        return std::isfinite(value) && value > 0;
    };
    // Bound allocations from untrusted scene data before entering the generators.
    constexpr uint64_t maxCells = 1024 * 1024;
    return static_cast<size_t>(p.type) < std::size(names) &&
        positive(p.width) && positive(p.height) && positive(p.depth) && positive(p.radius) &&
        positive(p.minorRadius) && positive(p.majorRadius) && p.minorRadius <= p.majorRadius &&
        std::isfinite(p.majorRadius + p.minorRadius) &&
        p.slices >= 3 && p.slices <= maxCells / 4 &&
        p.longitudes >= 3 && p.latitudes >= 2 && uint64_t(p.longitudes) * p.latitudes <= maxCells &&
        p.majorSegments >= 3 && p.minorSegments >= 3 && uint64_t(p.majorSegments) * p.minorSegments <= maxCells;
}

bool PrimitiveDrawableComponent::setParameters(const Parameters& p)
{
    _invalid = !valid(p);
    if (_invalid)
    {
        return false;
    }
    if (!_drawable->engine() && active(p) != active(_published))
    {
        try
        {
            _drawable = build(p, _drawable.get(), _published.type);
            _published = p;
        }
        catch (...)
        {
            _failed = true;
            return false;
        }
    }
    _parameters = p;
    _dirty = !resourcesLoaded() || active(_published) != active(p);
    _failed = false;
    return true;
}

base::MaterialAttributes& PrimitiveDrawableComponent::material(uint32_t index)
{
    return _drawable->material(index);
}

bool PrimitiveDrawableComponent::resourcesDirty() const
{
    return _dirty;
}

bool PrimitiveDrawableComponent::prepareResources(draw::Engine& engine) noexcept
{
    return prepare(engine, nullptr);
}

bool PrimitiveDrawableComponent::prepare(draw::Engine& engine, SceneLoadProgress* progress) noexcept
{
    if (!resourcesDirty())
    {
        return false;
    }
    _failed = true;
    try
    {
        if (_drawable->engine() && _drawable->engine() != &engine)
        {
            return false;
        }
        if (resourcesLoaded() && _published.type == _parameters.type)
        {
            auto mesh = generate(_parameters);
            auto prepared = _drawable->prepareGeometry(*mesh);
            engine.device()->waitIdleForResourceUpdate();
            if (!_drawable->exchangeGeometry(prepared))
            {
                return false;
            }
            using std::swap;
            swap(*_drawable->mesh(), *mesh);
        }
        else
        {
            auto candidate = build(_parameters, _drawable.get(), _published.type,
                active(_parameters) == active(_published) ? _drawable->mesh() : nullptr);
            candidate->load(&engine, [progress]
            {
                if (progress)
                {
                    progress->total = std::max(progress->total, progress->loaded + 1);
                    if (progress->callback)
                    {
                        progress->callback("texture", progress->loaded, progress->total);
                    }
                    ++progress->loaded;
                }
            });
            engine.device()->waitIdleForResourceUpdate();
            for (uint32_t i = 0; i < candidate->submeshesCount(); ++i)
            {
                (void)draw::packMaterial(*candidate->drawMaterial(i));
            }
            _drawable.swap(candidate);
        }
        _published = _parameters;
        _dirty = false;
        _failed = false;
        return true;
    }
    catch (...)
    {
        std::fprintf(stderr, "Primitive preparation failed. Previous geometry retained.\n");
        return false;
    }
}

bool PrimitiveDrawableComponent::prepareResources(Node* root, draw::Engine& engine) noexcept
try
{
    if (!root)
    {
        return false;
    }
    auto* primitive = root->getComponent<PrimitiveDrawableComponent>();
    bool changed = primitive && !primitive->_failed && primitive->prepareResources(engine);
    for (const auto& child : root->children())
    {
        changed = prepareResources(child.get(), engine) || changed;
    }
    return changed;
}
catch (...)
{
    std::fprintf(stderr, "Primitive preparation deferred during scene traversal.\n");
    return false;
}

void PrimitiveDrawableComponent::update(float)
{
    if (_dirty && !_failed)
    {
        if (auto* loop = app::MainLoop::current(); loop && loop->windowSize().x != 0)
        {
            try
            {
                loop->requestSceneFrame();
            }
            catch (...)
            {
                // A custom loop may own the next preparation outside an active run.
            }
        }
    }
}

void PrimitiveDrawableComponent::loadResources(draw::Engine& engine, SceneLoadProgress* progress)
{
    prepare(engine, progress);
}

void PrimitiveDrawableComponent::releaseResources()
{
    _drawable->cleanup();
    _dirty = true;
    _failed = false;
}

std::shared_ptr<Component> PrimitiveDrawableComponent::clone() const
{
    auto copy = std::make_shared<PrimitiveDrawableComponent>();
    copy->_drawable = _drawable->clone();
    copy->_published = _published;
    copy->_dirty = _dirty;
    copy->_parameters = _parameters;
    copy->_invalid = _invalid;
    copy->setPriority(priority());
    copy->setIgnoreSerialization(ignoreSerialization());
    return copy;
}

std::optional<ComponentIssue> PrimitiveDrawableComponent::checkCompatibility(const Component& other) const
{
    const auto* renderable = dynamic_cast<const DrawableRenderComponent*>(&other);
    if (&other != this && ((renderable && renderable->isSceneGeometry()) ||
        dynamic_cast<const GeometryBuilderComponent*>(&other)))
    {
        return ComponentIssue{"primitive.drawable.conflict", ComponentIssueSeverity::Error,
            "A procedural primitive requires exclusive scene geometry.", "Use a separate node.", {}};
    }
    return std::nullopt;
}

void PrimitiveDrawableComponent::collectDependencyIssues(const ComponentValidationContext&,
    std::vector<ComponentIssue>& issues) const
{
    if (_invalid)
    {
        issues.push_back({"primitive.parameters.invalid", ComponentIssueSeverity::Warning,
            "Invalid primitive parameters. Last valid shape retained.", "Check dimensions and segment counts.", {}});
    }
    if (_failed)
    {
        issues.push_back({"primitive.geometry.update-failed", resourcesLoaded() ?
            ComponentIssueSeverity::Warning : ComponentIssueSeverity::Error,
            "Cannot prepare primitive geometry.", "Check resources and retry the edit.", {}});
    }
}

std::shared_ptr<json::JsonNode> PrimitiveDrawableComponent::serializeReferences(const std::filesystem::path& basePath)
try
{
    using namespace json;
    auto result = Component::serialize(basePath);
    auto& object = result->objectValue();
    object["primitive"] = JSON(std::string(names[static_cast<size_t>(_parameters.type)]));
    fields(_parameters, [&](const char* key, auto member)
    {
        object[key] = JSON(_parameters.*member);
    });
    // A type edit may still be waiting for the next stopped frame.
    auto source = _published.type == _parameters.type ? _drawable :
        build(_parameters, _drawable.get(), _published.type);
    object["rayTracingEnabled"] = JSON(source->authoredRayTracingEnabled());
    object["transform"] = JSON(source->transform());
    const auto directory = std::filesystem::absolute(basePath.empty() ? "." : basePath).lexically_normal();
    JsonList parts;
    for (uint32_t i = 0; i < source->submeshesCount(); ++i)
    {
        auto attributes = source->material(i);
        utils::MaterialSerializer serializer;
        std::vector<std::shared_ptr<base::Texture>> textures;
        auto record = JsonParser(serializer.serializeMaterial(attributes, textures, false)).parse();
        if (!record)
        {
            return nullptr;
        }
        for (auto& [key, value] : record->objectValue())
        {
            if (key == "albedoTexture" || key == "metalnessTexture" || key == "roughnessTexture" ||
                key == "normalTexture" || key == "ambientOcclussion" || key == "lightEmissionTexture")
            {
                if (!value || !value->isString() || value->stringValue().empty())
                {
                    std::fprintf(stderr, "Use a complete scene save for primitive textures.\n");
                    return nullptr;
                }
                const auto path = std::filesystem::absolute(value->stringValue()).lexically_normal();
                const auto relative = path.lexically_relative(directory);
                value = JSON((relative.empty() ? path : relative).generic_string());
            }
        }
        parts.push_back(JSON(JsonObject{{"name", JSON(source->submeshName(i))},
            {"group", JSON(source->submeshGroupName(i))}, {"visible", JSON(source->submeshVisibility(i))},
            {"transform", JSON(source->localSubmeshTransform(i))}, {"material", record}}));
    }
    object["submeshes"] = JSON(std::move(parts));
    return result;
}
catch (...)
{
    std::fprintf(stderr, "Cannot serialize procedural primitive.\n");
    return nullptr;
}

std::shared_ptr<json::JsonNode> PrimitiveDrawableComponent::serialize(const std::filesystem::path& basePath)
{
    return serializeReferences(basePath);
}

void PrimitiveDrawableComponent::deserialize(std::shared_ptr<json::JsonNode> data,
    const std::filesystem::path& basePath)
try
{
    _invalid = true;
    json::ObjectReader reader(data);
    auto name = reader.getString("primitive").value_or("");
    auto found = std::find(std::begin(names), std::end(names), name);
    if (found == std::end(names) || _drawable->engine() ||
        (reader.getNode("invertFaces") && !reader.isBool("invertFaces")))
    {
        std::fprintf(stderr, "Expected a known primitive type on an unloaded component.\n");
        return;
    }
    Parameters p{static_cast<Type>(found - std::begin(names))};
    fields(p, [&](const char* key, auto member)
    {
        if (!reader.getNode(key))
        {
            return;
        }
        using Value = std::remove_reference_t<decltype(p.*member)>;
        if constexpr (std::is_same_v<Value, float>)
        {
            p.*member = reader.getNumber(key).value_or(0);
        }
        else if constexpr (std::is_same_v<Value, uint32_t>)
        {
            p.*member = reader.getInteger<uint32_t>(key).value_or(0);
        }
        else
        {
            p.*member = reader.getBool(key).value_or(false);
        }
    });
    if (!valid(p))
    {
        std::fprintf(stderr, "Invalid primitive dimensions or subdivisions. Previous geometry retained.\n");
        return;
    }
    auto candidate = build(p);
    candidate->setRayTracingEnabled(reader.getBool("rayTracingEnabled").value_or(candidate->authoredRayTracingEnabled()));
    candidate->setTransform(reader.getGlmMat4("transform").value_or(glm::mat4(1)));
    if (auto parts = reader.getArray("submeshes"))
    {
        for (uint32_t i = 0; i < candidate->submeshesCount(); ++i)
        {
            auto part = parts->getObject(i);
            if (!part)
            {
                continue;
            }
            candidate->setSubmeshName(part->getString("name").value_or(candidate->submeshName(i)), i);
            candidate->setSubmeshGroupName(part->getString("group").value_or(""), i);
            candidate->setSubmeshVisibility(part->getBool("visible").value_or(true), i);
            candidate->setSubmeshTransform(part->getGlmMat4("transform").value_or(glm::mat4(1)), i);
            if (auto record = part->getObject("material"))
            {
                utils::MaterialSerializer serializer;
                if (!serializer.deserializeMaterial(record->node()->serialize(), basePath, candidate->material(i)))
                {
                    std::fprintf(stderr, "Cannot restore primitive material %u.\n", i);
                    return;
                }
            }
        }
    }
    deserializeCommon(data);
    _parameters = _published = p;
    _drawable = std::move(candidate);
    _dirty = true;
    _invalid = _failed = false;
}
catch (...)
{
    std::fprintf(stderr, "Cannot restore procedural primitive. Previous geometry retained.\n");
}

}
