# Engine simulation and Composer preview

Status — awaiting programmer validation. The scene reference path, engine delegate, graph input, character commands and Composer preview are integrated in source. The developer verified the previous build and simulation exit and reported less than 10 MB of additional memory for a 500 MB scene. This is a single observation, not a peak allocation profile. The developer confirmed the inspector and history changes work. The developer confirmed Option+Escape on macOS. The new reference recovery and inspector warnings await build and runtime validation.

## 1. Scene identity and document references

- Give every newly constructed Node a read-only UUID through identifier(). Use a node-specific UUID generator. The current utils::uniqueId() contract does not guarantee UUIDs. Keep identity stable throughout the node lifetime, including saves. Duplication creates fresh identities.
- During save, build a temporary map for the nodes actually written, check uniqueness and emit each node's id. Write mainCamera and mainPlayer once at document level alongside fileType, version and scene. They refer to the owning node of the configured component. Warn in the inspector about multiple player controllers or cameras on one node. Use the first player controller in component order. Never serialize the effective simulation camera, active player override or running state.
- During load, build a document-local UUID-to-node map, then resolve references after assembling the graph. Use the existing generated UUID for legacy nodes without an id. Resolve file UUIDs within each input document. Construct fresh runtime UUIDs so repeated imports remain independent. Warn about duplicate IDs, keep references pointing to the first occurrence and retain fresh UUIDs for later occurrences. Release temporary maps after resolution. Use direct lifetime-safe references in memory.
- Check all save and load paths, including Composer, reference-only serialization, subtree exports and nested imports. Keep reference scopes local to each document. Diagnose broken references and avoid writing dangling IDs. Use the document selection. Legacy scenes without it select the first enabled camera in traversal order. Fall back to the first usable camera when necessary. Require at least one usable camera in Composer.
- For legacy files with no player selection, select the sole eligible player if present. With several candidates leave the choice to the author. Explicit null means no initial player. Warn about invalid player references and leave the initial selection empty. Warn about invalid camera references and resolve the first enabled camera or report the existing no-camera error. Keep configured selections separate from runtime overrides.

## 2. Scene, player and renderer

- Expose read-only Scene::isSimulating(), configuredMainCamera(), mainPlayer(), activePlayer(), player enumeration and selection. Preserve the configured camera across updateCamera(), graph refresh and workspace transitions. Invalidate stale references on removal, replacement or disablement. Search only when selection needs resolution.
- Resolve Scene::mainCamera() before rendering each frame. In simulation use the active player's usable camera if available. In every other case use the configured camera. Keep fallback entirely in Scene. Ensure RendererDeferred and view-dependent state follow changes without relying on traversal order.
- Introduce PlayerControllerComponent as the reusable base and adapt FirstPersonControllerComponent, preserving its serialized type. Scope is limited to the base and FPS. The virtual camera() searches the owner then enabled descendants in deterministic order and may return nullptr. Cache successful resolution with invalidation on relevant graph changes. Support a camera-less player, including movement without an eye transform. Validate camera-specific operations only when applicable.
- Allow multiple players. On activation changes clear pending input, movement and capture on the previous controller. Resolve the new view without rebuilding physics. OrbitCameraComponent handles input and updates only while controlling the effective camera, including via an ancestor. Clear stale gestures when switching views.

## 3. Simulation lifecycle and input

- Integrate physics::SimulationDelegate with Application. Support starting, advancing and stopping a supplied scene independently of Composer. Move reusable domain binding, body preparation, scheduling, suspension, transfers and pose synchronization into the engine. Preserve fixed-step behavior, resource cleanup and rollback on failure. Allow simulation with zero domains.
- Provide component lifecycle hooks for simulation start, stop and fixed-step preparation and publication. Keep character binding, movement intent, jump consumption and pose publication in CharacterControllerComponent. Both player and AI callers can use the same commands. Keep FPS input, orientation and movement decisions in the FPS component.
- Extend InputDelegate, InputVisitor and Component for relative motion and capture through the engine input system. Preserve absolute coordinates and existing callbacks. Send viewport events through the active graph exactly once in both modes. Remove Composer's visitor-specific branches and direct orbit dispatch. Allow concurrent listeners. Release capture and clear held state on focus loss, player change, stop and failed start.

## 4. Composer isolation and resources

- Build a dedicated simulation copy preserving hierarchy, disabled branches, behavior components, all cameras, players and internal references. Resolve references against the copied nodes in a second pass. Keep the evaluated snapshot used for baking and export separate. Report components that cannot be isolated safely.
- Replace DrawableComponent with DrawableInstanceComponent in the preview, retaining shared geometry through the drawable cache. Handle uncached sources explicitly through shared registration or a clear diagnostic. Preserve appearance, submesh transforms, visibility and tracing. Copy mutable material state. Keep every existing clone() contract and implementation intact.
- Enable caching before the first instance texture load and restore each original material flag on exit or startup failure. MaterialBase defaults to cache disabled and currently consults TextureCache for filesystem textures only. Use compatible cached images for source and preview, checking cache keys, device ownership, lifetime, reload and independent material edits. Verify memory-backed and procedural textures separately. Keep memory measurements manual.
- Composer owns workspace transitions, preview creation and disposal, document history, player selection UI and editor overlay participation. Skip GizmoAndSelectionRenderer during simulation and restore its previous state on return. Restore the original document on stop or failure.

## 5. Acceptance

- Round-trip a non-first configured camera and player, rename and reparent them, duplicate nodes and import the same subtree twice. Exercise legacy files, duplicate IDs, explicit null and broken references. Save during a runtime override and verify configured selections.
- Test editing, orbit-only playback, camera-less player with an external view, multiple players, live switching, simultaneous event listeners and capture loss. Verify stable camera selection across refresh without repeated graph scans.
- Exercise a standalone application, an NPC using the character movement interface, zero domains, moving platforms, transfers, suspension and failed startup. Verify original camera, selection, history and document state after stop.
- Compare geometry and image identities and memory across repeated preview sessions. Verify independent material edits and full drawable cloning outside preview.

## 6. Application input policy after the existing tasks

- Keep controller movement and view input in the scene graph. The simulation delegate owns mouse capture and optional shortcut bindings. Leave shortcuts unbound by default. Allow components to request and release relative mode for menus.
- In Composer use Escape for Stop Simulation and Alt+Escape (Option+Escape on macOS) for Release Cursor. Register both in Simulation. Keep the editor's deferred workspace transition.
- Honor the last explicit request. The active FPS requests capture in simulationStarted() and on later activation. Applications temporarily release an existing capture through releaseIfNeeded() and explicitly restore it with restoreCapture(). Composer restores only on a viewport click. A newer component request cancels the pending restore.
