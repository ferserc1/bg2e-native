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

#include "bake/assembly/probe.hpp"
#include "draw/acceleration_reuse/probe.hpp"
#include "draw/advanced_integration/probe.hpp"
#include "draw/bindings/probe.hpp"
#include "draw/composer_io/gpu.hpp"
#include "draw/db_levels/probe.hpp"
#include "draw/denoise/probe.hpp"
#include "draw/deferred/probe.hpp"
#include "draw/drawable_resources/probe.hpp"
#include "draw/environment/probe.hpp"
#include "draw/resource_io/probe.hpp"
#include "draw/resource_pools/probe.hpp"
#include "draw/rt_reflections/probe.hpp"
#include "draw/rtao/probe.hpp"
#include "draw/rtgi/probe.hpp"
#include "draw/shadow_bindings/probe.hpp"
#include "draw/soft_shadows/probe.hpp"
#include "draw/temporal/adaptive_probe.hpp"
#include "draw/temporal/footprint_probe.hpp"
#include "draw/temporal/probe.hpp"
#include "draw/temporal/reprojection_probe.hpp"
#include "draw/temporal_invalidation/probe.hpp"
#include "draw/temporal_surface/probe.hpp"
#include "draw/tracing_tables/probe.hpp"
#include "draw/upscaling/opaque_motion_probe.hpp"
#include "gpu/advanced_tracing/probe.hpp"
#include "utils/blue_noise/probe.hpp"

#include <bg2e/draw/Engine.hpp>
#include <bg2e/draw/RendererDeferred.hpp>
#include <bg2e/gpu/Factory.hpp>

#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <string_view>

namespace {

void checkDeferredComposition(bg2e::draw::Engine& engine, const std::filesystem::path& shaders)
{
    using namespace bg2e;
    const auto extent = gpu::Size2D{128, 64};
    for (const bool overlapping : {false, true})
    {
        draw::RendererConfiguration configuration;
        configuration.outputExtent = configuration.internalExtent = extent;
        auto pass = std::make_shared<draw::tests::CountingGBuffer>(shaders);
        configuration.layers = {{pass, {extent, extent, pass->contract()}}};
        configuration.indirectLighting = draw::IndirectLightingMode::AmbientOcclusion;
        draw::RendererDeferred renderer(shaders);
        renderer.initialize(engine, configuration);
        renderer.ambientOcclusion()->setEnabled(false);
        renderer.reflections()->setEnabled(false);
        renderer.attachScene(draw::tests::deferredProbeScene(engine, overlapping));
        renderer.setCamera(glm::mat4(1), glm::mat4(1));

        gpu::ImageDescription description;
        description.debugName = "ctest-deferred-composition-output";
        description.size = extent;
        description.format = configuration.outputFormat;
        description.usage = gpu::ImageUsage::Sampled | gpu::ImageUsage::ColorAttachment |
            gpu::ImageUsage::TransferSrc;
        auto target = engine.device()->createImage(description);
        renderer.prepareFrame();
        auto command = engine.device()->graphicsQueue().createCommandBuffer("ctest-deferred-composition");
        command->begin();
        draw::FrameContext frame{engine, *command, *target, extent, 1, 0, 0, 0, 0};
        renderer.update(frame);
        auto linear = renderer.recordLinear(frame);
        renderer.recordFinal(frame, *linear);
        command->end();
        engine.device()->graphicsQueue().submit(command.get());
        engine.device()->waitIdle();
        std::vector<uint8_t> pixels;
        target->readPixels(pixels, {}, gpu::ImageLayout::ShaderReadOnly);
        draw::tests::checkDeferredCenter(pixels, extent, overlapping);
        draw::tests::checkDeferredReceiverDepth(*pass);
        renderer.cleanup();
    }
}

}

int main(int argc, char** argv)
{
    if (argc < 5 || argc > 6)
    {
        std::cerr << "Usage: test_device_probes PROBE BACKEND SHADERS SCRATCH [ASSET]\n";
        return 2;
    }
    using namespace bg2e;
    using namespace bg2e::draw::tests;
    const std::filesystem::path shaders(argv[3]);
    const std::filesystem::path scratch(argv[4]);
    const std::filesystem::path asset = argc == 6 ? argv[5] : "";
    try
    {
        draw::EngineConfig config;
        config.backend = std::string_view(argv[2]) == "metal" ? gpu::BackendType::Metal : gpu::BackendType::Vulkan;
        config.applicationName = "bg2e CTest GPU probe";
        auto backend = gpu::Factory::acquireBackend(config.backend);
        draw::Engine engine;
        engine.init(gpu::Size2D{128, 64}, *backend, config);
        const std::map<std::string_view, std::function<bool()>> probes{
            {"bake_assembly", [&] { bake::tests::runStandaloneAssemblyProbe(engine, scratch); return true; }},
            {"draw_acceleration_reuse", [&] { return runAccelerationReuseProbe(engine); }},
            {"draw_bindings", [&] { runDrawQueueProbe(engine); return true; }},
            {"draw_composer_clone", [&] { runComposerCloneProbe(engine, scratch); return true; }},
            {"draw_db_load", [&] { runDrawSceneLoadProbe(engine, asset); return true; }},
            {"draw_deferred_composition", [&] { checkDeferredComposition(engine, shaders); return true; }},
            {"draw_denoise", [&] { return runDenoiseProbe(engine, shaders); }},
            {"draw_drawable_resources", [&] { runDrawableResourceProbe(engine); return true; }},
            {"draw_environment", [&] { runEnvironmentProbe(engine, shaders, scratch / "missing.hdr"); return true; }},
            {"draw_environment_sdr", [&] { runSdrEnvironmentProbe(engine, shaders, scratch / "sky.png"); return true; }},
            {"draw_resource_io", [&] { runCompleteResourceIoProbe(engine, scratch); return true; }},
            {"draw_resource_pools", [&] { return runTemporaryResourcePoolProbe(engine); }},
            {"draw_rt_reflections", [&] { return runRTReflectionsProbe(engine, shaders); }},
            {"draw_rtao", [&] { return runRTAOProbe(engine, shaders); }},
            {"draw_rtgi", [&] { return runRTGIProbe(engine, shaders); }},
            {"draw_shadow_bindings", [&] { return runShadowBindingProbe(engine); }},
            {"draw_shadow_table", [&] { runShadowTableProbe(engine); return true; }},
            {"draw_smaa", [&] { return runSMAAProbe(engine, shaders); }},
            {"draw_temporal_adaptive", [&] { return runAdaptiveTemporalProbe(engine, shaders); }},
            {"draw_temporal_footprint", [&] { return runTemporalFootprintProbe(engine, shaders); }},
            {"draw_temporal_invalidation", [&] { return runTemporalInvalidationProbe(engine, shaders); }},
            {"draw_temporal_metadata", [&] { return runTemporalMetadataProbe(engine, shaders); }},
            {"draw_temporal_queued", [&] { return runQueuedTemporalReprojectionProbe(engine, shaders); }},
            {"draw_temporal_reprojection", [&] { return runTemporalReprojectionProbe(engine, shaders); }},
            {"draw_temporal_surface", [&] { return runTemporalSurfaceProbe(engine, shaders); }},
            {"draw_tracing_tables", [&] { return runTracingTableProbe(engine); }},
            {"draw_upscaling_motion", [&] { return draw::upscaling_probe::runOpaqueMotionProbe(engine, shaders); }},
            {"gpu_advanced_tracing", [&] { return gpu::tests::runAdvancedTracingProbe(*engine.device(), config.backend, shaders); }},
            {"utils_blue_noise_gpu", [&] { return utils::tests::checkBlueNoiseGpu(*engine.device(), config.backend, shaders); }}
        };
        bool supported;
        try
        {
            supported = probes.at(argv[1])();
        }
        catch (...)
        {
            engine.cleanup();
            throw;
        }
        engine.cleanup();
        if (!supported)
        {
            std::cout << "BG2E_CTEST_SKIP: Probe requires an unavailable capability\n";
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << argv[1] << ": " << error.what() << '\n';
        return 1;
    }
    return 0;
}
