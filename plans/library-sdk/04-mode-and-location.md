# 04. Select the application mode and locate the library

[Plan](summary.md) · [Next](05-reference-resolution.md)

## Host startup

1. Set the application mode once alongside the identifier in [MainLoop](../../lib/src/bg2e/app/MainLoop.cpp). Existing callers default to standalone. Adapt both generated hosts through [AdaptHosts](../../scripts/sdk/AdaptHosts.cmake), including startup paths that run before plugin loading. Check the separate package verification entry point.
2. Select the session strategy once at construction from the host configuration. Keep startup and platform knowledge outside lib. Composer owns an editable session. Player and plugin consumers need read access only.
3. Keep mode independent of the existence of `scene-config.json`. [StageScene](../../scripts/sdk/StageScene.cmake) supports older projects without it. Preserve edit and simulation scene selection and custom search paths.
4. Extend `PlatformTools::defaultLibraryPath()` with the SDK location policy. Make shared resource-root derivation independent of the current working directory.

| Context | Catalog |
| --- | --- |
| Standalone | Existing Documents location from step 02 |
| Development Composer and Player | Original project `content/library/library.json` |
| Shipped macOS | `Contents/Resources/library/library.json` inside the bundle |
| Shipped Linux and Windows | `library/library.json` beside the executable |

Use an explicit development locator relative to the deployed host, prepared with the SDK runtime. Keep it independent of the selected scene folder. A dedicated relative locator is a proposal. Coordinate the exact file and placement with step 10. A release must have no development path or fallback to a nearby project. Linux uses the executable location for both ordinary folders and mounted AppImages.

## Lifetime and failure behavior

Keep the default catalog available across scene changes. Composer shares its live session with both workspaces. Player holds a read-only catalog across scene loads. Expose consistent committed data to consumers without sharing mutable node pointers across threads. Obtain stable snapshots or resolved values for jobs and detect stale results before publication.

Keep standalone empty-default creation. Initialize new SDK catalogs during project creation. Report missing or invalid SDK content with its expected path and recovery guidance. Never create an empty release library, switch to Documents or silently change mode. Preserve external file selection and loading.
