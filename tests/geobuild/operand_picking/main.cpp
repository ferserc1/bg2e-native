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

#include <bg2e/geobuild/OperandPicking.hpp>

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
        throw std::runtime_error("Operand picking contract failed at line " + std::to_string(location.line()));
    }
}

ViewportRayInput centerInput(double cameraZ = 10.0)
{
    ViewportRayInput input;
    input.viewportOrigin = {10, 20};
    input.viewportSize = {200, 200};
    input.cursor = {110, 120};
    input.view = glm::translate(glm::dmat4(1.0), glm::dvec3(0, 0, -cameraZ));
    input.projection = glm::orthoRH_ZO(-1.0, 1.0, -1.0, 1.0, 0.5, 100.0);
    return input;
}

void checkCoincidentAndEnclosed()
{
    Recipe recipe;
    Primitive enclosure;
    enclosure.localTransform = glm::scale(glm::mat4(1.0f), glm::vec3(4.0f));
    const auto base = recipe.add(enclosure).value();
    const auto cutter = recipe.add({}, BooleanOperation::Subtract).value();
    const auto coincident = recipe.duplicate(cutter).value();
    const auto intersection = recipe.add({}, BooleanOperation::Intersect).value();
    require(recipe.move(coincident, 1));
    const auto revision = std::make_shared<const OperandRevision>(recipe);
    require(recipe.remove(cutter));
    require(revision->recipe().find(cutter) != nullptr);
    require(revision->previews().size() == 4);
    const auto result = pickOperands(revision, centerInput()).value();
    require(result.revision == revision);
    require(result.hits.size() == 4);
    require(result.hits[0].id == base && std::abs(result.hits[0].distance - 7.5) < 1e-12);
    require(result.hits[1].id == cutter && std::abs(result.hits[1].distance - 9.0) < 1e-12);
    require(result.hits[2].id == coincident && result.hits[3].id == intersection);
    const auto clipped = pickOperands(revision, centerInput(), result.hits[0].distance).value();
    require(clipped.hits.size() == 1 && clipped.hits[0].id == base);
    require(pickOperands(revision, centerInput(), 7.4)->hits.empty());

    auto inside = centerInput(0.25);
    const auto exits = pickOperands(revision, inside).value();
    require(exits.hits.size() == 4);
    require(exits.hits[0].id == cutter && std::abs(exits.hits[0].distance - 0.25) < 1e-12);
    require(exits.hits.back().id == base && std::abs(exits.hits.back().distance - 1.75) < 1e-12);
}

void checkFacetedSphere()
{
    Recipe recipe;
    const auto id = recipe.add({.kind = PrimitiveKind::Sphere, .tessellation = {4, 2}}).value();
    const auto revision = std::make_shared<const OperandRevision>(recipe);
    auto input = centerInput();
    require(revision->previews()[0].indices.size() == 24);
    require(pickOperands(revision, input)->hits[0].id == id);
    input.cursor += glm::dvec2(45, -45);
    require(pickOperands(revision, input)->hits.empty());
    // Inside the analytic sphere, but outside the tessellated octahedron.
    input.cursor = centerInput().cursor + glm::dvec2(30, -30);
    require(pickOperands(revision, input)->hits.empty());
}

void checkDistanceAndInvalidInputs()
{
    Recipe recipe;
    Primitive tilted;
    tilted.localTransform = glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), glm::vec3(0, 1, 0)) *
        glm::scale(glm::mat4(1.0f), glm::vec3(-2.0f, 3.0f, 0.5f));
    const auto farther = recipe.add(tilted).value();
    Primitive forward;
    forward.localTransform = glm::scale(glm::mat4(1.0f), glm::vec3(0.2f));
    forward.localTransform[3].z = 0.9f;
    const auto nearer = recipe.add(forward).value();
    const auto revision = std::make_shared<const OperandRevision>(recipe);
    auto input = centerInput();
    input.builderToWorld = glm::scale(glm::dmat4(1.0), glm::dvec3(1.0, 4.0, 2.0));
    input.builderToWorld[3].z = 1;

    const auto result = pickOperands(revision, input).value();
    require(result.hits.size() == 2 && result.hits[0].id == nearer && result.hits[1].id == farther);
    require(std::abs(result.hits[0].distance - 6.5) < 1e-6);
    require(std::abs(result.hits[1].distance - (8.5 - std::sqrt(0.5))) < 1e-6);
    require(pickOperands(revision, input, 7.0)->hits.size() == 1);

    require(!pickOperands(revision, input, -1.0));
    require(!pickOperands(revision, input, std::numeric_limits<double>::quiet_NaN()));
    require(!pickOperands(nullptr, input));
    input.cursor = {-1, -1};
    require(!pickOperands(revision, input));
}

}

int main()
{
    checkCoincidentAndEnclosed();
    checkFacetedSphere();
    checkDistanceAndInvalidInputs();
}
