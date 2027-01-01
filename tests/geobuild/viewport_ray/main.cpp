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

#include <bg2e/geobuild/ViewportRay.hpp>
#include "../../../lib/src/bg2e/ui/detail/PanelPicking.hpp"

#include <cmath>
#include <limits>
#include <source_location>
#include <stdexcept>

namespace {

using namespace bg2e::geobuild;

void require(bool condition, std::source_location location = std::source_location::current())
{
    if (!condition)
    {
        throw std::runtime_error("Viewport ray contract failed at line " + std::to_string(location.line()));
    }
}

void checkProjection(const glm::dmat4& projection, ClipDepth depth, ClipY y)
{
    ViewportRayInput input;
    input.projection = projection;
    input.depth = depth;
    input.clipY = y;
    input.viewportOrigin = {41, 29};
    input.viewportSize = {640, 360};
    const glm::dvec3 camera(5.0, 3.0, 7.0);
    input.view = glm::lookAt(camera, glm::dvec3(0.0), glm::dvec3(0, 1, 0));
    auto parent = glm::rotate(glm::dmat4(1), 0.3, glm::dvec3(0, 1, 0));
    parent[3] = {2, 1, -3, 1};
    input.builderToWorld = parent * glm::scale(glm::dmat4(1), glm::dvec3(-2, 3, 0.5));

    const glm::dvec2 samples[]{{320, 180}, {0.5, 0.5}, {639.5, 359.5}, {0.5, 359.5}, {639.5, 0.5}};
    for (const auto& sample : samples)
    {
        input.cursor = input.viewportOrigin + sample;
        const auto ray = buildViewportRay(input).value();
        require(std::abs(glm::length(ray.worldDirection) - 1.0) < 1e-12);
        require(std::abs((input.view * glm::dvec4(ray.worldOrigin, 1)).z + 0.5) < 1e-10);
        require((input.view * glm::dvec4(ray.worldDirection, 0)).z < 0.0);
        for (double distance : {0.0, 5.0})
        {
            const glm::dvec3 world = ray.worldOrigin + distance * ray.worldDirection;
            const glm::dvec3 local = ray.localOrigin + distance * ray.localDirection;
            require(glm::length(glm::dvec3(input.builderToWorld * glm::dvec4(local, 1)) - world) < 1e-10);
            const auto clip = input.projection * input.view * glm::dvec4(world, 1);
            const auto ndc = glm::dvec3(clip) / clip.w;
            const auto projected = glm::dvec2(ndc.x, y == ClipY::Up ? -ndc.y : ndc.y);
            const auto logical = (projected + 1.0) * 0.5 * input.viewportSize;
            require(glm::length(logical - sample) < 1e-9);
            if (distance == 0.0)
            {
                require(std::abs(ndc.z - (depth == ClipDepth::Forward ? 0.0 : 1.0)) < 1e-10);
            }
        }
        auto scaledInput = input;
        scaledInput.viewportOrigin *= 2.0;
        scaledInput.viewportSize *= 2.0;
        scaledInput.cursor *= 2.0;
        require(buildViewportRay(scaledInput)->worldDirection == ray.worldDirection);
    }
}

void checkPanelPicking()
{
    using namespace bg2e::ui::detail;
    ViewportRayInput input;
    input.viewportSize = {800, 400};
    input.cursor = {400, 200};
    input.projection = glm::perspectiveRH_ZO(1.0, 2.0, 0.1, 10.0);
    const auto ray = buildViewportRay(input);
    require(ray.has_value());
    PanelHit hit;
    const auto pick = [&](uint64_t id, glm::dvec3 center, glm::dvec3 x, glm::dvec3 y)
    {
        pickPanel(hit, *ray, input.projection, id, center, x, y);
    };
    const glm::dvec3 x{1, 0, 0}, y{0, 1, 0};
    pick(1, {0, 0, -12}, x, y);
    pick(2, {0, 0, 1}, x, y);
    pick(3, {0, 0, -3}, -x, y);
    pick(4, {0, 0, -3}, glm::dvec3(0), y);
    pick(5, {2, 0, -3}, x, y);
    require(hit.id == 0);
    pick(6, {0, 0, -5}, x, y);
    require(hit.id == 6 && hit.uv == glm::dvec2(0.5));
    // A tilted and sheared front face with the cursor above and right of center.
    pick(7, {-0.75, -0.5, -2}, {1, 0, 0.3}, {0.5, 1, 0});
    pick(8, {0, 0, -4}, x, y);
    require(hit.id == 7 && glm::length(hit.uv - glm::dvec2(0.75, 0.25)) < 1e-8);
    input.projection = glm::orthoRH_ZO(-2.0, 2.0, -1.0, 1.0, 0.1, 10.0);
    input.cursor = {200, 100};
    const auto parallel = buildViewportRay(input);
    require(parallel.has_value());
    hit = {};
    pickPanel(hit, *parallel, input.projection, 9, {0, 0, -2}, 2.0 * x, y);
    require(hit.id == 9 && glm::length(hit.uv - glm::dvec2(0.25)) < 1e-8);
}

void checkInvalid()
{
    ViewportRayInput input;
    input.viewportOrigin = {20, 30};
    input.viewportSize = {10, 10};
    input.cursor = {25, 35};
    require(buildViewportRay(input).has_value());
    auto invalid = input;
    invalid.cursor.x = 30;
    require(!buildViewportRay(invalid));
    invalid = input;
    invalid.cursor.y = 29.5;
    require(!buildViewportRay(invalid));
    invalid = input;
    invalid.viewportSize.x = 0;
    require(!buildViewportRay(invalid));
    invalid = input;
    invalid.builderToWorld[0][0] = 0;
    require(!buildViewportRay(invalid));
    invalid = input;
    invalid.builderToWorld[0][3] = 0.25;
    require(!buildViewportRay(invalid));
    invalid = input;
    invalid.projection = glm::dmat4(0.0);
    require(!buildViewportRay(invalid));
    invalid = input;
    invalid.view[0][0] = std::numeric_limits<double>::infinity();
    require(!buildViewportRay(invalid));
}

}

int main()
{
    auto perspective = glm::perspectiveRH_ZO(1.0, 640.0 / 360.0, 0.5, 100.0);
    checkProjection(perspective, ClipDepth::Forward, ClipY::Up);
    perspective[1][1] *= -1;
    checkProjection(perspective, ClipDepth::Forward, ClipY::Down);
    checkProjection(glm::perspectiveRH_ZO(1.0, 640.0 / 360.0, 100.0, 0.5), ClipDepth::Reversed, ClipY::Up);
    checkProjection(glm::orthoRH_ZO(-4.0, 4.0, -2.0, 2.0, 0.5, 100.0), ClipDepth::Forward, ClipY::Up);
    checkProjection(glm::orthoRH_ZO(-4.0, 4.0, -2.0, 2.0, 100.0, 0.5), ClipDepth::Reversed, ClipY::Up);

    auto infinite = perspective;
    infinite[2][2] = -1.0;
    infinite[3][2] = -0.5;
    checkProjection(infinite, ClipDepth::Forward, ClipY::Down);
    infinite[2][2] = 0.0;
    infinite[3][2] = 0.5;
    checkProjection(infinite, ClipDepth::Reversed, ClipY::Down);
    checkPanelPicking();
    checkInvalid();
}
