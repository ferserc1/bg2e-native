# Scene graph contracts

Start with [Writing a scene component](Component.md) for lifecycle callbacks,
scene access, persistence, dependency diagnostics and a complete animated component
for standalone applications and SDK plugins.

For the on-disk owner and instance component schemas, see the
[drawable scene format](../db/DrawableSceneFormat.md).

Headers: `<bg2e/scene/Scene.hpp>`, `<bg2e/scene/Node.hpp>`, `<bg2e/scene/Component.hpp>` and `<bg2e/scene/ComponentFactoryRegistry.hpp>`. Scene parsing is graphics-free; resource realization accepts an explicit draw Engine. Production Engine overloads, scene native Drawables and scene::vk bindings are removed.

`Scene::releaseSceneRoot()` transfers the complete shared root, clears its Scene back-pointer/caches and leaves `rootNode()` null. Consumers may unwrap one synthetic single-root level; preserve multi-root containers. `Node::getComponent<T>()` normally prefers an exact type, then a compatible subclass. For `PlayerControllerComponent` the first compatible controller in component order wins. `Node::clone()` rejects null, shared, already-owned or sliced component clones. Mutable draw geometry/material realizations and camera projections must remain independent; custom component/projection subclasses override clone with their concrete type.

Custom schema factories construct detached instances with the registered typeName. Implement graphics-free `deserialize`/`serializeReferences` and separate `loadResources(draw::Engine&, progress)`. Unknown/unregistered types and invalid nonobject entries warn/skip; registered parser/resource errors remain distinct. Typed saves omit skipped data; raw document IO preserves unknown JSON. See [schema/reference IO](../db/SceneReferences.md) and [complete resource IO](../db/DrawResourceIO.md).

`setMainEnvironment(EnvironmentComponent*)` opts into explicit selection; nullptr intentionally selects renderer defaults. `hasExplicitMainEnvironment()` distinguishes this mode, and `resetMainEnvironmentSelection()` restores automatic discovery. Weak component/node ownership and enabled membership checks prevent foreign/detached sources. Root release/replacement clears selection. Renderer extraction, generation and live settings use the same selected source. See [environment semantics](../draw/Environment.md), including Composer's fresh-load/removal policy and nonpersistent active selection.

Applications own dirty state, history/bake invalidation and document/job identities. Queue mutations at stopped boundaries and validate membership when they execute. Graph primitives do not supply Composer's camera restrictions, worker services or batch transactions. See [safe updates](../../safe_update_scene.md) and [Composer](../../apps/draw_composer.md).

[Component editing](ComponentEditing.md) covers reversible application settings, structural commands and Composer document checks.

## Node identity and view selection

See [startup scenes](Scene.md#startup-scenes) for the independent Composer
and Player defaults and their configuration search order.

`Node::identifier()` returns the persistent ID of a node within its tree.
A new node receives a UUID. The first occurrence of each nonempty string ID keeps its saved value.
The same UUID may occur in independent trees. Scope lookups and caches to
the active tree with [`Scene::findTarget(uuid)`](Scene.md#find-a-node-by-uuid),
especially when editing and simulation coexist.

`Node::clone()` assigns new UUIDs throughout the copied subtree.
`Node::createSnapshotNode()` returns an empty,
detached node with the same name and ID for use in an independent tree.
Composer uses it when assembling the simulation preview. See
[selection and camera fallback](Scene.md#camera-and-player-selection) and
[node IDs](../db/DrawableSceneFormat.md#node-ids-and-scene-selections).

## Physics components

These registered components support detached cloning, reference serialization and dependency diagnostics. Use `validateNodeComponents()` to collect both placement and compatibility diagnostics after assembling the tree. Components with nested `Settings` expose `const Settings& settings() const` and `void setSettings(const Settings& settings)`. Copy the settings, edit the copy and submit it together. Check the individual component pages for validation behavior. See the [implementation](../../../lib/src/bg2e/scene/PhysicsComponents.cpp), [schema](../db/DrawableSceneFormat.md#physics-components) and [CPU runtime](../physics/index.md).

- [PhysicsDomainComponent](PhysicsDomainComponent.md) establishes the local frame.
- [ColliderComponent](ColliderComponent.md) supplies a collision piece.
- [RigidBodyComponent](RigidBodyComponent.md) groups pieces and specifies motion.
- [CharacterControllerComponent](CharacterControllerComponent.md) resolves the walking capsule.
- [TriggerComponent](TriggerComponent.md) broadcasts overlap events to both nodes.
- [TriggerBaseComponent](TriggerBaseComponent.md) provides independent sensors for plugins and interaction stations.
- [PlayerControllerComponent](Scene.md#camera-and-player-selection) provides activation and optional camera lookup.
- [FirstPersonControllerComponent](FirstPersonControllerComponent.md) configures visitor input and eye placement.

## Geometry builders and captured camera input

- [GeometryBuilderComponent](GeometryBuilderComponent.md) documents recipe ownership,
  component placement and publication of drawable and collider outputs.
- [OrbitCameraComponent capture](OrbitCameraComponent.md) documents input forwarding
  for tools that arbitrate pointer gestures.

## UI panels

- [UserInterfaceComponent](UserInterfaceComponent.md) draws C++ widgets on a physical panel in a windowed scene.
- [UIInteractionComponent](UIInteractionComponent.md) controls camera placement and routes simulation input to panels.
- [LabelGenerator](../ui/LabelGenerator.md) provides automatic and keyed widget IDs.

## Editable text

- [TextFontComponent](TextFontComponent.md): scene-wide declaration collections, source paths and notices.
- [Scene font registry](Scene.md#text-font-registry): gather all declarations before loading any text; nullable cached availability.
- [TextComponent](TextComponent.md): one procedural quad/conventional material, stopped regeneration, +Z readable front, clone/recovery/persistence.
- [DrawableComponent export query](DrawableComponent.md): skip BG2 export without skipping component data.
- [Beginner tutorial](../../tutorials/text/README.md): complete window/floor/live Hello World with directional glyph shadows.

Text/font parsers/resource boundaries warn and recover instead of propagating
recoverable errors. One unavailable font/text does not abort the rest of the
scene. Null Text/TextFonts serializers propagate a save failure rather than being
silently dropped. These specific recovery contracts do not turn arbitrary custom
registered component failures into nonthrowing operations.

DrawableComponent is an exclusive draw::Drawable resource owner. `drawable()`
returns its realization; const component access returns const Drawable.
`setDrawable` replaces geometry within its identity and `rebindResource` explicitly
changes identity. Cross-device and duplicate-owner claims reject. CPU source
references remain separate. Owner clones are independent; instance clones share
geometry and copy appearance. Node::drawable excludes helpers, Text, UI panels and instances;
use drawableRender for common rendering/appearance and drawableInstance for the
concrete instance. There is no alternate native scene Drawable accessor.

ComponentFactoryRegistry::registerComponent(name, defaultCreator) registers a
CPU constructor; create(data, path) parses the schema, and the draw Engine overload
then calls loadResources. For SDK documents the
[resolver overloads](../db/SceneReferences.md#source-catalog-during-deserialization)
keep one source catalog across scene, node and component loading.
Registered failures propagate; unknown types warn/skip.
`serializeReferences` and engine-aware complete DB saves replace Node's old implicit
resource-export serialize path. Component::serialize remains a graphics-free common
attribute hook; DrawableComponent's override is reference-only.

DrawableRegistry retains name uniqueness for draw resources. BoundingBox retains
transformed visible geometry filtering using geo::MeshPNUUT. ResizeViewportVisitor
retains generic extent conversion and graphics-free component callbacks, alongside
Find/Update/Input/Transform visitors. Render traversal/bindings live in draw.

## Component compatibility

Allow incompatible components to coexist on a node. Each component detects
conflicts during inspection and supplies a warning and a suggested solution
for its own inspector section. Node attachment and editor add commands must
not check compatibility or reject an addition because of a conflict.
See [Component issues and reversible fixes](ComponentIssues.md).

## Shared drawable resources

- [DrawableRenderComponent](DrawableRenderComponent.md): common rendering/appearance contract.
- [DrawableComponent](DrawableComponent.md): exclusive mutable model owner.
- [DrawableInstanceComponent](DrawableInstanceComponent.md): independent appearance over shared geometry/BLAS.
- [Architecture](../../architecture/drawable_caches_and_instances.md): persistence, replacement and cleanup boundaries.

## Environment capture

[EnvironmentCaptureComponent](EnvironmentCaptureComponent.md) renders a panorama or six face images from an authored position and exposes synchronous and incremental export.
