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

#include <workspaces/volume/ViewportGestures.hpp>
#include <workspaces/volume/ViewportOcclusion.hpp>

#include <algorithm>
#include <cmath>
#include <source_location>
#include <stdexcept>

namespace {

using namespace bg2e;
using namespace bg2e::geobuild;
using namespace bg2e_composer::workspaces::volume;

void require(bool condition, std::source_location where = std::source_location::current())
{
    if (!condition)
    {
        throw std::runtime_error("Volume viewport contract failed at line " + std::to_string(where.line()));
    }
}

void checkGestures()
{
    using Event = ViewportGesture::Event;
    ViewportGesture gesture;
    const glm::ivec2 start(50, 60);
    const glm::ivec2 other(52, 59);
    require(gesture.move(start) == Event::Hover);
    require(gesture.release(0, start) == Event::Ignore);
    require(gesture.press(0, start) == Event::Ignore && gesture.active());
    require(gesture.move(start) == Event::Ignore);
    require(gesture.release(0, start) == Event::Click && !gesture.active());
    require(gesture.press(0, start) == Event::Ignore);
    require(gesture.move(other) == Event::StartNavigation);
    require(gesture.origin() == start && gesture.button() == 0);
    require(gesture.press(2, other) == Event::Ignore);
    require(gesture.release(2, other) == Event::Ignore && gesture.active());
    require(gesture.move(start) == Event::MoveNavigation);
    require(gesture.release(0, start) == Event::EndNavigation && !gesture.active());
    require(gesture.press(2, start) == Event::StartNavigation);
    gesture.cancel();
    require(gesture.release(2, start) == Event::Ignore && !gesture.active());
}

ViewportRayInput inputAtOpening()
{
    ViewportRayInput input;
    input.cursor = {100, 150};
    input.viewportOrigin = {50, 100};
    input.viewportSize = {100, 100};
    input.view = glm::lookAt(glm::dvec3(0, 0, 6), glm::dvec3(0), glm::dvec3(0, 1, 0));
    input.projection = glm::orthoRH_ZO(-1.0, 1.0, -1.0, 1.0, 0.5, 50.0);
    return input;
}

void checkPickingAndExternalOcclusion()
{
    Recipe recipe;
    Primitive wall;
    wall.localTransform = glm::scale(glm::mat4(1), glm::vec3(6, 3, 1));
    const auto wallId = recipe.add(wall).value();
    Primitive cutter;
    cutter.localTransform = glm::scale(glm::mat4(1), glm::vec3(0.5f));
    const auto cutterId = recipe.add(cutter, BooleanOperation::Subtract).value();
    const auto revision = std::make_shared<const OperandRevision>(recipe);
    auto input = inputAtOpening();
    const auto pick = pickOperands(revision, input).value();
    require(pick.hits.size() == 2 && pick.hits[0].id == wallId && pick.hits[1].id == cutterId);

    OperandCycle cycle;
    require(cycle.click(input, pick) == wallId);
    require(cycle.click(input, pick) == cutterId);
    require(cycle.click(input, pick) == wallId);
    require(cycle.click(input, pick) == cutterId);
    input.view[3].z -= 1.0;
    require(cycle.click(input, pick) == wallId);
    input.cursor.x += 1.0;
    require(cycle.click(input, pick) == wallId);
    auto fewer = pick;
    fewer.hits.erase(fewer.hits.begin());
    require(cycle.click(input, fewer) == cutterId);
    require(cycle.click(input, pick) == wallId);
    require(cycle.click(input, pick) == cutterId);
    auto replacement = pick;
    replacement.revision = std::make_shared<const OperandRevision>(recipe);
    require(cycle.click(input, replacement) == wallId);
    cycle.clear();
    require(cycle.click(input, replacement) == wallId);

    geo::Mesh reference;
    reference.vertices.resize(3);
    reference.vertices[0].position = {-0.6f, -0.4f, 0};
    reference.vertices[1].position = {0.7f, -0.4f, 0};
    reference.vertices[2].position = {0.0f, 0.8f, 0};
    reference.indices = {0, 1, 2};
    reference.submeshes = {{0, 3}};
    const auto ray = buildViewportRay(inputAtOpening()).value();
    auto model = glm::scale(glm::mat4(1), glm::vec3(2, 3, -4));
    model[3].z = 1.0f;
    const auto bounds = std::pair{glm::vec3(-0.6f, -0.4f, 0), glm::vec3(0.7f, 0.8f, 0)};
    const auto occluder = hitOccluder(ray, reference, reference.submeshes[0], model, std::nullopt, bounds);
    require(occluder && std::abs(*occluder - 4.5) < 1e-10);
    require(pickOperands(revision, inputAtOpening(), occluder)->hits.empty());
    require(revision->recipe().find(cutterId) != nullptr);
    model[3].x = 4;
    require(!hitOccluder(ray, reference, reference.submeshes[0], model, std::nullopt, bounds));
}

}

int main()
{
    checkGestures();
    checkPickingAndExternalOcclusion();
}
