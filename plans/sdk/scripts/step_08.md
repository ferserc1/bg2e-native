# 08 — Package and verify the macOS application

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 07.

## Work

1. Reuse the Release preflight and adapt package_macos.sh signing and archive behavior. Keep Xcode native dialogs and the supported macOS deployment target. Stage the Player bundle with executable in Contents/MacOS, libraries in Contents/lib, assets, shaders and plugins in Contents/Resources and Contents/scene-config.json pointing to physical named scenes in Contents/scene. Remove any development link or external path dependency.
2. Verify Info.plist, product identity, icon, all architectures and native load commands for the app, module and dependencies. Preserve engine identity via @rpath and the current executable/loader-relative search rules. Include backend-specific runtime dependencies as required by the actual build.
3. Finish staging before signing. With a supplied identity sign nested code before the outer bundle and verify the complete result. Abort on failed requested signing. Label unsigned output explicitly. Keep notarization a separate operation. Check the current plugin and scene locations against strict signature verification before declaring this layout distributable.
4. Archive the entire bundle in a ZIP preserving executable permissions and internal library links.

## Acceptance and handoff

Launch the extracted application without an adjacent scene, engine checkout or SDK. Verify internal scene precedence, module discovery and native dialogs. Check that the signed artifact remains valid after extraction if signing was requested. Report any signing-layout issue before proposing changes to PlatformTools.

Update [progress](../progress.md) with evidence and pending checks. Next [step 09](step_09.md).
