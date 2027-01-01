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

#include <bg2e/scene/all.hpp>
#include <stdexcept>
#include <iostream>

namespace {
using namespace bg2e;
using namespace bg2e::scene;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

ComponentIssue issue(const Node& node, const std::string& code)
{
    for (const auto& entry : validateNodeComponents(node))
    {
        if (entry.issue.code == code)
        {
            return entry.issue;
        }
    }
    throw std::runtime_error("Expected issue was not reported: " + code);
}

void userInterfacePanel()
{
    auto node = std::make_shared<Node>();
    auto panel = std::dynamic_pointer_cast<UserInterfaceComponent>(editing::createComponent("UserInterface"));
    require(panel && !panel->resourcesLoaded(), "UI factory must work without graphics");
    node->addComponent(panel);
    panel->setWidth(0.1f);
    panel->setHeight(0.2f);
    require(node->drawableRender() == panel.get() && panel->textureSize() == glm::uvec2(200, 400),
        "UI dimensions must use local engine units");
    const auto mesh = panel->geometry();
    require(mesh && mesh->vertices.size() == 4 && mesh->indices.size() == 6 &&
        mesh->vertices[0].position == glm::vec3(-0.05f, 0.1f, 0) &&
        mesh->vertices[2].position == glm::vec3(0.05f, -0.1f, 0) &&
        mesh->vertices[0].texCoord0 == glm::vec2(0) && mesh->vertices[2].texCoord0 == glm::vec2(1) &&
        mesh->vertices[0].normal == glm::vec3(0, 0, 1), "Incorrect panel orientation or UVs");
    panel->setWidth(0);
    require(panel->geometry() == mesh && panel->width() == 0.1f, "Zero draft replaced a valid panel");
    panel->setWidth(0.15f);
    panel->setPixelsPerUnit(1000);
    panel->setUpdateDistance(0);
    require(panel->textureSize() == glm::uvec2(150, 200), "Valid UI edit did not recover");
    const auto geometry = panel->geometry();
    require(panel->uiScale() == 1.0f, "UI panels should use the original scale by default");
    panel->setUiScale(16.0f);
    panel->setUiScale(0);
    require(panel->uiScale() == 16.0f, "Invalid UI scale replaced the current value");
    panel->setUiScale(0.75f);
    require(panel->uiScale() == 0.75f, "UI scale did not recover after an invalid edit");
    panel->setUiScale(32.0f);
    require(panel->geometry() == geometry && panel->textureSize() == glm::uvec2(150, 200),
        "UI scale changed physical size or pixel density");
    UserInterfaceComponent restored;
    restored.deserialize(panel->serializeReferences({}), {});
    require(restored.textureSize() == panel->textureSize() && restored.width() == panel->width() &&
        restored.updateDistance() == 0 && restored.pixelsPerUnit() == 1000 && restored.uiScale() == 32.0f, "UI settings failed to round-trip");
    auto legacy = panel->serializeReferences({});
    legacy->objectValue().erase("uiScale");
    restored.deserialize(legacy, {});
    require(restored.uiScale() == 1.0f, "Legacy panels should retain their original appearance");
    auto copy = std::static_pointer_cast<UserInterfaceComponent>(editing::cloneComponent(*panel));
    require(!copy->ownerNode() && copy->geometry() != panel->geometry() &&
        copy->textureSize() == panel->textureSize() && copy->uiScale() == panel->uiScale(), "UI clone did not isolate panel resources");
    for (const char* key : {"width", "height", "pixelsPerUnit", "uiScale", "updateDistance"})
    {
        editing::PropertyEdit edit{{{panel->typeName(), key, {}, false}}, reflection::PropertyType::Float, 1.0f};
        require(!editing::validateProperty(*panel, edit), "UI field unavailable to the inspector");
    }
}

void proceduralPrimitives()
{
    auto node = std::make_shared<Node>();
    auto primitive = std::make_shared<PrimitiveDrawableComponent>();
    node->addComponent(primitive);
    require(node->drawableRender() == primitive.get() && !node->drawable(), "Primitive owns independent geometry");
    require(primitive->submeshesCount() == 6, "Cube faces");
    const auto cube = primitive->geometry();
    require(primitive->setRadius(0.75f) && primitive->geometry() == cube, "Inactive parameter preserves geometry");
    require(!primitive->setHeight(0) && primitive->geometry() == cube, "Retain valid geometry during edits");
    require(primitive->setHeight(0.15f) && primitive->geometry() != cube, "Recover after an intermediate zero");

    for (const auto type : {PrimitiveType::Plane, PrimitiveType::Sphere, PrimitiveType::Torus,
        PrimitiveType::Cylinder, PrimitiveType::Cone})
    {
        require(primitive->setPrimitiveType(type) && !primitive->geometry()->indices.empty(), "Generate primitive");
    }
    require(!primitive->setSlices(2) && primitive->setSlices(24), "Reject invalid subdivisions and recover");
    primitive->material(1).setRoughness(0.25f);
    require(primitive->setPrimitiveType(PrimitiveType::Cylinder) && primitive->submeshesCount() == 3 &&
        primitive->material(2).roughness() == 0.25f, "Match body appearance by role");
    auto data = primitive->serializeReferences({});
    require(data && !data->objectValue().contains("path"), "Primitive has no external mesh");
    PrimitiveDrawableComponent restored;
    restored.deserialize(data, {});
    require(restored.parameters() == primitive->parameters() && restored.material(2).roughness() == 0.25f,
        "Restore primitive definition and material");
    auto copy = std::static_pointer_cast<PrimitiveDrawableComponent>(primitive->clone());
    require(copy->geometry() != primitive->geometry() && copy->setHeight(3) && primitive->height() == 0.15f,
        "Primitive clone is independent");

    auto owner = std::make_shared<DrawableComponent>(primitive->drawable()->clone());
    node->addComponent(owner);
    require(!owner->ownerNode() && node->drawableRender() == primitive.get(), "Reject second drawable");
    node->addComponent(std::make_shared<TextComponent>());
    node->addComponent(std::make_shared<DrawableInstanceComponent>());
    node->addComponent(std::make_shared<GeometryBuilderComponent>());
    require(node->orderedComponents().size() == 1, "Reject competing geometry sources");
    auto convert = editing::editMembership(node, primitive, owner);
    require(convert->execute().status == app::CommandStatus::Applied && node->drawable() == owner.get(),
        "Convert procedural geometry");
    node->addComponent(primitive);
    require(!primitive->ownerNode(), "Reject primitive after ordinary drawable");
    require(convert->undo().status == app::CommandStatus::Applied && node->drawableRender() == primitive.get(),
        "Undo primitive conversion");
    require(convert->redo().status == app::CommandStatus::Applied && node->drawable() == owner.get(),
        "Redo primitive conversion");
}

void sunRepair(bool existingTransform)
{
    auto node = std::make_shared<Node>();
    node->addComponent(std::make_shared<EnvironmentComponent>());
    std::shared_ptr<TransformComponent> original;
    if (existingTransform)
    {
        original = std::make_shared<TransformComponent>();
        original->setPriority(25);
        node->addComponent(original);
    }
    const auto before = node->orderedComponents();
    auto command = issue(*node, "environment.source.missing").fixes.front().createCommand();
    require(node->orderedComponents() == before, "Factory must not mutate the node");
    require(command->execute().status == app::CommandStatus::Applied, "Sun repair failed");
    auto* sun = node->getComponent<LightComponent>();
    auto* transform = node->getComponent<TransformComponent>();
    require(sun && sun->light().type() == base::Light::TypeSun && transform, "Incomplete Sun repair");
    require(!original || transform == original.get(), "Existing transformation was replaced");
    require(command->undo().status == app::CommandStatus::Applied, "Sun undo failed");
    require(node->orderedComponents() == before, "Undo changed preexisting membership or order");
    require(command->redo().status == app::CommandStatus::Applied, "Sun redo failed");
    require(node->getComponent<LightComponent>() == sun, "Redo created another light identity");
    require(node->getComponent<TransformComponent>() == transform, "Redo changed transform identity");
}

void existingLight()
{
    auto node = std::make_shared<Node>();
    node->addComponent(std::make_shared<EnvironmentComponent>());
    auto light = std::make_shared<LightComponent>();
    light->light().setType(base::Light::TypeSpot);
    light->light().setIntensity(7.0f);
    node->addComponent(light);
    auto command = issue(*node, "environment.source.missing").fixes.front().createCommand();
    require(command->execute().status == app::CommandStatus::Applied, "Light conversion failed");
    require(light->light().type() == base::Light::TypeSun, "Light was not converted to Sun");
    require(command->undo().status == app::CommandStatus::Applied, "Light conversion undo failed");
    require(node->getComponent<LightComponent>() == light.get(), "Undo removed an existing light");
    require(light->light().type() == base::Light::TypeSpot && light->light().intensity() == 7.0f,
        "Undo did not restore the original light configuration");
    require(!node->getComponent<TransformComponent>(), "Undo retained its new transformation");
}

void independentDependencies()
{
    auto node = std::make_shared<Node>();
    node->addComponent(std::make_shared<OrbitCameraComponent>());
    require(issue(*node, "transform.missing").severity == ComponentIssueSeverity::Error, "Transform must be an error");
    require(issue(*node, "orbit.camera.missing").severity == ComponentIssueSeverity::Warning, "Camera must be a warning");
    auto camera = issue(*node, "orbit.camera.missing").fixes.front().createCommand();
    require(camera->execute().status == app::CommandStatus::Applied, "Camera addition failed");
    require(node->getComponent<CameraComponent>()->projection() != nullptr, "Suggested camera needs a projection");
    require(node->getComponent<TransformComponent>() != nullptr, "Suggested camera requires a transformation");
    require(camera->undo().status == app::CommandStatus::Applied, "Camera undo failed");
    require(!node->getComponent<CameraComponent>() && !node->getComponent<TransformComponent>(),
        "Camera undo must remove both components created by the fix");
}

void cameraWithExistingTransform()
{
    auto node = std::make_shared<Node>();
    node->addComponent(std::make_shared<OrbitCameraComponent>());
    auto transform = std::make_shared<TransformComponent>();
    node->addComponent(transform);
    auto command = issue(*node, "orbit.camera.missing").fixes.front().createCommand();
    require(command->execute().status == app::CommandStatus::Applied, "Camera repair failed");
    require(command->undo().status == app::CommandStatus::Applied, "Camera repair undo failed");
    require(node->getComponent<TransformComponent>() == transform.get(), "Camera undo removed the existing Transform");
    require(!node->getComponent<CameraComponent>(), "Camera undo retained its added Camera");
}

void staleFixes()
{
    auto node = std::make_shared<Node>();
    node->addComponent(std::make_shared<CameraComponent>());
    auto stale = issue(*node, "transform.missing").fixes.front().createCommand();
    auto transform = std::make_shared<TransformComponent>();
    node->addComponent(transform);
    require(stale->execute().status == app::CommandStatus::NoOp, "Stale fix must not duplicate a transformation");
    require(node->getComponent<TransformComponent>() == transform.get(), "Stale fix replaced the transformation");

    auto other = std::make_shared<Node>();
    auto camera = std::make_shared<CameraComponent>();
    other->addComponent(camera);
    auto expired = issue(*other, "transform.missing").fixes.front().createCommand();
    other->removeComponent(camera);
    require(expired->execute().status == app::CommandStatus::Rejected, "Detached source must be rejected");
    require(!other->getComponent<TransformComponent>(), "Rejected fix mutated the node");
}

class EditorOverlay final : public DrawableComponent {
  public:
    BG2E_COMPONENT_TYPE_NAME("TestEditorOverlay");

    bool isSceneGeometry() const override
    {
        return false;
    }
};

void textWithEditorOverlay()
{
    auto node = std::make_shared<Node>();
    auto text = std::make_shared<TextComponent>();
    node->addComponent(text);
    require(!text->checkCompatibility(*text), "Text must not conflict with itself");
    node->addComponent(std::make_shared<EditorOverlay>());
    for (const auto& entry : validateNodeComponents(*node))
    {
        require(entry.issue.code != "text.drawable.overlap", "Editor overlays must not conflict with Text");
    }
}

void directionalCompatibility()
{
    auto node = std::make_shared<Node>();
    auto text = std::make_shared<TextComponent>();
    auto drawable = std::make_shared<DrawableComponent>();
    node->addComponent(text);
    node->addComponent(drawable);
    require(text->checkCompatibility(*drawable).has_value(), "Text must declare the conflict");
    require(!drawable->checkCompatibility(*text).has_value(), "Drawable must not know its derived types");
    size_t count = 0;
    for (const auto& entry : validateNodeComponents(*node))
    {
        if (entry.issue.code == "text.drawable.overlap")
        {
            ++count;
            require(entry.component.lock() == text && entry.relatedComponent.lock() == drawable,
                "Conflict attributed to the wrong component");
        }
    }
    require(count == 1, "Directional conflict was duplicated");
}

void parentDependency()
{
    auto parent = std::make_shared<Node>();
    auto child = std::make_shared<Node>();
    child->addComponent(std::make_shared<InputChainJointComponent>());
    parent->addChild(child);
    require(issue(*child, "chain.parent.missing").fixes.empty(), "Parent edits require explicit help only");
    parent->addComponent(std::make_shared<ChainComponent>());
    require(validateNodeComponents(*child).empty(), "Immediate parent must satisfy the chain dependency");
}

void fontDiagnostics()
{
    Scene scene;
    auto root = std::make_shared<Node>();
    auto textNode = std::make_shared<Node>();
    root->addChild(textNode);
    scene.setSceneRoot(root);
    textNode->addComponent(std::make_shared<TextComponent>());
    require(issue(*textNode, "text.fonts.missing").severity == ComponentIssueSeverity::Error,
        "Missing font collection must be an error");
    root->addComponent(std::make_shared<TextFontComponent>());
    require(issue(*textNode, "text.font.unconfigured").severity == ComponentIssueSeverity::Error,
        "Empty font collection must have its own error");
}

}

int main()
{
    try
    {
        userInterfacePanel();
        proceduralPrimitives();
        sunRepair(false);
        sunRepair(true);
        existingLight();
        independentDependencies();
        cameraWithExistingTransform();
        staleFixes();
        textWithEditorOverlay();
        directionalCompatibility();
        parentDependency();
        fontDiagnostics();
        std::cout << "Component issue probes passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
