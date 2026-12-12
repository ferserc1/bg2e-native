# Component picker regression checks

1. In Composer, create and select an empty scene node. Leave the editor gizmo enabled.
2. Click **Add Component** and type `text` without clicking the search field. Check that the modal stays open and **Text** is selected.
3. Use Down and Up to select **Text Fonts** and then **Text**. Click **Add**. Check that the node now lists **Text** exactly once and remains selected.
4. Undo and redo the addition. Verify that **Text** disappears and returns, and that the gizmo still works.
5. Reopen the picker. Check that the filter is empty and **Text** is absent. Search for **Text Fonts** and press Enter. Verify that both components are attached.
6. Enter a query with no results. Verify that **Add** is disabled, Enter leaves the dialog open, and Escape closes it without changing the node.
7. Select a cube and double-click **Text** in the picker. Verify that both components remain attached and the overlap warning appears under **Text**. Undo and redo the addition and check that the warning follows the Text component.
