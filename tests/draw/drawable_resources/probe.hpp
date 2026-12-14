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

#include <bg2e/draw/Drawable.hpp>
#include <bg2e/draw/DrawableCache.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/BoundingBox.hpp>
#include <bg2e/scene/Node.hpp>
#include <bg2e/math/glm.hpp>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

namespace bg2e::draw::tests {

// Call with an initialized Engine while scene/background work is stopped.
// No shader, renderer, UI or active frame is needed.
inline void runDrawableResourceProbe(Engine& engine)
{
    auto mesh = std::make_shared<Drawable::Mesh>();
    mesh->vertices.resize(6);
    const std::array<glm::vec3, 6> positions = {glm::vec3(-1, 0, 0), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0),
        glm::vec3(1, 0, 0), glm::vec3(2, 0, 0), glm::vec3(2, 1, 0)};
    for (size_t i = 0; i < positions.size(); ++i)
    {
        mesh->vertices[i] = {positions[i], {0, 0, 1}, {0, 0}, {1, 1}, {1, 0, 0}};
    }
    mesh->indices = {0, 1, 2, 3, 4, 5};
    mesh->submeshes = {{0, 3}, {3, 3}};
    auto source = std::make_shared<Drawable>();
    source->setMesh(mesh);
    source->setSubmeshName("first", 0);
    source->setSubmeshGroupName("group", 1);
    source->setSubmeshTransform(glm::translate(glm::mat4(1), glm::vec3(5, 0, 0)), 1);
    source->material(0).setRoughnessChannel(2);
    source->material(0).setRoughnessUVSet(1);
    source->material(0).setAlphaCutoff(0.3f);
    source->load(&engine);

    gpu::ImageDescription description;
    description.debugName = "drawable-resources-description-image";
    description.size = {4, 4};
    description.mipLevels = 3;
    description.usage = gpu::ImageUsage::Sampled | gpu::ImageUsage::TransferSrc | gpu::ImageUsage::TransferDst;
    description.debugName = "drawable-resources-image-image";
    auto image = engine.device()->createImage(description);
    for (uint32_t mip = 0; mip < 3; ++mip)
    {
        const auto extent = image->mipExtent(mip);
        std::vector<uint8_t> pixels(size_t(extent.width) * extent.height * 4, uint8_t(40 + mip * 30));
        image->upload({pixels.data(), pixels.size(), size_t(extent.width) * 4, mip, 0});
    }
    auto texture = std::make_shared<Texture>(&engine);
    auto settings = std::make_shared<base::Texture>();
    texture->load(settings, image);
    source->drawMaterial(0)->setTexture(TextureSlot::Albedo, texture);
    struct Pixel final : base::ProceduralTextureGenerator {
        Pixel() : ProceduralTextureGenerator(1, 1, 4)
        {
        }

        uint8_t* generate() override
        {
            return new uint8_t[4]{40, 90, 150, 255};
        }

        std::string imageIdentifier() override
        {
            return "drawable-resource-probe-pixel";
        }
    };
    auto procedural = std::make_shared<MaterialBase>(&engine);
    procedural->materialAttributes().setAlbedoTexture(std::make_shared<base::Texture>(std::make_shared<Pixel>()));
    procedural->setUseTextureCache(true);
    procedural->updateTextures();
    for (const auto& material : {source->drawMaterial(0), procedural})
    {
        const auto previous = material->useTextureCache();
        const auto original = material->albedoTexture();
        for (int pass = 0; pass < 3; ++pass)
        {
            material->setUseTextureCache(true);
            auto preview = material->snapshot();
            preview->setUseTextureCache(true);
            preview->updateTextures();
            material->setUseTextureCache(previous);
            if (preview->albedoTexture()->image() != original->image() ||
                preview->materialAttributes().albedoTexture() == material->materialAttributes().albedoTexture() ||
                material->useTextureCache() != previous)
            {
                throw std::runtime_error("Material snapshot lost a non-file image or shared editable settings");
            }
        }
    }
    const auto originalRaster = source->drawMesh();
    const auto originalTracing = source->rayTracingMeshes();
    source->setRayTracingEnabled(false); // Already-built geometry must still clone.
    auto copy = source->clone();
    if (copy->mesh() == source->mesh() || copy->drawMesh() == originalRaster ||
        copy->drawMesh()->vertexBuffer() == originalRaster->vertexBuffer() ||
        copy->drawMesh()->indexBuffer() == originalRaster->indexBuffer() ||
        copy->drawMaterial(0) == source->drawMaterial(0) || copy->material(0).roughnessChannel() != 2 ||
        copy->material(0).roughnessUVSet() != 1 || copy->submeshName(0) != "first" || copy->submeshGroupName(1) != "group")
    {
        throw std::runtime_error("Drawable clone shares mutable geometry/material state or lost metadata");
    }
    for (size_t submesh = 0; submesh < source->materials().size(); ++submesh)
    {
        for (size_t slot = 0; slot < 6; ++slot)
        {
            const auto original = source->drawMaterial(uint32_t(submesh))->texture(TextureSlot(slot));
            const auto cloned = copy->drawMaterial(uint32_t(submesh))->texture(TextureSlot(slot));
            if (original == cloned || original->image() == cloned->image() || original->sampler() == cloned->sampler())
            {
                throw std::runtime_error("Drawable clone shares a GPU texture/sampler");
            }
        }
    }
    for (uint32_t mip = 0; mip < 3; ++mip)
    {
        std::vector<uint8_t> pixels;
        copy->drawMaterial(0)->albedoTexture()->image()->readPixels(pixels, {mip, 1, 0, 1});
        if (pixels.empty() || !std::all_of(pixels.begin(), pixels.end(), [mip](uint8_t value)
            {
                return value == uint8_t(40 + mip * 30);
            }))
        {
            throw std::runtime_error("Drawable clone lost authored mip pixels");
        }
    }
    std::vector<uint8_t> changed(4, 200);
    image->upload({changed.data(), changed.size(), 4, 2, 0});
    std::vector<uint8_t> unchanged;
    copy->drawMaterial(0)->albedoTexture()->image()->readPixels(unchanged, {2, 1, 0, 1});
    if (unchanged != std::vector<uint8_t>(4, 100))
    {
        throw std::runtime_error("Editing original texture changed clone pixels");
    }
    source->mesh()->vertices[0].position.x = 99;
    source->material(0).setRoughness(0.1f);
    source->material(0).albedoTexture()->setMinFilter(base::Texture::FilterNearest);
    source->reload();
    if (copy->mesh()->vertices[0].position.x != -1 || copy->drawMesh()->meshData().vertices[0].position.x != -1 ||
        copy->material(0).roughness() == 0.1f || copy->material(0).albedoTexture() == source->material(0).albedoTexture())
    {
        throw std::runtime_error("Editing original changed cloned CPU/material data");
    }
    for (size_t i = 0; i < copy->rayTracingMeshes().size(); ++i)
    {
        const auto cloned = copy->rayTracingMesh(uint32_t(i));
        if (!cloned->isBuilt() || cloned == originalTracing.at(i) ||
            cloned->description().vertexBuffer != copy->drawMesh()->vertexBuffer())
        {
            throw std::runtime_error("Drawable clone did not rebuild independent tracing geometry");
        }
    }
    auto component = std::make_shared<scene::DrawableComponent>(copy);
    if (component->drawable() != copy)
    {
        throw std::runtime_error("DrawableComponent lost the owned drawable");
    }
    auto node = std::make_shared<scene::Node>();
    node->addComponent(component);
    scene::BoundingBox bounds(node.get());
    if (!bounds.isValid() || bounds.max().x != 7)
    {
        throw std::runtime_error("Draw component bounds lost its submesh transform");
    }
    copy->setSubmeshVisibility(false, 1);
    scene::BoundingBox visibleBounds(node.get());
    if (visibleBounds.max().x != 0)
    {
        throw std::runtime_error("Draw component bounds ignored submesh visibility");
    }
    auto clonedComponent = std::dynamic_pointer_cast<scene::DrawableComponent>(component->clone());
    if (clonedComponent->drawable() == copy || clonedComponent->drawable()->mesh() == copy->mesh())
    {
        throw std::runtime_error("DrawableComponent clone shared the draw connector");
    }
    if (const auto cleared = clonedComponent->clearDrawable(); !cleared.ok())
    {
        throw std::runtime_error("Could not clear the cloned drawable: " + cleared.message);
    }
    if (const auto cleared = component->clearDrawable(); !cleared.ok())
    {
        throw std::runtime_error("Could not clear the original drawable: " + cleared.message);
    }
    source->drawMaterial(0)->setTexture(TextureSlot::Albedo, texture);
    source->drawMaterial(1)->setTexture(TextureSlot::Albedo, procedural->albedoTexture());
    auto cache = engine.createDrawableCache();
    auto registered = cache->registerProcedural(source, "drawable-resources-preview");
    if (!registered)
    {
        throw std::runtime_error(registered.diagnostic.message);
    }
    for (int pass = 0; pass < 3; ++pass)
    {
        source->drawMaterial(0)->setUseTextureCache(true);
        source->drawMaterial(1)->setUseTextureCache(true);
        scene::DrawableInstanceComponent instance;
        if (const auto bound = instance.setResource(*cache, registered.handle); !bound.ok())
        {
            throw std::runtime_error(bound.message);
        }
        instance.setMaterial(source->material(0), 0);
        instance.setMaterial(source->material(1), 1);
        instance.prepareResources(engine);
        if (!instance.resourcesLoaded() || instance.drawMaterial(0)->albedoTexture()->image() != texture->image() ||
            instance.drawMaterial(0)->albedoTexture()->sampler() == texture->sampler() ||
            instance.drawMaterial(1)->albedoTexture()->base()->type() != base::Texture::TypeProcedural)
        {
            throw std::runtime_error("Instance lost its memory-backed or procedural texture");
        }
        source->drawMaterial(0)->setUseTextureCache(false);
        source->drawMaterial(1)->setUseTextureCache(false);
    }
    if (!cache->unload(registered.handle))
    {
        throw std::runtime_error("A preview retained shared geometry after destruction");
    }
    source->cleanup();
    copy->cleanup();
}

}
