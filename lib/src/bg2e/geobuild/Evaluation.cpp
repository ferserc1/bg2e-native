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

#include <bg2e/geobuild/Evaluation.hpp>

#include "PrimitiveSolid.hpp"

#include <unordered_map>
#include <utility>

namespace bg2e::geobuild {

namespace {

struct OperandSource {
    PrimitiveId operandId;
    std::vector<SourcePatch> facePatches;
};

using SourceMap = std::unordered_map<std::uint32_t, OperandSource>;

EvaluationError libraryError(PrimitiveId operandId, manifold::Manifold::Error status)
{
    return {EvaluationErrorCode::LibraryError, operandId,
        "Manifold error " + std::to_string(static_cast<int>(status))};
}

EvaluationResult readGeometry(manifold::MeshGL64 mesh, const SourceMap& sources, PrimitiveId lastOperand)
{
    auto geometry = std::make_shared<EvaluatedGeometry>();
    if (mesh.triVerts.empty())
    {
        return std::shared_ptr<const EvaluatedGeometry>(std::move(geometry));
    }

    if (mesh.runIndex.size() != mesh.runOriginalID.size() + 1 ||
        mesh.runIndex.front() != 0 || mesh.runIndex.back() != mesh.triVerts.size() ||
        mesh.numProp != 3 || mesh.vertProperties.size() % 3 != 0 ||
        mesh.faceID.size() != mesh.NumTri() || !mesh.mergeFromVert.empty() || !mesh.mergeToVert.empty())
    {
        return EvaluationError{EvaluationErrorCode::LibraryError, lastOperand,
            "Manifold returned unexpected topology or triangle run metadata"};
    }

    geometry->triangleSources.reserve(mesh.NumTri());
    for (std::size_t run = 0; run < mesh.runOriginalID.size(); ++run)
    {
        const auto start = mesh.runIndex[run];
        const auto end = mesh.runIndex[run + 1];
        if (start > end || end > mesh.triVerts.size() || end % 3 != 0)
        {
            return EvaluationError{EvaluationErrorCode::LibraryError, lastOperand,
                "Manifold returned an invalid triangle run"};
        }
        if (start == end)
        {
            continue;
        }
        const auto source = sources.find(mesh.runOriginalID[run]);
        if (source == sources.end())
        {
            return EvaluationError{EvaluationErrorCode::LibraryError, lastOperand,
                "Manifold returned an unknown original ID"};
        }
        for (auto triangle = start / 3; triangle < end / 3; ++triangle)
        {
            const auto face = mesh.faceID[triangle];
            if (face >= source->second.facePatches.size())
            {
                return EvaluationError{EvaluationErrorCode::LibraryError, source->second.operandId,
                    "Manifold returned an unknown source face ID"};
            }
            geometry->triangleSources.push_back({source->second.operandId, source->second.facePatches[face]});
        }
    }

    geometry->positions.reserve(mesh.NumVert());
    for (std::size_t vertex = 0; vertex < mesh.NumVert(); ++vertex)
    {
        const auto position = mesh.GetVertPos(vertex);
        geometry->positions.emplace_back(position.x, position.y, position.z);
    }
    // Manifold already orients subtraction surfaces out of the remaining solid.
    geometry->indices = std::move(mesh.triVerts);
    return std::shared_ptr<const EvaluatedGeometry>(std::move(geometry));
}

}

EvaluationResult evaluate(const Recipe& recipe)
{
    const auto& operands = recipe.operands();
    if (operands.empty())
    {
        return std::make_shared<const EvaluatedGeometry>();
    }

    manifold::Manifold result;
    SourceMap sources;
    for (const auto& operand : operands)
    {
        auto input = buildPrimitiveSolid(operand);
        if (!input)
        {
            return EvaluationError{EvaluationErrorCode::InvalidInput, operand.id,
                "Primitive tessellation exceeds Manifold's index capacity"};
        }
        if (const auto status = input->solid.Status(); status != manifold::Manifold::Error::NoError)
        {
            return libraryError(operand.id, status);
        }
        sources.emplace(input->originalId, OperandSource{input->operandId, std::move(input->facePatches)});

        if (!operand.operation)
        {
            result = std::move(input->solid);
            continue;
        }
        switch (*operand.operation)
        {
        case BooleanOperation::Union:
            result += input->solid;
            break;
        case BooleanOperation::Subtract:
            result -= input->solid;
            break;
        case BooleanOperation::Intersect:
            result ^= input->solid;
            break;
        }
        // Resolve this operation before proceeding so errors can be attributed
        // to the current operand and Manifold cannot batch consecutive unions.
        if (const auto status = result.Status(); status != manifold::Manifold::Error::NoError)
        {
            return libraryError(operand.id, status);
        }
    }
    return readGeometry(result.GetMeshGL64(), sources, operands.back().id);
}

}
