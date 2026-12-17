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

#pragma once

#include <bg2e/geo/AABoundingBox.hpp>
#include <bg2e/geo/Mesh.hpp>

#include <bg2e/math/glm.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace bg2e {
namespace geo {

template <class MeshT>
class Modifier {
  public:
    Modifier() : _mesh{nullptr}
    {
    }
    Modifier(MeshT* mesh) : _mesh{mesh}
    {
    }
    virtual ~Modifier()
    {
    }

    inline void setMesh(MeshT* mesh)
    {
        _mesh = mesh;
    }
    inline MeshT* mesh() const
    {
        return _mesh;
    }

    virtual void apply() = 0;

  protected:
    MeshT* _mesh = nullptr;
};

template <class MeshT>
class FlipFacesModifier : public Modifier<MeshT> {
  public:
    FlipFacesModifier()
        : Modifier<MeshT>()
    {
    }

    FlipFacesModifier(MeshT* mesh)
        : Modifier<MeshT>(mesh)
    {
    }

    void apply() override
    {
        for (uint32_t i = 0; i < uint32_t(this->_mesh->indices.size()); i += 3)
        {
            auto i0 = this->_mesh->indices[i];
            auto i2 = this->_mesh->indices[i + 2];

            this->_mesh->indices[i] = i2;
            this->_mesh->indices[i + 2] = i0;
        }
    }
};

// Obviously, this modifier only works with meshes that contains tangent coords (MeshPNUT and MeshPNUUT).
template <class MeshT>
class GenTangentsModifier : public Modifier<MeshT> {
  public:
    GenTangentsModifier()
        : Modifier<MeshT>()
    {
    }

    GenTangentsModifier(MeshT* mesh)
        : Modifier<MeshT>(mesh)
    {
    }

    void apply() override
    {
        // Reset tangents before accumulating per-face contributions
        for (auto& v : this->_mesh->vertices)
        {
            v.tangent = glm::vec3(0.0f);
        }

        for (size_t i = 0; i < this->_mesh->indices.size(); i += 3)
        {
            auto i1 = this->_mesh->indices[i];
            auto i2 = this->_mesh->indices[i + 1];
            auto i3 = this->_mesh->indices[i + 2];

            auto& v0 = this->_mesh->vertices[i1];
            auto& v1 = this->_mesh->vertices[i2];
            auto& v2 = this->_mesh->vertices[i3];

            auto pos1 = v0.position;
            auto pos2 = v1.position;
            auto pos3 = v2.position;

            auto uv1 = v0.texCoord0;
            auto uv2 = v1.texCoord0;
            auto uv3 = v2.texCoord0;

            // Both edges and UV deltas must share the same origin (vertex 0)
            auto edge1 = pos2 - pos1;
            auto edge2 = pos3 - pos1;
            auto deltaUV1 = uv2 - uv1;
            auto deltaUV2 = uv3 - uv1;

            float denom = deltaUV1.x * deltaUV2.y - deltaUV2.x * deltaUV1.y;
            float f = (glm::abs(denom) < 1e-8f) ? 0.0f : 1.0f / denom;

            glm::vec3 t = f * (deltaUV2.y * edge1 - deltaUV1.y * edge2);

            // Accumulate so shared vertices are smoothed across neighbour faces
            v0.tangent += t;
            v1.tangent += t;
            v2.tangent += t;
        }

        // Gram-Schmidt orthogonalize against the normal and normalize
        for (auto& v : this->_mesh->vertices)
        {
            glm::vec3 t = v.tangent - v.normal * glm::dot(v.normal, v.tangent);
            v.tangent = (glm::length(t) > 1e-8f)
                            ? glm::normalize(t)
                            : glm::vec3(1.0f, 0.0f, 0.0f);
        }
    }
};

// This modifier requires meshes that contains positions, normals and tangents
template <class MeshT>
class ApplyTransformModifier : public Modifier<MeshT> {
  public:
    ApplyTransformModifier(const glm::mat4& transform)
        : Modifier<MeshT>(), _transform(transform)
    {
    }

    ApplyTransformModifier(MeshT* mesh, const glm::mat4& transform)
        : Modifier<MeshT>(mesh), _transform{transform}
    {
    }

    void apply() override
    {
        const glm::dmat3 linear(_transform);
        const auto normalMatrix = glm::transpose(glm::inverse(linear));
        for (auto& vertex : this->_mesh->vertices)
        {
            vertex.position = glm::vec3(_transform * glm::vec4(vertex.position, 1));
            if (vertex.normal != glm::vec3(0))
            {
                vertex.normal = glm::vec3(glm::normalize(normalMatrix * glm::dvec3(vertex.normal)));
            }
            if (vertex.tangent != glm::vec3(0))
            {
                vertex.tangent = glm::vec3(glm::normalize(linear * glm::dvec3(vertex.tangent)));
            }
        }
    }

  protected:
    glm::mat4 _transform;
};

// Bake a transform expressed in the mesh's parent space. Each submesh keeps
// its authored coordinate frame. Vertices shared across different frames may
// need distinct results, even when the submeshes overlap in the index buffer.
template <class MeshT>
class BakeGeometryTransformModifier : public Modifier<MeshT> {
  public:
    BakeGeometryTransformModifier(const glm::mat4& transform, std::vector<glm::mat4> frames)
        : _transform(transform), _frames(std::move(frames))
    {
    }

    void apply() override
    {
        auto& mesh = *this->_mesh;
        const auto determinant = glm::determinant(glm::dmat3(_transform));
        if (!std::isfinite(determinant) || determinant == 0)
        {
            throw std::invalid_argument("Baking requires an invertible linear transform");
        }
        if (_frames.empty() || _frames.size() != mesh.submeshes.size())
        {
            throw std::invalid_argument("Baking requires one coordinate frame per submesh");
        }
        if (std::all_of(_frames.begin(), _frames.end(), [&](const auto& frame)
            {
                return frame == _frames.front();
            }))
        {
            ApplyTransformModifier<MeshT>(&mesh, localTransform(_frames.front())).apply();
            return;
        }

        // Reuse a vertex within its coordinate frame. Separate only the vertex
        // domains that require different transforms.
        struct Domain {
            glm::mat4 frame;
            MeshT mesh;
            std::unordered_map<uint32_t, uint32_t> remap;
            size_t offset = 0;
        };
        std::vector<Domain> domains;
        std::vector<size_t> submeshDomains;
        std::vector<bool> referenced(mesh.vertices.size(), false);
        MeshT result;
        for (size_t sub = 0; sub < _frames.size(); ++sub)
        {
            auto domain = std::find_if(domains.begin(), domains.end(), [&](const Domain& item)
            {
                return item.frame == _frames[sub];
            });
            if (domain == domains.end())
            {
                domains.push_back({_frames[sub]});
                domain = std::prev(domains.end());
            }
            submeshDomains.push_back(static_cast<size_t>(domain - domains.begin()));
            const auto range = mesh.submeshes[sub];
            if (range.indexCount > std::numeric_limits<uint32_t>::max() - result.indices.size())
            {
                throw std::length_error("Baked mesh exceeds the 32-bit index limit");
            }
            result.submeshes.push_back({static_cast<uint32_t>(result.indices.size()), range.indexCount});
            for (size_t i = 0; i < range.indexCount; ++i)
            {
                const auto index = mesh.indices.at(static_cast<size_t>(range.firstIndex) + i);
                const auto [it, inserted] = domain->remap.try_emplace(index, static_cast<uint32_t>(domain->mesh.vertices.size()));
                if (inserted)
                {
                    domain->mesh.vertices.push_back(mesh.vertices.at(index));
                    referenced[index] = true;
                }
                result.indices.push_back(it->second);
            }
        }
        for (auto& domain : domains)
        {
            if (domain.mesh.vertices.size() > std::numeric_limits<uint32_t>::max() - result.vertices.size())
            {
                throw std::length_error("Baked mesh exceeds the 32-bit vertex limit");
            }
            ApplyTransformModifier<MeshT>(&domain.mesh, localTransform(domain.frame)).apply();
            domain.offset = result.vertices.size();
            result.vertices.insert(result.vertices.end(), domain.mesh.vertices.begin(), domain.mesh.vertices.end());
        }
        for (size_t sub = 0; sub < result.submeshes.size(); ++sub)
        {
            const auto range = result.submeshes[sub];
            const auto offset = static_cast<uint32_t>(domains[submeshDomains[sub]].offset);
            for (size_t i = 0; i < range.indexCount; ++i)
            {
                result.indices[range.firstIndex + i] += offset;
            }
        }
        // Unindexed vertices have no submesh frame. Keep them in mesh space.
        MeshT unindexed;
        for (size_t i = 0; i < referenced.size(); ++i)
        {
            if (!referenced[i])
            {
                unindexed.vertices.push_back(mesh.vertices[i]);
            }
        }
        if (unindexed.vertices.size() > std::numeric_limits<uint32_t>::max() - result.vertices.size())
        {
            throw std::length_error("Baked mesh exceeds the 32-bit vertex limit");
        }
        ApplyTransformModifier<MeshT>(&unindexed, _transform).apply();
        result.vertices.insert(result.vertices.end(), unindexed.vertices.begin(), unindexed.vertices.end());
        mesh = std::move(result);
    }

  private:
    glm::mat4 _transform;
    std::vector<glm::mat4> _frames;

    glm::mat4 localTransform(const glm::mat4& frame) const
    {
        if (frame == glm::mat4(1))
        {
            return _transform;
        }
        const glm::dmat4 basis(frame);
        const auto determinant = glm::determinant(basis);
        if (!std::isfinite(determinant) || determinant == 0)
        {
            throw std::invalid_argument("Cannot bake through a singular submesh frame");
        }
        return glm::mat4(glm::inverse(basis) * glm::dmat4(_transform) * basis);
    }
};

// A change of length units affects positions only.
template <class MeshT>
class ScalePositionsModifier : public Modifier<MeshT> {
  public:
    explicit ScalePositionsModifier(float factor) : _factor(factor)
    {
    }

    void apply() override
    {
        for (auto& vertex : this->_mesh->vertices)
        {
            vertex.position *= _factor;
        }
    }

  private:
    float _factor;
};

template <class MeshT>
class CenterGeometryModifier : public Modifier<MeshT> {
  public:
    using Modifier<MeshT>::_mesh;

    void apply() override
    {
        if (!_mesh)
        {
            return;
        }

        AABoundingBox<MeshT> bb(*_mesh);
        if (!bb.isValid())
        {
            return;
        }

        glm::vec3 center = bb.center();

        // Apply translation
        for (auto& v : _mesh->vertices)
        {
            v.position -= center;
        }
    }
};

template <class MeshT>
class PutOnFloorGeometryModifier : public Modifier<MeshT> {
  public:
    using Modifier<MeshT>::_mesh;

    void apply() override
    {
        if (!_mesh)
        {
            return;
        }

        AABoundingBox<MeshT> bb(*_mesh);
        if (!bb.isValid())
        {
            return;
        }

        // Apply translation
        for (auto& v : _mesh->vertices)
        {
            v.position.y -= bb.min().y;
        }
    }
};

// TODO: Code not tested
// Scale the mesh so that its size is no larger than the specified size.
template <class MeshT>
class NormalizeScaleModifier : public Modifier<MeshT> {
  public:
    using Modifier<MeshT>::_mesh;

    NormalizeScaleModifier(float target = 1.0f) : _target(target)
    {
    }

    void apply() override
    {
        if (!_mesh)
        {
            return;
        }

        AABoundingBox<MeshT> bb(*_mesh);
        if (!bb.isValid())
        {
            return;
        }

        glm::vec3 size = bb.size();
        float scale = _target / glm::compMax(glm::abs(size));

        for (auto& v : _mesh->vertices)
        {
            v.position *= scale;
        }
    }

  private:
    float _target;
};

// Swap the Y-up and Z-up axes
template <class MeshT>
class ConvertAxisModifier : public Modifier<MeshT> {
  public:
    using Modifier<MeshT>::_mesh;

    enum class Mode
    {
        YtoZ,
        ZtoY
    };

    ConvertAxisModifier(Mode mode)
        : _mode(mode)
    {
    }

    ConvertAxisModifier(Mode mode, bool normalizeDirections)
        : _mode(mode), _normalizeDirections(normalizeDirections)
    {
    }

    void apply() override
    {
        if (!_mesh)
        {
            return;
        }
        const auto convert = [this](const glm::vec3& v)
        {
            return _mode == Mode::YtoZ ? glm::vec3(v.x, v.z, -v.y) : glm::vec3(v.x, -v.z, v.y);
        };
        for (auto& v : _mesh->vertices)
        {
            v.position = convert(v.position);
            v.normal = convert(v.normal);
            v.tangent = convert(v.tangent);
            if (_normalizeDirections && v.normal != glm::vec3(0))
            {
                v.normal = glm::normalize(v.normal);
            }
            if (_normalizeDirections && v.tangent != glm::vec3(0))
            {
                v.tangent = glm::normalize(v.tangent);
            }
        }
    }

  private:
    Mode _mode;
    bool _normalizeDirections = true;
};

// TODO: Code not tested
// Recalculate the normals per triangle and average them.
template <class MeshT>
class RecalculateNormalsModifier : public Modifier<MeshT> {
  public:
    using Modifier<MeshT>::_mesh;

    void apply() override
    {
        if (!_mesh)
        {
            return;
        }

        // Clear normals
        for (auto& v : _mesh->vertices)
        {
            v.normal = glm::vec3(0.0f);
        }

        // Accumulate triangle normals
        for (size_t i = 0; i < _mesh->indices.size(); i += 3)
        {
            uint32_t i0 = _mesh->indices[i];
            uint32_t i1 = _mesh->indices[i + 1];
            uint32_t i2 = _mesh->indices[i + 2];

            auto& v0 = _mesh->vertices[i0];
            auto& v1 = _mesh->vertices[i1];
            auto& v2 = _mesh->vertices[i2];

            glm::vec3 n = glm::normalize(glm::cross(
                v1.position - v0.position,
                v2.position - v0.position));

            v0.normal += n;
            v1.normal += n;
            v2.normal += n;
        }

        // Normalize final normals
        for (auto& v : _mesh->vertices)
        {
            v.normal = glm::normalize(v.normal);
        }
    }
};

// TODO: Code not tested
// Move the geometry so that the new pivot is the origin.
template <class MeshT>
class BakePivotModifier : public Modifier<MeshT> {
  public:
    using Modifier<MeshT>::_mesh;

    BakePivotModifier(glm::vec3 pivot)
        : _pivot(pivot)
    {
    }

    void apply() override
    {
        if (!_mesh)
        {
            return;
        }

        for (auto& v : _mesh->vertices)
        {
            v.position -= _pivot;
        }
    }

  private:
    glm::vec3 _pivot;
};

// TODO: Code not tested
// Reverse the geometry on one or more axes
template <class MeshT>
class MirrorModifier : public Modifier<MeshT> {
  public:
    using Modifier<MeshT>::_mesh;

    MirrorModifier(bool mx, bool my, bool mz)
        : _mx(mx), _my(my), _mz(mz)
    {
    }

    void apply() override
    {
        if (!_mesh)
        {
            return;
        }

        glm::vec3 scale(
            _mx ? -1.0f : 1.0f,
            _my ? -1.0f : 1.0f,
            _mz ? -1.0f : 1.0f);

        for (auto& v : _mesh->vertices)
        {
            v.position *= scale;
            v.normal = glm::normalize(v.normal * scale);
            v.tangent = glm::normalize(v.tangent * scale);
        }
    }

  private:
    bool _mx, _my, _mz;
};

}
}
