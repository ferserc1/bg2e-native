# 05 — Integrate editable content and application identity

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 04.

## Work

1. Keep content/scene/scene.json and every associated resource authoritative. Explain Composer Save As using the folder name scene. Do not save working content only inside a build directory. Preserve other named scenes for manual selection. Player already uses defaultScenePath with scene and falls back to folder selection.
2. Expose live working content beside Windows/Linux executables and beside macOS bundles. Prefer a directory link on Linux/macOS and a junction where available on Windows. If links are unavailable, provide explicit one-way staging before launch without overwriting authored content. Detect broken links and stale internal scenes that would shadow the working copy. Never follow a development link when cleaning generated output.
3. Layer custom assets and compiled application shaders in separate namespaces under the runtime resource roots. Preserve engine draw/ and bake/ and prevent collisions. Refresh changed content independently of host linking. Keep writable user preferences and saves outside immutable package content.
4. Personalize the Player executable, bundle ID, MainLoop ID, preferences, window title, error dialogs, version and icons from common product settings. Preserve Composer's independent identity. Check the required plugin ID after discovery and before scene processing in generated hosts. A valid empty module must pass. Report absent or rejected modules and prevent accidental lossy saves using phase 2 diagnostics.
5. Verify simulation starts once through the existing delegate using a saved enabled camera and optional main player. Retain pause, resume, quit and error handling.

## Acceptance and handoff

Save a scene in Composer, launch Player from another working directory and check edits without relinking. Test an empty project, missing required module, incomplete scene, camera error, link fallback, cleaned build and two separate product identities. Confirm authored data survives every case.

Update [progress](../progress.md) with evidence and pending checks. Next [step 06](step_06.md).
