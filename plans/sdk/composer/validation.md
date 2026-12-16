# Composer regression and SDK handoff

Reviewed 2026-12-16 against the [migration map](api_review.md) and
[component editing guide](../../../doc/api/scene/ComponentEditing.md).
Evidence below applies only to the stated scope. Author reports have no
platform or configuration attribution unless explicitly recorded.

## Phase 2 evidence and remaining checks

| Area | Evidence to date | Step 08 verification |
|---|---|---|
| Common editor actions | User confirmed common actions and scene changes. | Check selection, redraw, dirty state and saved baseline across document switches. |
| History | User confirmed five undo levels, oldest-entry eviction and redo. | Check a sixth edit, redo branching, cancellation, a no-op, three-entry configuration, restore five and verify deferred resource release. Retain byte-limited regression coverage. |
| Reflected settings | Tutorial and schema probes passed on macOS Debug. | Drag one number through normalization, cancel a string, undo a boolean, reject a read-only or stale target and recover the last preview after a throwing setter. Count one entry per committed drag. |
| Membership and copies | Schema probes passed on macOS Debug. | Remove and undo with the same instance and order. Undo an earlier property edit. Duplicate a mixed tree and edit it independently. Reject an invalid descendant atomically. |
| Built-in tools | Common actions reported. Specific editor coverage unknown. | Check transform matrices, camera projection, orbit reset, text, materials, geometry, environment resources and the stock empty project hook. |
| Persistence | Player read an existing file. Composer save/reopen remains pending. | Save a serializable component, close, reopen and compare type, settings, defaults and references. Check ignored components separately. |
| Missing types and failed writes | CPU and GPU probes passed on macOS Debug. | Remove a provider from a disposable copy. Reject open and import with node and type diagnostics. Check duplicate and malformed records. Force a serializer failure or wrong type and compare the prior document and resources. |
| Simulation | User confirmed scene changes, simulation startup and restoration afterwards. | Compare authored settings, poses, selection, dirty state and history before and after stop. Observe enter, exit and updates only during playback. Repeat after cancellation. |
| Player | Existing macOS binary loaded workshop, logged MetalFX rendering and exited with code 0. | Repeat with rebuilt hosts. Check startup, enabled camera, optional player, pause, resume and shutdown on each native platform. |

Use [command history probes](../../../tests/app/command_memento/main.cpp),
[CPU scene probes](../../../tests/draw/composer_io/schema.cpp),
[stopped graphics probe](../../../tests/draw/composer_io/gpu.hpp) and the
[plugin tutorial](../../../examples/tutorials/plugins/src/main.cpp).
Record target, toolchain, generator, configuration, commands, results, skips
and first failing diagnostics in [progress](../progress.md). The [step 08](step_08.md) build and test results are recorded below.

For the existing macOS fixture, the local build had
`build-tests/workshop/workshop.json` and nine referenced models. Copy the
whole workshop folder beside scene-config.json. Set both scene names to
`workshop`. Check the declared type `bg2e::scene`, root and enabled
camera. The repository's older `assets/test-scene` declares `vwgl::scene`
and was rejected. Do not silently relabel incompatible input.

## macOS Debug results

On 2026-12-16 the Xcode 27.2 arm64 build on macOS 27.2.1 used Apple Clang
21.0.0, CMake 4.2.0 and Vulkan SDK 1.4.313.1. From the repository root with
VULKAN_SDK set, reproduce with

```sh
cmake -S . -B build-tests -G Xcode -DVULKAN_SDK="$VULKAN_SDK" -DBG2E_BUILD_TESTS=ON -DBG2E_BUILD_EXAMPLES=ON
cmake --build build-tests --config Debug --target ALL_BUILD --parallel 12
ctest --test-dir build-tests -C Debug -j 4 --output-on-failure
```

All 231 targets in the dependency graph built. All 115 enabled tests passed
after fixing the physics fixture includes and the library navigation history.
The 116th case, ui_key_and_mouse, is manual and disabled by default. Local
logs are build-tests/sdk-build.log, sdk-focused.log and sdk-final.log in the
same directory. The separate Debug tutorial launched on Apple M4 Max Metal,
registered tutorial.Rotation and tutorial.ReflectionSamples and exited with
code 0 after a shutdown request. Its log (sdk-tutorial.log) reported missing
OBJ materials outer and inner and seven drawables still resident in the cache
during cleanup. These warnings remain open. No manual UI coverage is inferred
from the automated run. Windows, Linux and Release remain pending.

## Native SDK export

[Scripts step 02](../scripts/step_02.md) must export the complete public
include tree and its dependencies. Check at least the following paths under
the installed include roots. They are probes, not a file allowlist.

- Entry points and versions — `bg2e.hpp`, `bg2e/version.hpp`, `bg2e/plugin/all.hpp`, `bg2e/plugin/Sdk.hpp`.
- Module and reflection — `bg2e/plugin/Plugin.hpp`, `bg2e/plugin/ComponentRegistrar.hpp`, `bg2e/plugin/PluginManager.hpp`, `bg2e/reflection/Builder.hpp`, `bg2e/reflection/TypeInfo.hpp`, `bg2e/reflection/Property.hpp`, `bg2e/reflection/Registry.hpp`.
- Editing and IO — `bg2e/scene/Component.hpp`, `bg2e/scene/ComponentFactoryRegistry.hpp`, `bg2e/scene/ComponentEditing.hpp`, `bg2e/scene/Node.hpp`, `bg2e/scene/Scene.hpp`, `bg2e/db/scene.hpp`. The copied Composer sources also require the internal `bg2e/db/detail/EditableScene.hpp` bridge and its engine symbol.
- Command and UI support — `bg2e/app/Command.hpp`, `bg2e/app/CommandTransaction.hpp`, `bg2e/app/CommandHistory.hpp`, `bg2e/app/CommandQueue.hpp`, `bg2e/ui/ComponentInspector.hpp`, `bg2e/ui/ReflectionWidget.hpp`, `bg2e/ui/Group.hpp`, `bg2e/ui/Button.hpp`.
- Pair the generated `bg2e/VersionConfig.hpp`, `bg2e/plugin/BuildConfig.hpp` and `bg2e-sdk.cmake` with the selected native library. Put its include root first. Verify the generated headers and exports from outside the engine checkout.

Preserve the [version freeze](../summary.md#version-freeze-during-implementation).
The development record is engine 4.0.0, SDK 0.1.0 and plugin API 1.0.0.
After all three phases, apply engine **4.0.0**, SDK **1.0.0** and plugin API
**1.1.0** once, regenerate native exports and repeat validation. Keep the
bootstrap contract major 1, exact SDK comparison and existing ABI checks.
Start normal version accounting after validation and production release.

## Generated project checks

Use [scripts step 03](../scripts/step_03.md) for generation and
[step 10](../scripts/step_10.md) for the developer handoff. Preserve the starter scene and keep validation components out of the template plugin. Run examples in a fresh external project against precompiled
libraries. The developer performs native builds, packaging and execution.

1. Copy the complete Composer tree including ProjectTools.hpp and ProjectTools.cpp.
   Compile exactly one registration implementation. Replace the stock
   RegisterProjectTools.cpp when a project supplies its own hook. Preserve
   project-owned editor/ and shared/ through host refresh and platform changes.
   Both Composer and the module consume the shared header. Only Composer
   builds editor sources. Player loads the module independently.
2. Start with the light trigger. Verify string target resolution after reload,
   editable boolean and numeric settings, light on entry and off on exit.
   Confirm that inspector writes never trigger gameplay.
3. Add the elevator in the module alone. Record incremental build output, deploy
   to both hosts and restart. Verify height, speed and delay. For each trigger
   exercise creation, removal, undo, redo, cancellation, duplication, save,
   reopen, simulation isolation and Player playback.
4. Implement a third component with a shared abstract interface. Follow the
   [tool example](../../../doc/architecture/command-memento/composer-scene-and-components.md#application-components-and-project-tools).
   Check cross-module dynamic_cast, unrelated selection, specialized undo and
   redo, stale submission and rebuilds after changing the shared interface.
   Check the packaged Player without editor sources or binaries.
5. Record the generated path, scene, SDK record, exact commands, expected and
   actual results, logs and blockers for each cell below. Keep release approval
   separate from project generation.

| Native system | Debug | Release |
|---|---|---|
| Windows | Pending | Pending |
| Linux | Pending | Pending |
| macOS | Trigger checks passed, developer confirmed example | Unsigned package and headless simulation passed locally, interactive checks pending |
