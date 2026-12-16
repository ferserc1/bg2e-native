# 05 — Integrate editable content and application identity

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 04.

## Work

1. Follow the [startup contract](contract.md#startup-scenes). Seed the editable example and manual scene-config.json only during Create. Resolve both roles in Scene and use Composer's normal document-open path and Player's simulation path.
2. Stage only a rebased configuration file beside development hosts. Never copy or link the working scenes. Preserve missing configuration and role-specific fallback behavior.
3. Layer custom assets and compiled application shaders in separate namespaces under the runtime resource roots. Preserve engine draw/ and bake/ and prevent collisions. Refresh changed content independently of host linking. Keep writable user preferences and saves outside immutable package content.
4. Personalize the Player executable, bundle ID, MainLoop ID, preferences, window title, error dialogs, version and icons from common product settings. Preserve Composer's independent identity. Check the required plugin ID after discovery and before scene processing in generated hosts. A valid empty module must pass. Report absent or rejected modules and prevent accidental lossy saves using phase 2 diagnostics.
5. Verify simulation starts once through the existing delegate using a saved enabled camera and optional main player. Retain pause, resume, quit and error handling.

## Acceptance and handoff

Save a scene in Composer, launch Player from another working directory and check edits without relinking. Test a project without configuration, missing required module, incomplete scene, camera error, independent scene names and relative searchPath, cleaned build and two separate product identities. Confirm authored data survives every case.

Update [progress](../progress.md) with evidence and pending checks. Next [step 06](step_06.md).
