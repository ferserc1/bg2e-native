# Step 04 — Editor collider overlay and preferences

## Implementation

Extend manipulation::GizmoAndSelectionRenderer and the existing gizmo/selection overlay path. Draw shape outlines in editing only, including collider-only nodes. Keep overlays out of game/simulation and out of scene drawables, picking geometry and serialized assets. Resolve local collision geometry bounds for meshes/hulls, transform their eight corners to the viewport using the effective collider transform, and draw the twelve edges. Use local oriented bounds, not a world-axis box or a triangle wireframe. Outline boxes, circles for spheres, rings and profiles for capsules/cylinders, and separate child outlines for compounds. Apply geometry scaling exactly once.

Expose set/getColliderColor and set/getColliderThickness beside selection outline settings. Use RGBA and screen-pixel thickness with consistent behavior on supported renderer backends and scaled render targets. Proposed defaults are cyan and 1 px, range 1–8. Verify actual thickness in the mesh overlay path; selection outline dilation is a different rendering technique. Extend ui::UISettingsWindow using its existing preference/callback pattern; have Composer apply changes immediately and restore preferences at startup, independently of selection appearance. Preserve ImGui encapsulation.

## Programmer validation and handoff

In Composer rotate a narrow mesh collider by 45 degrees, select it in wireframe highlight mode and distinguish the oriented collider box. Inspect a capsule, sphere and compound. Change color and thickness at two zoom levels, restart and verify persistence. Run Simulation and confirm both overlays disappear and collisions persist. Run physics checks plus relevant existing overlay/UI probes; register any new test under physics.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
