find_package(Python3 REQUIRED COMPONENTS Interpreter)
option(BG2E_RUN_INTERACTIVE_TESTS "Enable CTest entries requiring manual interaction" OFF)

set(test_composer_dir "${PROJECT_SOURCE_DIR}/apps/bg2e_composer/src")
set(test_cli_dir "${PROJECT_SOURCE_DIR}/apps/lightmap_generator/src")
set(test_backend vulkan)
if(APPLE)
    set(test_backend metal)
endif()

# Share one copy of Composer code among the probes that exercise app internals.
get_target_property(test_composer_sources bg2e_composer SOURCES)
list(REMOVE_ITEM test_composer_sources "${test_composer_dir}/main.cpp")
add_library(bg2e_test_composer STATIC ${test_composer_sources})
target_include_directories(bg2e_test_composer PUBLIC "${test_composer_dir}" PRIVATE
    "${BG2E_INCLUDE_PATH}" ${VULKAN_INCLUDE_PATH} ${SDL2_INCLUDE_DIRS})
target_link_libraries(bg2e_test_composer PRIVATE ${BG2E_LIB_TARGET} ${SDL2_LIBRARIES})
if(MSVC)
    get_target_property(test_msvc_runtime ${BG2E_LIB_TARGET} MSVC_RUNTIME_LIBRARY)
    if(test_msvc_runtime)
        set_property(TARGET bg2e_test_composer PROPERTY MSVC_RUNTIME_LIBRARY "${test_msvc_runtime}")
    endif()
endif()

function(bg2e_test_target name source)
    cmake_parse_arguments(TEST "GPU;COMPOSER" "" "SOURCES" ${ARGN})
    if(TEST_GPU)
        bundle_app(TARGET_NAME ${name} SOURCES "${source}" ${TEST_SOURCES})
    else()
        add_executable(${name} "${source}" ${TEST_SOURCES})
        set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PRODUCT_DIR}")
        target_include_directories(${name} PRIVATE "${BG2E_INCLUDE_PATH}" ${VULKAN_INCLUDE_PATH})
        target_link_libraries(${name} PRIVATE ${BG2E_LIB_TARGET})
        if(WIN32)
            bg2e_stage_engine_runtime(APP_TARGET ${name} ENGINE_TARGET ${BG2E_LIB_TARGET})
        elseif(APPLE)
            get_filename_component(test_sdl_library_dir "${SDL2_LIBRARY}" DIRECTORY)
            set_property(TARGET ${name} APPEND PROPERTY BUILD_RPATH
                "${test_sdl_library_dir}" "${VULKAN_SDK}/lib")
        endif()
    endif()
    if(TEST_COMPOSER)
        target_link_libraries(${name} PRIVATE bg2e_test_composer)
    endif()
endfunction()

function(bg2e_register_test name target label)
    cmake_parse_arguments(TEST "" "FIXTURE_DIR;SKIP_CODE" "ARGS" ${ARGN})
    add_test(NAME ${name} COMMAND ${CMAKE_COMMAND}
        "-DTEST_PROGRAM=$<TARGET_FILE:${target}>"
        "-DTEST_ARGUMENTS=${TEST_UNPARSED_ARGUMENTS}"
        "-DTEST_FIXTURE_DIR=${TEST_FIXTURE_DIR}"
        "-DTEST_SKIP_CODE=${TEST_SKIP_CODE}"
        "-DTEST_SCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/scratch"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/RunCTestProbe.cmake")
    set_tests_properties(${name} PROPERTIES LABELS "${label}" TIMEOUT 300
        SKIP_REGULAR_EXPRESSION "BG2E_CTEST_SKIP:")
    if(label STREQUAL "gpu")
        set_tests_properties(${name} PROPERTIES RESOURCE_LOCK bg2e_gpu)
    endif()
endfunction()

function(bg2e_cpp_test name source)
    cmake_parse_arguments(TEST "GPU;COMPOSER" "" "ARGS;SOURCES" ${ARGN})
    set(label cpu)
    set(flags)
    if(TEST_GPU)
        set(label gpu)
        list(APPEND flags GPU)
    endif()
    if(TEST_COMPOSER)
        list(APPEND flags COMPOSER)
    endif()
    bg2e_test_target(${name} "${source}" ${flags} SOURCES ${TEST_SOURCES})
    bg2e_register_test(${name} ${name} ${label} ${TEST_ARGS})
endfunction()

bg2e_test_target(physics_world physics/world.cpp COMPOSER)
bg2e_register_test(physics_world physics_world physics)

foreach(probe IN ITEMS command_memento workspace_shortcuts)
    bg2e_cpp_test(app_${probe} "app/${probe}/main.cpp")
endforeach()
bg2e_cpp_test(app_workspace_transition app/workspace_transition/main.cpp COMPOSER)
bg2e_cpp_test(db_scene_resources db/scene_resources/probe.cpp ARGS @scratch@)
bg2e_cpp_test(ui_json_value_draft ui/json_value_draft/main.cpp)
bg2e_cpp_test(ui_library_widgets ui/library_widgets/main.cpp)
bg2e_cpp_test(composer_open_library draw/composer_library/open_library.cpp COMPOSER)
bg2e_cpp_test(composer_library_replay draw/composer_library/replay.cpp GPU COMPOSER
    ARGS "${PROJECT_SOURCE_DIR}/assets/test_lib/test" @scratch@)
# Load the actual starter module explicitly, outside every host's plugin search path.
set(starter "${PROJECT_SOURCE_DIR}/scripts/templates/application")
add_library(sdk_starter_plugin MODULE "${starter}/plugin/src/ApplicationPlugin.cpp"
    "${starter}/plugin/src/AxisRotateComponent.cpp")
get_target_property(starter_profile ${BG2E_LIB_TARGET} BG2E_SDK_INCLUDE_DIRECTORY)
target_include_directories(sdk_starter_plugin PRIVATE "${starter_profile}" "${starter}/plugin/src"
    "${BG2E_INCLUDE_PATH}" ${VULKAN_INCLUDE_PATH} ${SDL2_INCLUDE_DIRS})
target_compile_definitions(sdk_starter_plugin PRIVATE BG2E_PLUGIN_BUILD)
target_link_libraries(sdk_starter_plugin PRIVATE ${BG2E_LIB_TARGET})
set_target_properties(sdk_starter_plugin PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/starter")
if(MSVC AND test_msvc_runtime)
    set_property(TARGET sdk_starter_plugin PROPERTY MSVC_RUNTIME_LIBRARY "${test_msvc_runtime}")
endif()
# Keep the packaged test catalog out of the shared application directory.
bundle_app(TARGET_NAME sdk_starter_library SOURCES draw/composer_library/sdk.cpp
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/starter-host")
bundle_resources(TARGET_NAME sdk_starter_library SRC_PATH "${starter}/content/library" SUBPATH library)
target_include_directories(sdk_starter_library PRIVATE "${PROJECT_SOURCE_DIR}/doc/tutorials/sdk")
bg2e_register_test(sdk_starter_library sdk_starter_library gpu
    "$<TARGET_FILE:sdk_starter_plugin>" "${starter}/content/library" @scratch@)
add_dependencies(sdk_starter_library sdk_starter_plugin)

bg2e_cpp_test(draw_composer_document draw/composer_io/document_state.cpp COMPOSER)
bg2e_cpp_test(draw_composer_schema draw/composer_io/schema.cpp ARGS @scratch@)
bg2e_cpp_test(draw_frame_accumulation draw/frame_accumulation/main.cpp)
bg2e_cpp_test(draw_offscreen draw/offscreen/main.cpp GPU ARGS "${test_backend}" deferred)
bg2e_test_target(draw_native_temporal draw/temporal/native_host.cpp GPU)
bg2e_register_test(draw_native_temporal draw_native_temporal gpu
    "${test_backend}" probe "${BG2E_SHADER_DIR}" @scratch@ SKIP_CODE 3)
bg2e_register_test(draw_native_temporal_s10 draw_native_temporal gpu
    "${test_backend}" s10 "${BG2E_SHADER_DIR}" @scratch@ SKIP_CODE 3)

foreach(probe IN ITEMS drawable_assembly evaluation groups operand_picking primitive_dimensions
    recipe region_picking regions scene_component scene_serialization surface_vertices viewport_ray)
    bg2e_cpp_test(geobuild_${probe} "geobuild/${probe}/main.cpp")
endforeach()
foreach(probe IN ITEMS operand_manipulation volume_draft volume_viewport)
    bg2e_cpp_test(geobuild_${probe} "geobuild/${probe}/main.cpp" COMPOSER)
endforeach()
set(test_geobuild_impl "${PROJECT_SOURCE_DIR}/lib/src/bg2e/geobuild")
bg2e_cpp_test(geobuild_primitive_solid geobuild/primitive_solid/main.cpp
    SOURCES "${test_geobuild_impl}/PrimitiveSolid.cpp")
target_include_directories(geobuild_primitive_solid PRIVATE "${test_geobuild_impl}")
target_link_libraries(geobuild_primitive_solid PRIVATE bg2e_manifold)
bg2e_cpp_test(geobuild_publication geobuild/publication/main.cpp GPU)
set(interop_fixture "${CMAKE_CURRENT_BINARY_DIR}/scratch/wall-$<CONFIG>")
bg2e_test_target(geobuild_interoperability geobuild/interoperability/main.cpp GPU COMPOSER)
bg2e_register_test(geobuild_interoperability geobuild_interoperability gpu
    @scratch@/scene FIXTURE_DIR "${interop_fixture}")
set_tests_properties(geobuild_interoperability PROPERTIES FIXTURES_SETUP geobuild_wall)
bg2e_cpp_test(geobuild_volume_preview geobuild/volume_preview/main.cpp GPU COMPOSER
    ARGS "${BG2E_SHADER_DIR}")
bg2e_cpp_test(geobuild_volume_publication geobuild/volume_publication/main.cpp GPU COMPOSER
    ARGS "${interop_fixture}/scene/original/wall.json" @scratch@)
set_tests_properties(geobuild_volume_publication PROPERTIES FIXTURES_REQUIRED geobuild_wall)
add_test(NAME geobuild_interoperability_cleanup
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${interop_fixture}")
set_tests_properties(geobuild_interoperability_cleanup PROPERTIES
    FIXTURES_CLEANUP geobuild_wall LABELS gpu)


foreach(probe IN ITEMS dual_mode linear_snapping)
    bg2e_cpp_test(manipulation_${probe} "manipulation/${probe}/main.cpp")
endforeach()
bg2e_cpp_test(scene_component_issues scene/component_issues/probe.cpp)
bg2e_cpp_test(ui_workspace_toolbar ui/workspace_toolbar/main.cpp ARGS @scratch@)
bg2e_cpp_test(utils_material_modifier_draw utils/material_modifier_draw/main.cpp)

bg2e_register_test(bake_uv_surface test_02_uv_surface gpu "${test_backend}" "${BG2E_SHADER_DIR}")
bg2e_register_test(bake_integrated test_03_integrated_baker_context gpu "${test_backend}" "${BG2E_SHADER_DIR}")
bg2e_register_test(bake_standalone test_03_integrated_baker_context gpu
    "${test_backend}" "${BG2E_SHADER_DIR}" standalone)
bg2e_register_test(geo_uv2_atlas test_04_uv2_atlas cpu)
bg2e_register_test(ui_key_and_mouse test_01_key_and_mouse manual)
if(NOT BG2E_RUN_INTERACTIVE_TESTS)
    set_tests_properties(ui_key_and_mouse PROPERTIES DISABLED TRUE)
endif()

bg2e_test_target(deep_debug_probe deep_debug/log_probe.cpp)
add_test(NAME deep_debug_log COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/deep_debug/verify_log.py" "$<TARGET_FILE:deep_debug_probe>")
set_tests_properties(deep_debug_log PROPERTIES LABELS "cpu;python" TIMEOUT 300)

foreach(script IN ITEMS bake/filter/reference.py bake/product/test_inspect_output.py
    draw/buffer_inspection/reference.py draw/rt_reflections/sampling_reference.py
    draw/temporal/adaptive_sequence_reference.py draw/temporal/diagnostic_reference.py
    draw/temporal/footprint_reference.py draw/temporal/history_response_reference.py
    draw/temporal/integration_source_checks.py draw/temporal/moments_reference.py
    draw/temporal/neighborhood_reference.py draw/temporal/phase3_source_checks.py
    draw/temporal/phase4_source_checks.py draw/temporal/pixel_center_reference.py
    draw/temporal/stable_grid_reference.py draw/temporal_surface/phase2_source_checks.py)
    string(REPLACE "/" "_" name "${script}")
    string(REGEX REPLACE "\\.py$" "" name "${name}")
    add_test(NAME "python_${name}" COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/${script}")
    set_tests_properties("python_${name}" PROPERTIES LABELS "cpu;python"
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" TIMEOUT 120)
endforeach()

bg2e_test_target(test_contract_probes contract_probes.cpp SOURCES "${test_cli_dir}/CommandLine.cpp")
target_include_directories(test_contract_probes PRIVATE "${test_cli_dir}")
foreach(probe IN ITEMS bake_contracts bake_output bake_publication bake_uv_contracts bake_cli
    draw_advanced_settings draw_db_representation draw_motion_vectors draw_settings
    draw_temporal_settings draw_temporal_correspondence draw_temporal_chronology draw_temporal_rigid
    draw_transparent_regions draw_application_upscaler gpu_mesh_debug_names gpu_resource_array_capacity utils_blue_noise)
    bg2e_register_test(${probe} test_contract_probes cpu "${probe}" @scratch@)
endforeach()

bg2e_test_target(test_device_probes device_probes.cpp GPU)
if(APPLE)
    target_include_directories(test_device_probes SYSTEM PRIVATE
        "${PROJECT_SOURCE_DIR}/lib/third_party/metal-cpp")
endif()
foreach(probe IN ITEMS bake_assembly draw_acceleration_reuse draw_bindings draw_composer_clone
    draw_deferred_composition draw_denoise draw_drawable_resources draw_environment draw_environment_sdr
    draw_resource_io draw_resource_pools
    draw_rt_reflections draw_rtao draw_rtgi draw_shadow_bindings draw_shadow_table draw_smaa
    draw_temporal_adaptive draw_temporal_footprint draw_temporal_invalidation draw_temporal_metadata
    draw_temporal_queued draw_temporal_reprojection draw_temporal_surface draw_tracing_tables
    draw_upscaling_motion gpu_advanced_tracing utils_blue_noise_gpu)
    bg2e_register_test(${probe} test_device_probes gpu "${probe}" "${test_backend}"
        "${BG2E_SHADER_DIR}" @scratch@)
endforeach()
bg2e_register_test(draw_db_load test_device_probes gpu draw_db_load "${test_backend}"
    "${BG2E_SHADER_DIR}" @scratch@ "${interop_fixture}/scene/original/wall.json")
set_tests_properties(draw_db_load PROPERTIES FIXTURES_REQUIRED geobuild_wall)

bg2e_test_target(test_gpu_mrt gpu/mrt_probe/main.cpp GPU)
set(mrt_shader_dir "${CMAKE_CURRENT_BINARY_DIR}/mrt-shaders")
set(mrt_source_dir "${CMAKE_CURRENT_SOURCE_DIR}/gpu/mrt_probe")
if(APPLE)
    add_custom_command(OUTPUT "${mrt_shader_dir}/probe.metallib"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${mrt_shader_dir}"
        COMMAND xcrun -sdk macosx metal -c "${mrt_source_dir}/probe.metal"
            -o "${mrt_shader_dir}/probe.air"
        COMMAND xcrun -sdk macosx metallib "${mrt_shader_dir}/probe.air"
            -o "${mrt_shader_dir}/probe.metallib"
        DEPENDS "${mrt_source_dir}/probe.metal"
        BYPRODUCTS "${mrt_shader_dir}/probe.air"
        VERBATIM)
    add_custom_target(test_gpu_mrt_shaders DEPENDS "${mrt_shader_dir}/probe.metallib")
    add_dependencies(test_gpu_mrt test_gpu_mrt_shaders)
else()
    compile_shaders(test_gpu_mrt "${VULKAN_SDK}" "${mrt_source_dir}" "${mrt_shader_dir}")
endif()
bg2e_register_test(gpu_mrt test_gpu_mrt gpu "${test_backend}" "${mrt_shader_dir}" "${BG2E_SHADER_DIR}")

get_target_property(test_model_edit_sources model_edit SOURCES)
set(test_model_edit_dir "${PROJECT_SOURCE_DIR}/apps/model_edit/src")
list(REMOVE_ITEM test_model_edit_sources "${test_model_edit_dir}/main.cpp")
bg2e_test_target(test_window_probes window_probes.cpp GPU SOURCES ${test_model_edit_sources})
target_include_directories(test_window_probes PRIVATE "${test_model_edit_dir}" ${SDL2_INCLUDE_DIRS})
target_link_libraries(test_window_probes PRIVATE ${SDL2_LIBRARY})
foreach(probe IN ITEMS draw_editor_tools draw_renderer_initialization draw_renderer_lifecycle
    draw_update_synchronization)
    bg2e_register_test(${probe} test_window_probes gpu "${probe}" "${test_backend}" "${BG2E_SHADER_DIR}")
    set_property(TEST ${probe} APPEND PROPERTY LABELS window)
endforeach()
