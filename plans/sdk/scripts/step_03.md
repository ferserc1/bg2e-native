# 03 — Generate the independent project and IDE configuration

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 02.

See the [Composer regression and SDK handoff](../composer/validation.md#generated-project-checks).

## Work

1. Implement both creation front ends using the common exporter. Require a safe new or empty destination outside the engine repository. Prepare the complete project in a private staging directory and publish only after validation. Leave no partial project on failure.
2. Create the layout in the phase summary, including project-owned shared/ headers and editor/ sources. Include starter files or project-owned placeholders so both directories survive a source-only copy. Copy the full src trees of apps/bg2e_composer and apps/bg2e_player. Adapt repository-only bundle_app_sdl calls to the external project. Preserve recursive Composer source discovery, nested include paths, actions, resources and host identity. Keep user-owned product settings separate from refreshable sources.
3. Seed one empty valid module from scripts/templates/ApplicationPlugin.cpp with a project-specific ID and clear extension instructions. Preserve required license headers. Track new component sources reliably. Do not copy the repository's sample application in place of either host.
4. Provide native CMake presets, separate build and output directories by target platform and configuration, and document IDE overrides for VULKAN_SDK. Keep machine-specific settings local. Prepare an editable content location and first-save instructions rather than an invalid placeholder scene.
5. Generate only a default `.gitignore` for version control. Exclude compiled outputs and the entire `/sdk/platforms/`, `/build/`, `/bin/` and `/dist/` trees. Document manual directory transfer and user-controlled inclusion of binaries. Require no Git installation or repository for the generated project.
6. Ship the dependency finders, staging scripts, plugin support, project readme and packaging skeleton. Ensure the generated project has no dependency on source paths in bg2e-native.

## Acceptance and handoff

Inspect both generator outputs for matching relative structure and Git ignore behavior. Verify nonempty targets are preserved. Confirm project relocation, nested Composer source coverage, product identity and source-only copies with no native directories or Git metadata. Complete build verification after step 04.

Update [progress](../progress.md) with evidence and pending checks. Next [step 04](step_04.md).
