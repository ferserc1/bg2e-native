# Step 05 — Domain scheduling, transfers and platforms

## Implementation

Advance independent domains on a fixed timestep with a bounded catch-up policy. Share a bounded CPU job budget, isolate concurrent scratch allocations, avoid worker-pool starvation and publish scene results after synchronization. Do not mutate scene nodes from solver jobs. Implement optional camera-distance suspension measured to the domain origin with stable threshold behavior. Keep the current player domain active while occupied during a walkthrough. On resume discard paused time and reconcile pending edits. Verify nested domains and no cross-domain contacts.

Transfer a body between domains at a step boundary using its simulated pose, converting through world space into destination-local coordinates. Rotate both linear and angular velocity into destination axes without adding domain-induced velocity. Stage destination registration before retiring the source; roll back on failure. In editing, reparent and preserved transforms are a single reversible document operation. During preview isolate transfers in session state.

Support moving platforms with per-step kinematic targets and velocity, including zero on stopping. Provide a reproducible Composer Simulation exercise (for example a small preview-only platform driver with a known travel distance/time); keep activation triggers and a general elevator component outside scope. Include a way to exercise live transfer/domain motion in this fixture without enabling document edit commands in Simulation.

## Programmer validation and handoff

Run physics tests for oriented transfers, no induced inertia, overlapping independent worlds, pause/resume, synchronized concurrent worlds and moving platform contact. In Composer run two domains, move/rotate one and watch the local simulation continue. Transfer a moving body, verify continuity, move the camera across the distance threshold and confirm no catch-up burst. Place a box on the moving platform and verify it rides, stops and remains in its domain. Stop and compare authored state.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
