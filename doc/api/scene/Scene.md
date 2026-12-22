# Scene startup, selection and text resources

**Header:** `<bg2e/scene/Scene.hpp>` · **Namespace:** `bg2e::scene`

See the [scene index](index.md) for graph ownership and the [scene format](../db/DrawableSceneFormat.md#node-ids-and-scene-selections) for JSON recovery rules.

## Loading a linked scene

Use `Scene::deserialize(data, basePath, resolver, progress)` to supply the
source catalog explicitly. The resolver precedes the optional progress
pointer. This creates a CPU graph. See [source catalog propagation](../db/SceneReferences.md#source-catalog-during-deserialization)
for the overloads on Node, ComponentFactoryRegistry and model components.

## Find a node by UUID

```cpp
[[nodiscard]] Node* findTarget(const std::string& uuid) const;
```

The search compares `Node::identifier()` exactly, starting at the scene root
and visiting children in depth-first order, including disabled branches.
It returns the first matching node or `nullptr` for an empty ID, a missing
target or a scene without a root. The pointer is borrowed. Resolve it again
after a tree change. A full search visits each node once.

For example, inside a component callback, resolve the target in the component's
own scene so that simulation changes the preview copy.

```cpp
auto* current = scene();
auto* node = current ? current->findTarget(_target) : nullptr;
if (node && node->light())
{
    node->light()->light().setIntensity(_intensity);
}
```

Use **Copy ID** in Composer to populate the target string. After import or
duplication, [check the reference](../../apps/draw_composer.md#node-ids-and-imported-references).

## Camera and player selection

- `setMainCamera(camera)` selects a camera belonging to the scene. `configuredMainCamera()` returns the saved view. `updateCamera()` preserves a valid selection. A missing, detached or disabled camera triggers a depth-first search for the first enabled camera. If none exists, resolution throws.
- `mainCamera()` returns the configured camera during editing. While `isSimulating()` is true it first asks the active player for a camera. No active player or a null result uses the configured view. A camera-less player can still control a character.
- `players()` enumerates one controller per enabled player node. `setMainPlayer(player)` selects the owning node. `mainPlayer()` resolves the first controller on that node in component order. Keep different players on separate nodes. Multiple controllers on one node produce [compatibility warnings](ComponentIssues.md) and can make behavior unpredictable.
- `setMainPlayer(nullptr)` explicitly selects no initial player. `resetMainPlayerSelection()` restores automatic selection of the sole enabled player. `hasPlayerSelection()` distinguishes explicit selection, including null, from automatic mode.
- During playback `setActivePlayer(player)` switches input and camera control to an enabled player in the scene. `setActivePlayer(nullptr)` clears the runtime selection. Neither operation changes the saved selections. The [simulation delegate](../physics/index.md#simulation-shortcuts-and-cursor-control) activates an eligible initial player and clears it on stop.

The scene holds weak references to the selected nodes. Renaming or reparenting a node within the graph preserves its identity. Replacing the controller on a selected node changes which component resolves. Stop playback before releasing or replacing the root.

## Text font registry

```cpp
void prepareTextFonts() noexcept;
void reloadTextFonts() noexcept;
void invalidateTextFonts() noexcept;
std::shared_ptr<const base::TextFont> textFont(const std::string& identifier) const noexcept;
bool textFontsReady() const;
uint64_t textFontVersion() const;
```

`setSceneRoot(sharedRoot)` establishes registry ownership. `prepareTextFonts()`
first gathers every TextFontComponent, including disabled nodes/later siblings,
then loads/fonts privately and publishes complete availability outcomes. All
declarations share one namespace; duplicate identifiers across collections are
disabled with diagnostics naming their owners. Limits are 128 declarations and
128 MiB of loaded source bytes per scene. Unaffected fonts remain usable.

Unchanged path/face declarations reuse immutable resources. Failed sources stay
unavailable until an authored change or explicit reload; there is no per-frame
file retry/watcher. `invalidateTextFonts()` marks the registry dirty;
`reloadTextFonts()` invalidates and immediately prepares with fresh file reads.
Graph/declaration membership edits invalidate automatically; content-only Text
edits do not reload fonts. Root release/replacement clears registry ownership.

**Ready means preparation completed, not that every font loaded.** Lookup on a
dirty/missing/ambiguous/failed entry warns (deduplicated per generation) and returns
null, never a stale resource or an implicit default. Check the handle before use.
Missing/unsupported fonts and contained I/O/allocation failures do not throw out
of these registry boundaries or discard other scene content.

Previously returned handles are immutable retained snapshots. Consumers must
track both Scene identity and textFontVersion, not only a coincident generation
number after scene transfer/undo. TextComponent performs that bookkeeping.

Scene registry mutation/loading and text realization belong to the stopped
application resource boundary; do not access a mutating registry concurrently.
`Node::loadResources(engine, progress)` prepares the owning scene's fonts before
the first component. Detached font-bearing subtrees need an owning/temporary
Scene. Schema-only `db::loadScene(path)` loads neither fonts nor GPU resources;
its engine overload performs the font-first realization pass afterward.

See [tutorial loading order](../../tutorials/text/README.md#7-register-and-load-the-font),
[TextFontComponent](TextFontComponent.md), and [resource IO](../db/DrawResourceIO.md).

## Project scenes

```cpp
static std::vector<std::string> projectScenes();
std::string projectSceneName() const;
[[nodiscard]] SceneOpenResult openProjectScene(const std::string& name);
```

Returns sorted UTF-8 folder names under [MainLoop::sdkScenePath()](../app/MainLoop.md#sdk-scene-directory).
Each immediate physical directory must contain a regular file named
`<directory>.json`. Listing skips symbolic links and does not parse the
documents or load resources. A missing startup selection does not prevent
listing. Without an active SDK or packaged host the result is empty.

`projectSceneName()` returns the current project folder name or an empty
string for a scene without a project document. Composer previews inherit
the edited document's name. Opening a scene never changes startup settings.

Pass a name from `projectScenes()` unchanged on the main thread. For example,
inside a component responding to a one-time event in the Player,

```cpp
auto* current = scene();
if (current && current->projectSceneName() != "World_02")
{
    const auto result = current->openProjectScene("World_02");
    if (result == bg2e::scene::SceneOpenResult::Accepted)
    {
        return;
    }
}
```

| SceneOpenResult | Meaning |
| --- | --- |
| Accepted | The Player queued the request for a safe point between frames. |
| Busy | Another transition is pending. The first request wins. |
| NotSupported | The host is outside SDK Player and packaged Player, including Composer simulation. |
| NotActive | The calling scene is not the active simulation managed by the Player. |
| InvalidName | The argument is empty, a path or an invalid folder name. |
| SceneNotFound | The project listing does not contain this name. |

Passing the current name explicitly reloads that scene. An accepted request
can still fail. A read or [validation](../db/SceneReferences.md#playback-validation)
failure leaves the simulation intact. Once validation succeeds, the Player
stops simulation and releases the previous scene and renderer bindings before
loading resources. Release component-owned references during shutdown.
If loading then fails, the Player tries the previous document once when it
differs from the target. This restarts from disk and loses runtime changes.
If there is no recovery document or recovery fails, the Player offers the
scene folder picker.

## Startup scenes

```cpp
static std::filesystem::path defaultEditScenePath();
static std::filesystem::path defaultSimulationScenePath();
```

Both functions return the selected **directory**. Pass it to
`bg2e::db::resolveSceneLoadPath` to obtain the JSON file. Composer calls
`Scene::defaultEditScenePath()` at startup. Player calls
`Scene::defaultSimulationScenePath()` once before prompting for a folder.
**Simulate** in Composer uses the open document, including unsaved edits.

For example, place this `scene-config.json` next to a directory named `levels`.

```json
{
  "searchPath": "levels",
  "defaultEditScene": "Workshop",
  "defaultSimulationScene": "Demo"
}
```

Composer opens `levels/Workshop/Workshop.json`. Player starts
`levels/Demo/Demo.json`. Use a folder name without a path or extension
for each role. Omit `searchPath` to put the folders beside the configuration.
Relative paths use forward slashes and start in the configuration directory.

### Lookup order

The first existing `scene-config.json` controls both roles. The resolver
never merges files or searches from the current working directory.

| Platform | Directories checked in order |
|---|---|
| macOS | `MyApp.app/Contents/MacOS`, `MyApp.app`, `MyApp.app/Contents`, then the directory containing `MyApp.app` |
| Windows and Linux | Executable directory, then its parent |

| Condition | API result | Composer | Player |
|---|---|---|---|
| No configuration, role omitted or empty name | Empty path | Keeps the new document | Opens the folder picker |
| Unreadable or malformed configuration, invalid requested name or path, or missing named document | Exception | Shows an error and keeps the new document | Shows an error and opens the picker |
| Matching regular JSON file | Directory path | Requests a normal document open | Loads the scene and starts simulation |

The resolver checks file existence. Parsing the scene and loading its
resources happen later. A failed open preserves the current document in
Composer. Player offers another folder after a load error. Cancelling the
picker exits Player cleanly.

In a [generated SDK project](../../../scripts/APPLICATION_SDK.md#startup-scenes),
edit `content/scene/scene-config.json`. The `stage_scene` target writes a
configuration with an adjusted relative path beside the development hosts.
A saved scene edit needs only a reload. Distribution includes the physical
scene tree and its own configuration.
