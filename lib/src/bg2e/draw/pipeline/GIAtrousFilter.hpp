/*
 *    business grade graphic engine (bg2e engine)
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

// Based on "Edge-Avoiding À-Trous Wavelet Transform for fast Global
// Illumination Filtering" (HPG 2010) by Holger Dammertz, Daniel Sewtz,
// Johannes Hanika, and Hendrik P.A. Lensch.
// Filters only linear indirect GI using camera depth or chart-isolated UV
// surface positions as geometric guides, without receiver albedo.

#pragma once

#include <bg2e/draw/pipeline/TemporaryResourcePool.hpp>
#include <bg2e/math/glm.hpp>
#include <filesystem>

namespace bg2e::draw::pipeline {
class GIAtrousFilter {
  public:
    enum class Profile { Camera, Atlas };

    GIAtrousFilter(gpu::Device& device, gpu::BackendType backend,
        const std::filesystem::path& shaderRoot, Profile profile);

    struct Invocation {
        // Retain through the owning frame slot's GPU retirement.
        std::shared_ptr<gpu::Image> scratch;
        std::array<std::shared_ptr<TemporaryBindings>, 4> passes;
    };

    void collect();
    void record(gpu::CommandBuffer& command, Invocation& invocation, gpu::Image& signal,
        gpu::Image& normal, gpu::Image& depthOrPosition, const glm::mat4& inverseViewProjection,
        gpu::Image* charts = nullptr);

  private:
    Profile _profile;
    TemporaryResourcePool _pool;
    std::shared_ptr<gpu::Sampler> _nearest;
    std::shared_ptr<gpu::PipelineLayout> _layout;
    std::shared_ptr<gpu::ShaderModule> _shader;
    std::shared_ptr<gpu::ComputePipeline> _pipeline;
};
}
