# Step 09 — Update API and architecture documentation

## Implementation

Document validated behavior and public names in English. Add doc/api/physics/ index and reference pages for runtime, worlds, shapes, compounds, materials, bodies, handles and character motion. Add doc/api/scene/ pages for domain, collider, rigid body, character and first-person components. Update scene, physics and top-level API navigation, existing GeometryBuilderComponent docs, scene format/resources, input APIs if touched, manipulation reference, UI Settings Windows and all other pages describing changed contracts.

Add a physics architecture chapter covering CPU/backend boundaries, precision, units, domain ownership and transforms, contacts, threading, transfers, scheduling, shape revisions, character/platform stepping, snapshot restore and command separation. Update doc/architecture/index.md, geometry_builder.md, workspaces.md and the existing render/overlay architecture (including MainLoop_render_draw_gpu.md where applicable). Trace collider outlines through the actual gizmo/selection draw path, scale and oriented bounds, pixel thickness, and visibility in Simulation. Update command/memento architecture chapters for new adapters and lifecycle exclusions. Document any approved build/packaging changes.

Update Composer guides including Volume destinations, Simulation workspace, preferences and a keyboard/mouse walkthrough. Cross-link actual APIs, source, tests and fixture; distinguish user-reported validation from unverified platforms.

## Programmer validation and handoff

Documentation-only step normally needs no CMake refresh, build or automated runtime rerun. Check links and signatures against final sources. Ask the programmer to follow the documented Composer walkthrough from a fresh document through edit, simulate, stop and reopen. Correct discrepancies and update progress.md with final acceptance and any outstanding platform checks.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
