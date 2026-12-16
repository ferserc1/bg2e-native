# 10 — Generate the SDK validation project and hand it to the developer

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 09 and the [Composer validation checklist](../composer/step_07.md).

See the [Composer regression and SDK handoff](../composer/validation.md#generated-project-checks).

## Agent responsibilities

1. Use the actual creation script from the engine repository to generate a fresh standalone project in a unique writable temporary directory outside the engine checkout. Use the native front end and default configurations. Follow the build authorization rules for the engine export performed by the script. Keep the generated project available after handoff.
2. Implement the three examples below in this generated project using only its public SDK, normal project layout and supported extension points. Keep the starter scene intact and the template plugin free of validation examples. Add the examples in a separate named scene and select it through both keys in the validation project's scene-config.json. Document how to switch back to default. Provide the required scene content, resources, camera, trigger setup and reproducible instructions. Include a way to repeat the second component addition as an incremental change.
3. Inspect the generated layout, release records, installed headers, native directories and example files. Report the absolute project path to the developer with the exact native commands or IDE targets, launch steps, expected behavior and outstanding checks. Explain how to transfer the project and add platforms. Leave application compilation, packaging and execution tests to the developer.
4. Update repository README, AGENTS.md as applicable, scripts/PACKAGING.md, build/distribution and plugin docs, Player tutorial and generated README. Document defaults, ownership, host conflicts, manual transfer, launch paths, recovery and artifact locations. Preserve legacy workflow instructions.

## Examples in the generated project

- A light trigger switches a target light on entry and off on exit. Expose a target identifier and editable settings through reflection.
- An elevator trigger starts movement with configurable height, speed and delay. Adding this second component changes only the application module. Include numeric, boolean and string properties across both examples.
- A third component implements an interface in `shared/`. A project tool in `editor/` accesses it through `dynamic_cast` and submits a specialized reversible command. An unrelated selection leaves the tool unavailable.

## Developer validation

Provide a checklist for Windows, Linux and macOS. Record results for each platform and configuration separately as the developer supplies them.

Before testing the examples, select default for both roles. Verify Composer opens the editable starter and Player simulates the cube falling onto the floor. Save an edit, restart Player without rebuilding and check the same file. Test different names, a nested relative searchPath and missing keys. With no configuration Composer keeps a new document and Player offers the folder picker. Confirm that only the rebased configuration appears in development output. Test package lookup without source content or adjacent development files.

1. Build Debug and Release against the precompiled SDK. Verify inspector creation, removal, reflected editing, cancellation, undo/redo, duplication, save/load, simulation isolation and Player behavior for both triggers. Verify restart after a plugin-only edit, without rebuilding the engine or either host.
2. Check the cross-module cast, unrelated selection, specialized undo/redo and Player independence. Compare build logs after scene-only, module-only, editor-only and shared interface changes.
3. On disposable copies exercise manual transfer, Add platform with missing and populated native trees, and Update with both default and explicit configuration and host choices. Check that Update replaces the whole native tree and Add platform preserves other directories. Verify authored configuration and starter edits survive and deleted models stay deleted. Include patch-only mismatches, a changed commit alone, ABI diagnostics and rebuilding consumers after toolchain changes.
4. Package and run each native product on a clean compatible system without the engine checkout or development SDK. Verify both triggers, the third component's runtime behavior and the absence of editor dependencies.

## Acceptance and release

Record the handoff path, completed generation checks and pending developer tests in [progress](../progress.md). Project generation completes the agent handoff. Keep platform verification and release pending until the developer reports the required results. Review regressions in legacy workflows and the release checklist with the maintainer. Once implementation of all three phases is complete, apply the [fixed validation baseline](../summary.md#version-freeze-during-implementation) once, regenerate all native exports and repeat the workflow with those versions. Publish only after acceptance and authorization.
