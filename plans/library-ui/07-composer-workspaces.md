# 07. Composer workspaces

Register actions through Composer's existing action registry and workspace masks. Keep action definitions in their prescribed files, retain the menu ordering rules, and scope shortcuts to the active workspace.

- **Scene workspace** places the read-only catalog in the bottom panel. Add a toggle in **Window** alongside the scene and materials panel controls.
- **Volume workspace** has no library bottom panel.
- **Library workspace** uses the current Composer scene, including an empty scene. Place the editable catalog below, common properties on the left, and the modifier editor on the right when a material node is selected. The viewport and scene selection supply the source drawable for model creation and the source material for capture.
- **Get Material** and new material initialization use the first selected submesh, including an instance's effective material. For model creation from the scene, accept drawables and explain why instances are unavailable. Also offer a multiselect BG2 file dialog.
- Persist edits immediately through the session. Do not add a Save Library action. Exclude undo/redo actions and their keyboard shortcuts from this workspace and preserve the scene history across switches. The resource analyzer action appears only here.

## User verification in Composer

The user builds Composer and performs this checklist. The agent records completion in `progress.md` from the user's results.

1. Toggle the library panel in Scene and verify it is absent in Volume. Open two catalogs, navigate to groups, and verify undo/redo restores the correct catalog and group.
2. Apply a material to a mixed selection of drawable and instance submeshes. Verify their own appearances change and the source drawable remains unaffected by edits to its instances. Undo, change the library material, and redo. The original edit should return. Repeat for model insertion with the library closed or edited.
3. Switch to Library with an existing scene and with an empty scene. Verify its three surfaces, double-click navigation, hidden nodes, UUID editing, and absence of undo/redo menu actions and shortcuts. Return to Scene and confirm its history is intact.
4. Edit common fields and reopen the catalog to confirm immediate persistence. Exercise nested metadata in the modal, Save, Cancel, failure feedback, and input blocking. Verify the initial values, presence checkboxes, Get Material, instance material capture, and texture reuse inside the catalog.
5. Add a drawable from the scene and import several BG2 files. Verify paths, names, IDs, dependency copies, cross-group collisions, and partial import confirmation. Verify model creation from an instance is unavailable.
6. Delete a mixed sibling selection containing a nonempty group. Verify the warning, confirmation, remaining group, and retained files. Open the resource analyzer and check blocked interaction, relative paths, inspection warnings, explicit deletion, and repeated recovery of BG2 files while the dialog remains open. Check that shared textures stay protected while referenced.
