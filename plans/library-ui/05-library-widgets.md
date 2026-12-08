# 05. Reusable library widgets

Use existing tree, list, selection, material editor, and modal component conventions. Expose public widgets under `bg2e::ui` without app-specific includes or ImGui types.

- **LibraryBrowser** displays groups, models, and materials with authored icons or defaults by type, and highlights missing resources. Preserve a navigable current group, include hidden nodes in searches, and offer a setting for showing hidden nodes in normal browsing. Expose events for opening a library, inserting a model, and applying a material. Composer enables hidden nodes.
- **LibraryEditor** offers separately drawn browser and common-property surfaces. A double-click enters a group and selects a model or material like a single click. Multi-selection stays within the current group. The property surface shows the selected node, the current group when selection is empty, or a no-selection message at the root. Edit common properties, including UUID, and launch the metadata modal. Provide create, import, and remove operations backed by the edit session.
- **LibraryMaterialEditor** shares material controls with the existing editor. Provide a checkbox for each property and omit lightmap controls and previews. Offer **Get Material** only when a drawable or instance submesh is available. The selector can choose a texture already in the library. Submitting a change persists it through the edit session.
- **LibraryResourcesDialog** displays the analysis and relative paths in a blocking modal. Provide **Recover** per unreferenced BG2 row, using the current group or root supplied by the editor. Keep the dialog open after an operation and refresh its rows. Textures appear as files and can be chosen in the material editor. The analyzer offers recovery for BG2 files only. Cleanup is explicit and confirmed.

Keep graphics-dependent previews out of this iteration. Automate reusable state and callbacks where practical. The user verifies the actual widgets in Composer.
