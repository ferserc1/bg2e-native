# 10. Finish SDK distribution and documentation

[Plan](summary.md) · [Next](11-verification.md)

Coordinate with step 04. The user authorized necessary CMake edits for this plan and requested a CMake change report after each step.

## Project lifecycle

- **Create** seeds a valid empty version 1.2 catalog at `content/library/library.json` and the matching `content/library/library/` resource directory. Preserve empty-directory conventions. Include generated host mode selection and deployment of the development locator.
- **Update** preserves project-owned content, host customization checks and baseline behavior. **Add platform** shares the same project content. Review [Project](../../scripts/sdk/Project.cmake), [host adaptation](../../scripts/sdk/AdaptHosts.cmake), [runtime staging](../../scripts/sdk/stage_engine_runtime.cmake) and the [project template](../../scripts/templates/application/CMakeLists.txt).
- Document explicit migration for old projects without a catalog, mode initialization or locator deployment. Distinguish missing content from an intentionally empty catalog. Do not reseed existing projects during maintenance. Retain support for custom scene search paths and projects lacking a startup scene configuration.
- Development Composer edits the project original and Player reads it. Avoid writing an editable catalog into a disposable build copy. Ensure generated headers, runtime libraries and host baselines agree on any authorized ABI changes.

## Distribution

Extend [release_content](../../scripts/sdk/Release.cmake) and inspect [macOS](../../scripts/sdk/MacOSRelease.cmake), [Linux](../../scripts/sdk/LinuxRelease.cmake) and [Windows](../../scripts/sdk/WindowsRelease.cmake) deployment and verification. Ship the entire authored catalog and resource tree, including hidden models and entries only loaded by plugin code. Preserve resource-relative paths and the separate engine assets, application assets, shaders, licenses and scene trees. Respect physical-file checks and release exclusions. Detect required assets excluded by filters. Do not include development locators or absolute workstation paths.

Check catalog readability, declared types, required files and recognized transitive links in the packaged layout. Duplicate IDs remain manual warnings. Missing required resources need actionable diagnostics. Account for plugin fields that cannot be inferred. Keep releases read-only from Player's perspective. Use the locations in step 04, including ordinary Linux directories.

## Documentation deliverables

Update the [library specification](../../doc/libraries/specification.md), [API guide](../../doc/api/db/Library.md), [drawable architecture](../../doc/architecture/drawable_caches_and_instances.md), [maintenance guide](../../scripts/APPLICATION_SDK.md), [generated project guide](../../scripts/templates/application/README.md) and [quickstart one](../../doc/sdk_quickstart_part_1.md) and [two](../../doc/sdk_quickstart_part_2.md) where applicable.

Show one external SDK example using logical IDs unrelated to physical filenames, runtime model and prefab loading, a material patch and two scenes sharing one asset. Explain ID case, first-match behavior, renaming risks, scene-local appearance and standalone web compatibility. Document [path-based reuse](07-sdk-imports.md#reuse-scope), including independent identical copies, session-only external source associations and persistent registered paths. Follow the [release checklist](../../doc/architecture/build_and_distribution.md#release-versions) when publishing. Do not change versions just to record this plan.
