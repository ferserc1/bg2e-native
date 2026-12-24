# Component picker regression checks

1. In Composer, create and select an empty scene node. Leave the editor gizmo enabled.
2. Click **Add Component** and type `text` without clicking the search field. Check that the modal stays open and **Text** is selected.
3. Use Down and Up to select **Text Fonts** and then **Text**. Click **Add**. Check that the node now lists **Text** exactly once and remains selected.
4. Undo and redo the addition. Verify that **Text** disappears and returns, and that the gizmo still works.
5. Reopen the picker. Check that the filter is empty and **Text** is absent. Search for **Text Fonts** and press Enter. Verify that both components are attached.
6. Enter a query with no results. Verify that **Add** is disabled, Enter leaves the dialog open, and Escape closes it without changing the node.
7. Select a cube and double-click **Text** in the picker. Verify that both components remain attached and the overlap warning appears under **Text**. Undo and redo the addition and check that the warning follows the Text component.

## Transform gizmos with an application component

1. In the [Workshop scene](../../../doc/sdk_quickstart_part_1.md#6-connect-the-trigger-in-composer), select **Light zone** with both **Trigger** and **Light Trigger** attached. Stay in the scene workspace.
2. Drag the translation, rotation and scale handles in separate gestures. After each drag, verify that one Undo restores the previous local transform and one Redo restores the result.
3. Start another drag and switch focus away from Composer before releasing the mouse. Verify that the transform returns to its pre-drag value and the next Undo reverses the last completed gesture.
4. Verify that both components remain attached and their settings are unchanged.

## Library scene inspection and export

Use a disposable SDK project with a saved scene. Include two groups with
identically named children, one drawable with several submeshes, a camera,
an application component and a component with a dependency warning.

1. Enable selection history in Scene. Select a child, record its ID and
   the next Undo action, then enter Library. Verify that the right-hand
   **Scene** tree reveals the same node. Expand the other group using its
   arrow. The selected ID and export root must stay unchanged.
2. Select each same-named child in turn. Verify the ancestor path, root
   name and descendant count in Library Properties. A leaf has zero
   descendants. Click a drawable in the viewport and check the tree reveals
   it. Click its row and check the first submesh highlight with outlines on.
3. Expand nested camera properties, application properties and warnings.
   Copy the node ID. Try typing, dragging values, pressing Delete, dragging
   a node onto another, adding or removing components and applying issue
   fixes. No scene value or hierarchy change should occur. Custom action
   buttons and the component picker must be absent.
4. Clear the selection, Shift-click two nodes, then select two submeshes of
   the same node in the viewport. In each case **Edit > Add From Scene**
   must be disabled. Click one drawable owner row and export **As Model**.
   Select its parent and export **As Prefab**. Keep the current document
   open until the history check in step 6.
5. Select one catalog material. Check that **Material** opens, change a draft
   value, switch to **Scene**, select a different node and return to **Material**.
   Check the draft and catalog selection survived. Select a model in the
   catalog and confirm that only **Scene** remains. Verify an icon capture
   excludes the inspector panel.
6. Before editing the scene again, return to Scene and verify the selected
   node, saved state and original Undo action. Check that editing, dragging
   nodes and undo work there. Rename the selected branch, re-enter Library
   and check that its path refreshes. Insert the saved prefab in a scratch
   scene and verify the original branch and its children.
7. In standalone Composer repeat the single and multiple selection checks
   with both **Add From Scene** options. Check that **As Prefab** creates
   a portable package.
