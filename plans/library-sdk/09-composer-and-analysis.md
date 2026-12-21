# 09. Integrate Composer and resource analysis

[Plan](summary.md) · [Next](10-sdk-distribution.md)

## Workspace behavior

- Keep [SceneWorkspace](../../apps/bg2e_composer/src/workspaces/scene/SceneWorkspace.cpp) and [LibraryWorkspace](../../apps/bg2e_composer/src/workspaces/library/LibraryWorkspace.cpp) on one committed session. SDK users may edit the fixed catalog. Disable switching at the [command boundary](../../apps/bg2e_composer/src/LibraryCommands.cpp) and omit open/close in [File actions](../../apps/bg2e_composer/src/actions/File.cpp), both browsers, compact menus, toolbars and restored shortcuts. Preserve standalone action order, IDs, history and alternate-library behavior.
- In [LibraryEditor](../../lib/src/bg2e/ui/LibraryEditor.cpp) expose SDK choices **Import BG2**, **Import Prefab**, **Add From Scene → As Model** and **Add From Scene → As Prefab**. Keep the existing standalone controls. Retain owner validation for model export. Subtree export accepts an organizational root or an instance. Keep ImGui inside engine implementations.
- Carry the selected ID path and source context through the import request. The current physical filename and `fromLibrary` flag alone lose identity. Dispatch by resolved extension. Keep placement, selection, cancellation, progress, undo/redo and simulation consistent. Apply material changes to the chosen instance only. Preserve external file dialogs.
- When a chosen entry cannot be addressed unambiguously, explain the issue before saving a different binding. Offer manual analysis. Runtime lookup still returns the first complete match. Do not impose global uniqueness or block editing.

## Resource review

1. Reuse existing [catalog warnings](../../lib/src/bg2e/db/library.cpp) and [manual analysis](../../lib/src/bg2e/db/LibraryResourceManager.cpp). Report duplicate sibling IDs with group context, empty or unusable path segments, wrong types, broken files and missing dependencies. Keep duplicate IDs in separate branches valid.
2. Teach library analysis to inspect prefab JSON and follow logical references, material textures, local sidecars and BG2 dependencies. Track visited documents and report cycles. Include hidden generated nodes. Restrict changes to SDK-aware behavior where standalone compatibility requires it.
3. Update [scene inspection](../../lib/src/bg2e/db/SceneResourceManager.cpp) and cleanup protection to classify linked resources correctly. Resolve logical paths before filesystem operations and keep library files outside scene deletion candidates. Preserve protection for cache, history and in-flight resources.
4. Distinguish unused physical files from catalog entries with no known callers. A plugin can look up an ID dynamically. Never delete originals merely because a scene or prefab was removed. Warn about known broken dependents on rename or removal. Preserve reviewed deletion, stale-plan checks and exclusive writer rules. When inspection is incomplete, protect uncertain dependencies from destructive cleanup and explain the limitation.
