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

#include "bake/batch/probe.hpp"
#include "bake/cli/probe.hpp"
#include "bake/contracts/probe.hpp"
#include "bake/output/probe.hpp"
#include "bake/uv_surface/probe.hpp"
#include "draw/advanced_integration/probe.hpp"
#include "draw/db_levels/probe.hpp"
#include "draw/settings_codec/probe.hpp"
#include "draw/temporal/probe.hpp"
#include "draw/temporal_surface/correspondence_probe.hpp"
#include "draw/temporal_surface/rigid_probe.hpp"
#include "draw/transparent_regions/probe.hpp"
#include "draw/upscaling/probe.hpp"
#include "gpu/advanced_tracing/probe.hpp"
#include "utils/blue_noise/probe.hpp"

#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <string_view>

int main(int argc, char** argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: test_contract_probes PROBE SCRATCH\n";
        return 2;
    }
    const std::filesystem::path scratch(argv[2]);
    using namespace bg2e;
    const std::map<std::string_view, std::function<void()>> probes{
        {"bake_contracts", bake::tests::runContractsProbe},
        {"bake_output", bake::tests::runBakePixelConversionProbe},
        {"bake_publication", [&] { bake::tests::runBakePublicationProbe(scratch); }},
        {"bake_uv_contracts", bake::tests::runUvSurfaceCpuProbe},
        {"bake_cli", [&] { draw_lightmap_generator::tests::runDrawLightmapCliProbe(scratch / "cli"); }},
        {"draw_advanced_settings", draw::tests::runAdvancedSettingsProbe},
        {"draw_db_representation", [&] { draw::tests::runSceneRepresentationProbe(scratch); }},
        {"draw_motion_vectors", draw::tests::runMotionVectorReferenceProbe},
        {"draw_settings", draw::tests::runSettingsCodecProbe},
        {"draw_temporal_settings", draw::tests::runTemporalAdaptiveSettingsCodecProbe},
        {"draw_temporal_correspondence", draw::tests::runTemporalCorrespondenceProbe},
        {"draw_temporal_chronology", draw::tests::runTemporalCorrespondenceChronologyProbe},
        {"draw_temporal_rigid", draw::tests::runRigidSurfaceReferenceProbe},
        {"draw_transparent_regions", draw::tests::runTransparentRegionProbe},
        {"draw_application_upscaler", [] {
            draw::upscaling_probe::ApplicationUpscaler upscaler;
            if (upscaler.identifier() != "application.resampler.v1" || !upscaler.enabled() ||
                upscaler.calls() != 0)
            {
                throw std::runtime_error("Application upscaler has an unexpected initial state");
            }
            upscaler.setEnabled(false);
            if (upscaler.enabled())
            {
                throw std::runtime_error("Application upscaler did not disable");
            }
        }},
        {"gpu_mesh_debug_names", gpu::tests::runMeshDebugNameProbe},
        {"gpu_resource_array_capacity", gpu::tests::runResourceArrayCapacityProbe},
        {"utils_blue_noise", utils::tests::checkBlueNoiseCpu}
    };
    try
    {
        probes.at(argv[1])();
    }
    catch (const std::exception& error)
    {
        std::cerr << argv[1] << ": " << error.what() << '\n';
        return 1;
    }
    return 0;
}
