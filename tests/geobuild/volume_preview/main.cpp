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

#include <workspaces/volume/PreviewOverlay.hpp>
#include <workspaces/volume/OperandHandles.hpp>
#include <workspaces/volume/DraftHistory.hpp>
#include <workspaces/volume/VolumeMaterials.hpp>

#include <bg2e/app/OffscreenApplication.hpp>
#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RenderQueue.hpp>
#include <bg2e/gpu/OffscreenSurface.hpp>
#include <bg2e/geobuild/RegionPicking.hpp>

#include <iostream>
#include <source_location>
#include <stdexcept>
#include <utility>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace bg2e_composer::workspaces::volume;

void require(bool condition, std::source_location where = std::source_location::current())
{
    if (!condition)
    {
        throw std::runtime_error("Volume preview contract failed at line " + std::to_string(where.line()));
    }
}

class Probe final : public app::DrawOffscreenApplicationDelegate {
  public:
    explicit Probe(std::filesystem::path shaderRoot) : _overlay(std::move(shaderRoot))
    {
    }

    void initConfig(int, char**, app::DrawOffscreenApplicationConfig& config) override
    {
        config.extent = {160, 120};
        config.engine.colorFormat = gpu::PixelFormat::R8G8B8A8_UNORM;
        config.createDepthImage = false;
    }

    void init(draw::Engine* engine, gpu::OffscreenSurface* surface) override
    {
        _surface = surface;
        _overlay.initialize(*engine, {{160, 120}, gpu::PixelFormat::R8G8B8A8_UNORM,
            gpu::PixelFormat::D32_SFLOAT, engine->frameSlotCount()});
        Recipe recipe;
        Primitive wall;
        wall.localTransform = glm::scale(glm::mat4(1), glm::vec3(6, 3, 0.3f));
        require(recipe.add(wall).has_value());
        Primitive cutter;
        cutter.localTransform[1][1] = 4;
        const auto cut = recipe.add(cutter, BooleanOperation::Subtract).value();
        Primitive cylinder{.kind = PrimitiveKind::Cylinder};
        cylinder.localTransform[3].x = 2;
        const auto pillar = recipe.add(cylinder, BooleanOperation::Union).value();
        const OperandRevision operands(recipe);
        const auto geometry = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(recipe));
        require(!geometry->indices.empty());
        _overlay.replace(operands, geometry.get());
        ViewportRayInput input;
        input.viewportSize = {160, 120};
        input.cursor = {80, 60};
        input.projection = glm::orthoRH_ZO(-4.0, 4.0, -3.0, 3.0, 0.1, 100.0);
        const auto pick = [&](glm::dvec3 eye, glm::dvec3 target)
        {
            input.view = glm::lookAt(eye, target, glm::dvec3(0, 1, 0));
            return pickRegion(_regions, input).value().region;
        };
        _regions = extractLogicalRegions(geometry);
        _groups.emplace(_regions);
        _left = pick({-2, 0, 7}, {-2, 0, 0});
        _right = pick({1, 0, 7}, {1, 0, 0});
        _jamb = pick({0, 0, 0}, {1, 0, 0});
        require(_left != _right && _jamb != _right && _jamb != _left);
        require(_regions->regions[_left].source.patch == SourcePatch::PositiveZ);
        require(_regions->regions[_right].source.patch == SourcePatch::PositiveZ);
        require(_regions->regions[_jamb].source.operandId == cut);
        _warm = _groups->createGroup("Wall A").value();
        _cool = _groups->createGroup("Wall B").value();
        require(_groups->assign(*_regions, std::array{_left}, _warm));
        require(_groups->assign(*_regions, std::array{_right}, _cool));
        checkMaterialReassignment(recipe);
        _overlay.describe(glm::mat4(1), cut, pillar);
        checkHandles(*engine);
    }

    void prepareFrame() override
    {
        const auto view = glm::lookAt(glm::vec3(4, 2, 7), glm::vec3(0), glm::vec3(0, 1, 0));
        const auto projection = glm::orthoRH_ZO(-4.0f, 4.0f, -3.0f, 3.0f, 0.1f, 100.0f);
        if (_completed == 1)
        {
            _overlay.describeGroups(true, &*_groups, {}, {}, view, projection);
        }
        if (_completed == 2)
        {
            require(_groups->assign(*_regions, std::array{_right, _jamb}, _warm));
            _overlay.describeGroups(true, &*_groups, std::array{_left, _right}, _left, view, projection);
        }
        if (_completed == 3)
        {
            Recipe sphere;
            require(sphere.add({.kind = PrimitiveKind::Sphere}).has_value());
            const auto geometry = std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluate(sphere));
            _regions = extractLogicalRegions(geometry);
            require(_regions->regions.size() == 1);
            _overlay.replace(OperandRevision(sphere), geometry.get());
            _groups.emplace(_regions);
            _overlay.describeGroups(true, &*_groups, {}, RegionId{0}, view, projection);
        }
        if (_completed == 4)
        {
            _overlay.clear();
        }
    }

    void render(const draw::FrameContext& frame) override
    {
        frame.commandBuffer.beginRendering(&frame.colorTarget);
        frame.commandBuffer.clearColor(0, {0, 0, 0, 1});
        frame.commandBuffer.endRendering();
        const auto view = glm::lookAt(glm::vec3(4, 2, 7), glm::vec3(0), glm::vec3(0, 1, 0));
        const auto projection = glm::orthoRH_ZO(-4.0f, 4.0f, -3.0f, 3.0f, 0.1f, 100.0f);
        _overlay.record({frame, nullptr, _queue, view, projection});
    }

    void didRenderFrame(uint64_t, double) override
    {
        std::vector<uint8_t> pixels;
        _surface->colorImage(0)->readPixels(pixels, {}, gpu::ImageLayout::TransferSrc);
        std::size_t neutral = 0;
        std::size_t active = 0;
        std::size_t wallNormals = 0;
        std::size_t hovered = 0, warm = 0, cool = 0, hoverOutline = 0, selectedOutline = 0;
        const auto matches = [](uint8_t r, uint8_t g, uint8_t b, glm::vec4 color)
        {
            return glm::all(glm::lessThanEqual(glm::abs(glm::vec3(r, g, b) - 255.0f * glm::vec3(color)), glm::vec3(2)));
        };
        for (std::size_t i = 0; i < pixels.size(); i += 4)
        {
            const auto r = pixels[i], g = pixels[i + 1], b = pixels[i + 2];
            constexpr glm::vec3 operandTint(0.58f, 0.72f, 0.78f);
            for (const float normalZ : {0.0f, 1.0f})
            {
                const glm::vec4 normalColor(0.5f, 0.5f, normalZ, 1.0f);
                const auto tinted = glm::mix(glm::vec3(normalColor), operandTint, 0.045f);
                wallNormals += matches(r, g, b, normalColor) || matches(r, g, b, {tinted, 1.0f});
            }
            neutral += r >= 130 && r <= 135 && g >= 136 && g <= 141 && b >= 143 && b <= 148;
            active += r > 230 && g > 150 && g < 190 && b < 85;
            hovered += r < 117 && g > 197 && b > 218;
            warm += matches(r, g, b, groupPreviewColor(_warm));
            cool += matches(r, g, b, groupPreviewColor(_cool));
            hoverOutline += r >= 248 && g >= 248 && b >= 253;
            selectedOutline += r >= 253 && g >= 237 && g <= 242 && b >= 11 && b <= 15;
            if (_completed == 4)
            {
                require(r == 0 && g == 0 && b == 0);
            }
        }
        if (_completed == 0)
        {
            if (wallNormals <= 100 || active <= 10 || hovered <= 10)
            {
                throw std::runtime_error("Unexpected preview pixels (wall normals, active, hovered): " +
                    std::to_string(wallNormals) + ", " + std::to_string(active) + ", " +
                    std::to_string(hovered));
            }
        }
        if (_completed == 1)
        {
            if (!(warm > 100 && cool > 100 && neutral > 10 && active == 0 && hovered == 0))
            {
                throw std::runtime_error("Unexpected group preview pixels (warm, cool, neutral, active, hovered): " +
                    std::to_string(warm) + ", " + std::to_string(cool) + ", " + std::to_string(neutral) +
                    ", " + std::to_string(active) + ", " + std::to_string(hovered));
            }
            _warmPixels = warm;
        }
        if (_completed == 2)
        {
            require(warm > _warmPixels + 100 && cool == 0 && selectedOutline > 25 && hoverOutline == 0);
        }
        if (_completed == 3)
        {
            require(hoverOutline > 10);
        }
        ++_completed;
    }

    bool continueRendering() const override
    {
        return _completed < 5;
    }

    void cleanup() override
    {
        _overlay.cleanup();
    }

  private:
    void checkMaterialReassignment(const Recipe& recipe) const
    {
        auto groups = *_groups;
        Draft baseline;
        baseline.recipe = recipe;
        baseline.groups = groups.save(recipe);
        DraftHistory history(baseline);

        const auto combined = groups.createGroup("Both fronts").value();
        require(groups.assign(*_regions, std::array{_left, _right}, combined));
        removeUnusedMaterials(groups);
        require(groups.groups().size() == 1 && groups.groups().front().id == combined);
        require(groups.assignments()[_left] == combined && groups.assignments()[_right] == combined);
        auto edited = baseline;
        edited.groups = groups.save(recipe);
        require(edited.groups.lastGroupId == combined);
        history.record(std::move(edited));
        require(history.step(false));
        auto undo = SurfaceGroups::restore(_regions, recipe, history.current().groups);
        require(undo.groups().size() == 2);
        require(undo.assignments()[_left] == _warm && undo.assignments()[_right] == _cool);
        require(history.step(true));
        auto redo = SurfaceGroups::restore(_regions, recipe, history.current().groups);
        require(redo.groups().size() == 1 && redo.groups().front().id == combined);
        require(redo.assignments()[_left] == combined && redo.assignments()[_right] == combined);

        require(redo.assign(*_regions, std::array{_left}, std::nullopt));
        removeUnusedMaterials(redo);
        require(redo.groups().size() == 1 && redo.assignments()[_right] == combined);
        require(!redo.assignments()[_left]);
        require(redo.assign(*_regions, std::array{_right}, std::nullopt));
        removeUnusedMaterials(redo);
        require(redo.groups().empty() && redo.save(recipe).lastGroupId == combined);
    }

    static void checkHandles(draw::Engine& engine)
    {
        using manipulation::TransformHandle;
        OperandHandles handles(engine);
        const Primitive primitive;
        const auto view = glm::lookAt(glm::vec3(4, 2, 7), glm::vec3(0), glm::vec3(0, 1, 0));
        auto camera = std::make_shared<scene::Node>("Probe camera");
        camera->addComponent(std::make_shared<scene::TransformComponent>(glm::inverse(view)));
        camera->addComponent(std::make_shared<scene::CameraComponent>());
        camera->camera()->setProjection(new math::PerspectiveProjection());
        camera->camera()->resizeViewport({160, 120});
        camera->camera()->update(0.0f);
        const auto projection = camera->camera()->projectionMatrix();
        std::vector<draw::pipeline::OverlayDraw> draws;
        handles.describe(primitive, glm::mat4(1), HandleMode::Translate, {}, DimensionHandle::PositiveX);
        handles.append(draws, view, projection);
        require(!draws.empty());
        require(handles.beginTransform(TransformHandle::TranslateX, *camera->camera(), {80, 60},
            math::LinearSnapSettings{}));
        const auto baseline = handles.matrix();
        handles.updateTransform({100, 60});
        require(handles.matrix() != baseline);
        handles.endTransform(true);
        require(handles.matrix() == baseline);

        draws.clear();
        handles.describe(primitive, glm::mat4(1), HandleMode::Rotate, {}, DimensionHandle::PositiveX);
        handles.append(draws, view, projection);
        require(!draws.empty());

        draws.clear();
        handles.describe(primitive, glm::mat4(1), HandleMode::Dimensions, {}, DimensionHandle::NegativeX);
        handles.append(draws, view, projection);
        require(draws.size() == 6);
        const auto clip = projection * view * glm::vec4(-0.5f, 0, 0, 1);
        const auto ndc = glm::vec3(clip) / clip.w;
        ViewportRayInput input;
        input.viewportSize = {160, 120};
        input.cursor = (glm::dvec2(ndc.x, -ndc.y) + 1.0) * 0.5 * input.viewportSize;
        input.view = glm::dmat4(view);
        input.projection = glm::dmat4(projection);
        const auto hit = handles.pick(input);
        require(hit && std::get<DimensionHandle>(*hit) == DimensionHandle::NegativeX);

        for (const auto& draw : draws)
        {
            require(draw.mesh->meshData().submeshes.at(draw.submesh).indexCount == 36);
        }
        input.cursor = input.viewportSize * 0.5;
        for (const double cameraZ : {-7.0, 7.0})
        {
            input.view = glm::lookAt(glm::dvec3(0, 0, cameraZ), glm::dvec3(0), glm::dvec3(0, 1, 0));
            const auto picked = handles.pick(input);
            const auto expected = cameraZ > 0 ? DimensionHandle::PositiveZ : DimensionHandle::NegativeZ;
            require(picked && std::get<DimensionHandle>(*picked) == expected);
        }
    }

    PreviewOverlay _overlay;
    std::shared_ptr<const LogicalRegions> _regions;
    std::optional<SurfaceGroups> _groups;
    RegionId _left{}, _right{}, _jamb{};
    GroupId _warm{}, _cool{};
    std::size_t _warmPixels{};
    draw::RenderQueue _queue;
    gpu::OffscreenSurface* _surface = nullptr;
    unsigned _completed = 0;
};

}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 2);
        app::OffscreenApplication application;
        application.init(0, nullptr, "bg2e.geobuild.volume-preview", std::make_shared<Probe>(argv[1]));
        return application.run();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
