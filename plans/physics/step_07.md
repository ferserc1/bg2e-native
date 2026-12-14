# Step 07 — First-person visitor and character locomotion

## Implementation

Implement an opaque virtual character controller inside physics and CharacterControllerComponent and FirstPersonControllerComponent in scene. Require the character root to be a direct domain child. Character ownership consumes a capsule in its subtree, with feet at the root and an optional camera child at eye height. A player without a camera uses the configured scene view. Reject a competing rigid body or incompatible collision shapes. Register editable settings, cloning, serialization and commands for authored changes. Player can be a node composition/preset. No OpenXR dependency.

In the fixed step supply desired planar velocity, support state, maximum slope, step height, gravity and optional jump. Integrate gravity for the virtual character. Refresh support velocity after kinematic targets are prepared; inherit moving-ground velocity once at takeoff. Gate jump on support and consume the input edge once. Carry refreshed contacts and converted state across domain transfers. Support an explicit teleport with contact refresh. Preserve local up within the isolated domain.

Use relative mouse input during captured preview, yaw on root, limited pitch on eyes, normalized WASD relative to yaw and a configurable jump binding. Clear input on focus loss/exit, release the cursor on Alt+Escape in Composer and stop playback on Escape and apply mouse deltas once across multiple fixed steps. Keep camera look responsive while displaying resolved character position. Reuse existing input routing; seek approval if an additional public input API change is needed. Ensure the locomotion controller accepts motion intent independent of devices for future VR.

## Programmer validation and handoff

Run physics tests for steps, steep slopes, falling, jump gating, moving support and transfer. In Composer create a visitor, walk diagonally and look up while moving through a doorway. Walk stairs in both directions, ride the platform without reparenting, jump during ascent, land and step off. Switch focus while holding W and re-enter. Stop and verify camera, transforms and authored settings are restored.

Report the actual changes, test names, CMake regeneration requirement and results still awaiting programmer confirmation. Update [progress.md](progress.md) using the [resume instructions](summary.md#how-to-resume).
