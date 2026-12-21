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

#include <bg2e/draw/MaterialBase.hpp>
#include <bg2e/draw/DrawableUsage.hpp>
#include <bg2e/draw/FrameContext.hpp>
#include <bg2e/gpu/Mesh.hpp>
#include <bg2e/gpu/RayTracingMesh.hpp>
#include <bg2e/geo/modifiers.hpp>
#include <filesystem>

namespace bg2e::scene {
class DrawableComponent;
}

namespace bg2e::draw {
// Standard engine mesh: positions, normals, two UV sets and tangents.
// Geometry/materials are owned here; per-frame bindings belong to render passes.
class BG2E_API Drawable {
  public:
    using Mesh = geo::MeshPNUUT;
    using DrawMesh = gpu::MeshPNUUT;
    struct SubmeshAttributes {
        base::MaterialAttributes material;
        glm::mat4 transform{1.0f};
        std::string name;
        std::string groupName;
        bool visible = true;
    };
    using DrawFunction = std::function<void(MaterialBase&, const glm::mat4&, uint32_t)>;
    Drawable() = default;
    Drawable(const Drawable&) = delete;
    Drawable& operator=(const Drawable&) = delete;
    std::shared_ptr<Drawable> clone() const;

    DrawableUsage cacheUsage() const noexcept;
    DrawableResourceHandle resourceHandle() const;
    bool hasOwner() const noexcept
    {
        return !_ownerClaim.expired();
    }
    // Import provenance is separate from display name and export destination.
    void setImportSource(const std::filesystem::path& path)
    {
        _importSource = path.empty() ? path : std::filesystem::absolute(path).lexically_normal();
    }
    const std::filesystem::path& importSource() const noexcept
    {
        return _importSource;
    }
    bool isResourceClone() const noexcept
    {
        return _resourceClone;
    }
    uint64_t geometryVersion() const noexcept
    {
        return _geometryVersion;
    }

    void setMesh(std::shared_ptr<Mesh> mesh);
    void setMesh(Mesh* mesh)
    {
        setMesh(std::shared_ptr<Mesh>(mesh));
    }
    const std::shared_ptr<Mesh>& mesh() const
    {
        return _mesh;
    }
    void applyModifier(geo::Modifier<Mesh>* modifier);

    // Geometry-only preparation at a stopped graphics boundary. CPU mesh,
    // material identities and live bindings remain unchanged until publication.
    // Raster buffers and BLAS are prepared and exchanged as one version.
    class BG2E_API PreparedGeometry {
        friend class Drawable;
        const Drawable* owner = nullptr;
        Engine* engine = nullptr;
        const Mesh* source = nullptr;
        std::shared_ptr<DrawMesh> raster;
        std::vector<std::shared_ptr<gpu::RayTracingMesh>> tracing;
        bool tracingEnabled = false;

      public:
        PreparedGeometry() = default;
        PreparedGeometry(const PreparedGeometry&) = delete;
        PreparedGeometry& operator=(const PreparedGeometry&) = delete;
        PreparedGeometry(PreparedGeometry&&) noexcept = default;
        PreparedGeometry& operator=(PreparedGeometry&&) noexcept = default;

        size_t accelerationBytes() const;
        // Lifetime identity for deferred release ledgers. Payload bytes can be
        // reserved separately by commands that own multiple geometry versions.
        std::shared_ptr<const void> resourceOwner() const
        {
            return raster;
        }

    };
    PreparedGeometry prepareGeometry(const Mesh& data) const;
    bool canExchangeGeometry(const PreparedGeometry& prepared) const noexcept;
    // Exchange raster bindings and their dependent BLAS. Caller publishes CPU data once per shared
    // Mesh and drains outstanding submissions (or retains displaced bindings
    // until their completion) before discarding the exchanged state.
    bool exchangeGeometry(PreparedGeometry& prepared) noexcept;
    void load(Engine* engine, std::function<void()> onTextureLoaded = nullptr);
    // An explicit context extends image reuse across multiple Drawables. The
    // convenience overload creates one context for this Drawable's materials.
    void load(Engine* engine, ImageLoadContext& context, std::function<void()> onTextureLoaded = nullptr);
    void reload();
    void updateMaterials(std::function<void()> onTextureLoaded = nullptr);
    void updateMaterials(ImageLoadContext& context, std::function<void()> onTextureLoaded = nullptr);
    // Synchronous for uncached geometry. Cached resources warn and stay resident;
    // use the cache's explicit unload after releasing all logical users.
    void cleanup();
    bool isLoaded() const
    {
        return _loaded;
    }
    Engine* engine() const
    {
        return _engine;
    }
    std::shared_ptr<DrawMesh> drawMesh() const
    {
        return _drawMesh;
    }
    std::shared_ptr<MaterialBase> drawMaterial(uint32_t index) const
    {
        return _materials.at(index);
    }
    const std::vector<std::shared_ptr<MaterialBase>>& materials() const
    {
        return _materials;
    }

    void setMaterial(const base::MaterialAttributes& value, uint32_t index = 0);
    base::MaterialAttributes& material(uint32_t index = 0);
    const base::MaterialAttributes& material(uint32_t index = 0) const;
    void iterateMaterials(std::function<void(base::MaterialAttributes&)> operation);

    // Stored CPU definition, independent of material()'s live alias after loading.
    // Editing it does not update an existing GPU material. Initial load uses it;
    // cleanup retains its existing behavior of snapshotting live state into it.
    base::MaterialAttributes& materialDefinition(uint32_t index = 0);
    const base::MaterialAttributes& materialDefinition(uint32_t index = 0) const;

    void setSubmeshTransform(const glm::mat4& value, uint32_t index = 0)
    {
        _attributes.at(index).transform = value;
    }
    void setSubmeshName(const std::string& value, uint32_t index = 0)
    {
        _attributes.at(index).name = value;
    }
    void setSubmeshGroupName(const std::string& value, uint32_t index = 0)
    {
        _attributes.at(index).groupName = value;
    }
    void setSubmeshVisibility(bool value, uint32_t index = 0)
    {
        _attributes.at(index).visible = value;
    }
    glm::mat4 localSubmeshTransform(uint32_t index = 0) const
    {
        return _attributes.at(index).transform;
    }
    glm::mat4 submeshTransform(uint32_t index = 0) const
    {
        return _transform * localSubmeshTransform(index);
    }
    const std::string& submeshName(uint32_t index = 0) const
    {
        return _attributes.at(index).name;
    }
    const std::string& submeshGroupName(uint32_t index = 0) const
    {
        return _attributes.at(index).groupName;
    }
    bool submeshVisibility(uint32_t index = 0) const
    {
        return _attributes.at(index).visible;
    }
    uint32_t submeshesCount() const
    {
        return uint32_t(_attributes.size());
    }
    geo::Submesh submeshData(uint32_t index = 0) const
    {
        return _mesh->submeshes.at(index);
    }
    void setTransform(const glm::mat4& transform)
    {
        _transform = transform;
    }
    const glm::mat4& transform() const
    {
        return _transform;
    }
    glm::mat4& transform()
    {
        return _transform;
    }
    void setName(const std::string& name);
    const std::string& name() const
    {
        return _name;
    }

    void setRayTracingEnabled(bool value)
    {
        _rayTracingEnabled = value;
    }
    bool authoredRayTracingEnabled() const
    {
        return _rayTracingEnabled;
    }
    bool rayTracingEnabled() const;
    const std::vector<std::shared_ptr<gpu::RayTracingMesh>>& rayTracingMeshes() const
    {
        return _tracing;
    }
    std::shared_ptr<gpu::RayTracingMesh> rayTracingMesh(uint32_t index) const
    {
        return _tracing.at(index);
    }
    void draw(const FrameContext& frame, const DrawFunction& bind) const;
    void drawSubmesh(const FrameContext& frame, uint32_t index, const DrawFunction& bind) const;

  private:
    friend class DrawableCache;
    friend class bg2e::scene::DrawableComponent;
    std::weak_ptr<const void> _ownerClaim;
    uint64_t _geometryVersion = 1;
    std::filesystem::path _importSource;
    bool _resourceClone = false;
    std::weak_ptr<detail::DrawableCacheEntry> _cacheEntry;

    static void validateMesh(const Mesh& mesh);
    void buildDrawMesh();
    void buildRayTracingMeshes();
    std::shared_ptr<Mesh> _mesh;
    std::vector<SubmeshAttributes> _attributes;
    glm::mat4 _transform{1.0f};
    std::string _name;
    Engine* _engine = nullptr;
    std::shared_ptr<DrawMesh> _drawMesh;
    std::vector<std::shared_ptr<MaterialBase>> _materials;
    std::vector<std::shared_ptr<gpu::RayTracingMesh>> _tracing;
    bool _rayTracingEnabled = true;
    bool _loaded = false;
};
}
