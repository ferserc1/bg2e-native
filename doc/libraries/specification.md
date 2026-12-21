# Library format and C++ SDK behavior

A bg2 engine library is a JSON file containing an ordered tree of groups, 3D models, and material modifiers. All three node types can coexist in a library. A library also has a resource directory next to its JSON file, named after the file without its extension.

This specification defines version 1.2 and the intended behavior of the C++ library API and `bg2e::ui`.

## File structure

The top-level JSON value is an object.

| Property | JSON type | Meaning |
| --- | --- | --- |
| `fileType` | String | Format marker. Writers emit `"vwgl::library"`. |
| `version` | String | Format version. Writers emit `"1.2"`. Readers assume `"1.2"` when the field is absent. |
| `root` | Array of node objects | Ordered list of top-level nodes. Use an empty array for an empty library. |

The reader attempts to load versions newer than it supports using the fields it recognizes. It may log a warning about the version. Version 1.1 uses the same tree structure and an older material modifier representation. See [Material modifiers](#material-modifiers).

## Node types

Every node is a JSON object. The only required node field is `type`. A missing, invalid, or unknown `type` produces a warning and the reader skips that node. If the skipped object contains children, they are skipped with it. Loading continues for other nodes. A node's type is fixed once the node is created.

### Common properties

| Property | JSON type | Meaning |
| --- | --- | --- |
| `type` | String | Required. One of `"group"`, `"model"`, or `"material"`. |
| `id` | String | Optional identifier scoped to the node's siblings. The top-level list is a single sibling scope. |
| `uuid` | String | Optional persistent identifier in the input file. Loading retains supplied UUIDs and generates UUIDs for nodes that lack them. Saving writes both supplied and generated UUIDs. |
| `name` | String | Optional display name. |
| `icon` | String or null | Optional path to an icon in the resource directory. A missing, null, or empty icon path uses the UI's default icon for the node type. |
| `hidden` | Boolean or null | Optional visibility flag. Only the JSON value `true` marks the node hidden. `false`, `null`, and omission leave it visible. |
| `metadata` | Any JSON value | Optional application data. Supports strings, numbers, booleans, null, arrays, and objects, including recursive combinations. |

### Type-specific properties

| `type` | Property | JSON type | Meaning |
| --- | --- | --- | --- |
| `group` | `children` | Array of node objects | Optional ordered list of children. A group without children is empty. Groups may contain any of the three node types, including other groups. |
| `model` | `file` | String | Optional path to the model file in the resource directory. An empty string represents an unset path. |
| `material` | `materialModifier` | Object | Optional partial PBR material definition using the current C++ modifier format. |

Top-level nodes and group children use the same definitions. A group with the ID `filters` follows the ordinary group rules. Applications may use it for catalog data.

Readers silently ignore unrecognized node fields, including `folderName`, `selected`, the deprecated `materialType`, and a top-level node property named `infoLink`. These fields are outside the SDK format and have no round-trip preservation requirement. Keys inside `metadata` carry application-defined meanings regardless of their names.

## Identity and lookup

- A node is independently addressable in memory through its object identity, even when it has no ID or display name.
- New nodes receive a generated UUID. `Node::setUuid` stores a nonempty UUID as supplied. Passing an empty string generates a fresh UUID.
- `Node::handle()` provides a non-owning edit target that survives changes to the node's ID and UUID. `NodeHandle::get()` returns null after the node, an ancestor, or the catalog is removed. Reinserting a removed node requires a new handle.
- UUID lookup is scoped to the library. Repeated UUIDs produce a warning and do not prevent loading. A lookup returns only one of the matching nodes. Which node it returns is unspecified.
- ID lookup uses the full path of IDs from the root, with `/` as the separator. For example, `SOFAS/ARI/3DARIPU00DSB` identifies a model under two groups. A lookup path requires an ID for the node and every ancestor in the path. Such paths are unavailable for nodes with missing or empty IDs and for descendants of groups with missing or empty IDs. These nodes can still be found by UUID.
- Sibling IDs are expected to be unique. Ambiguous sibling IDs or repeated full ID paths produce a warning and do not prevent loading. ID paths are case-sensitive. Lookup follows catalog order and returns the first complete match. A group with no matching descendant does not mask a later complete path. A broken or wrong-type complete match stops lookup. Multiple nodes in a sibling scope without identifying information also produce a warning and retain separate in-memory identities.
- API searches include hidden nodes. This applies regardless of how a library widget is configured.

## SDK application catalogs

The [SDK quickstart](../sdk_quickstart_part_3.md) shows the template catalog
in Composer. The [library API](../api/db/Library.md) describes the runtime
lookup and publication rules.

An SDK project owns one physical `content/library/library.json` and its sibling
`content/library/library/` directory. Both must exist. A valid empty catalog is
`{"fileType":"vwgl::library","version":"1.2","root":[]}`. SDK startup requires
both markers and recognized node types. Optional fields for the general
reader are described below. A shipped model needs a usable BG2 or prefab
JSON file and a shipped material needs a modifier object.

Scene and prefab model fields use `@library/parts/latch` to address the
catalog ID path `parts/latch`. Only IDs participate. Empty segments, dot
segments, backslashes and filesystem suffixes appended to an ID are
invalid. The physical extension comes from the catalog's `file` field. Renaming a
parent or changing sibling order can break or redirect existing references.
Composer checks uniqueness before insertion. Inspect saved callers and
plugin code before renaming an ID. Metadata stays opaque.

A prefab is a model entry with a scene JSON file. Its placements use
`DrawableInstance` links to BG2 entries. Expansion creates independent scene
nodes. Instance appearance is scene-local. Generated originals can live
under the hidden `drawables` group. A release includes the full catalog tree
even for entries reached only by code.

Standalone imports retain independent model folders with their dependencies
so a web client can extract one package. SDK imports can share a physical
package. Two identical copies at different normalized full paths remain
independent. External source associations expire when the edit session ends.
Use a registered path or logical link to reuse a package across sessions.

## Resources

For a library at `<directory>/catalog.json`, resolve SDK resource references against `<directory>/catalog/`. For example, `"file": "chairs/chair.bg2"` refers to `<directory>/catalog/chairs/chair.bg2`.

This rule applies to model files, node icons, and texture paths in material modifiers. Resource references written by the SDK are relative paths within the associated resource directory. Group membership does not alter the base directory. Any file or URL mentioned in `metadata` remains ordinary JSON data. This includes relative paths, absolute paths, and URLs. The application is responsible for interpreting and resolving those strings.

### Loading

Load a node with a broken resource reference and log a warning. Retain enough information about the broken reference for the UI to identify it. A missing or empty reference is unset. For a texture in a material modifier, a broken reference behaves as unset when applying the modifier, so it leaves the target texture unchanged.

### Saving

Place all referenced resources in the directory associated with the destination library file. If the file is saved under a different name or in a different location, make the resources available under the new resource directory and write paths relative to it. This includes the files needed by referenced assets.

For each broken reference, emit a warning and write the associated field as an empty string. This applies to model files, icons, and modifier texture paths. On the next load, the empty field is treated as unset. Metadata is written as JSON data without resource relocation.

### Persistent editing and resource review

`bg2e::db::LibraryEditSession` opens an existing catalog. Its confirmed edits
publish immediately. A failed operation leaves the last persisted catalog in
memory and discards copies created for that operation. Node handles remain
valid across confirmed edits and are invalidated when their nodes are removed.
Review a sibling selection with `reviewRemoval()` and submit only the
confirmed removable entries to `removeNodes()`. Removing entries leaves
their files in the resource directory.

`planImport()` reviews named model folders against the destination filesystem.
If several batch items would use the same folder, the review reports all of
them as collisions. Submit the plan to import its eligible subset. A file import
uses the filename stem. The host can supply a drawable name or its node name
when importing a staged scene export through the same flow. IDs capitalize
ASCII letters and replace ASCII whitespace with underscores. Recovery uses the
existing relative BG2 path and its dependencies in place.

`LibraryResourceManager::analyze()` reports resource-relative paths for used,
missing, and unused files. Supported model formats contribute their
dependencies. Inspection warnings remain visible during cleanup review.
`createCleanupPlan()` accepts the user-confirmed subset of unused files.
`executeCleanup()` rechecks that subset and reports deletions and individual
failures.

The host must keep exclusive write access to an open library and its resource
directory, block catalog edits during resource review, and refresh the review
after recovery or cleanup. External writers are outside this contract.

## Material modifiers

A material modifier is a patch applied to a PBR material. An absent, null, incorrectly typed, or otherwise unsupported property leaves the corresponding target setting unchanged. A valid value such as `false` or `0` is an explicit setting. An empty string is unset for a texture property.

The current [C++ interface](../../lib/include/bg2e/utils/MaterialModifier.hpp) and [implementation](../../lib/src/bg2e/utils/MaterialModifier.cpp) define the accepted properties. All modifier properties are optional. If the `class` discriminator is provided, the supported value is `"PBRMaterial"`.

| Value type | Properties |
| --- | --- |
| Number | `alphaCutoff`, `refractionFactor`, `metalness`, `roughness`, `sheenIntensity`, `lightEmission` |
| Boolean | `isTransparent`, `isSolid`, `unlit`, `doubleSided`, `metalnessInvert`, `roughnessInvert`, `lightEmissionInvert` |
| UV set index, integer 0 or 1 | `albedoUV`, `metalnessUV`, `roughnessUV`, `normalUV`, `ambientOcclussionUV`, `lightEmissionUV` |
| Texture channel index, integer 0 through 3 | `metalnessChannel`, `roughnessChannel`, `ambientOcclussionChannel`, `lightEmissionChannel` |
| Two-number scale array | `albedoScale`, `normalScale`, `metalnessScale`, `roughnessScale`, `ambientOcclussionScale`, `lightEmissionScale` |
| RGB or RGBA color array | `albedo`, `fresnelTint`, `sheenColor` |
| Texture path string | `albedoTexture`, `normalTexture`, `metalnessTexture`, `roughnessTexture`, `ambientOcclussion`, `lightEmissionTexture` |

The file format accepts the AO texture and its sampling properties listed
above. The [Library material editor](../api/ui/Library_Widgets.md#librarymaterialeditor)
keeps these mesh-specific settings out of the patches it creates or saves.
Opening a catalog leaves its stored properties intact.

The library reader loads the compatible subset of a version 1.1 modifier. Legacy properties and values unsupported by the current C++ modifier, such as `diffuse`, `metallic`, a vector in `normal`, or a numeric `ambientOcclussion`, are ignored. A future explicit import action will handle migration of legacy fields.

## C++ UI behavior

- The library widget supports an option to show or suppress hidden nodes in the tree. Composer shows hidden nodes. Search results display matching nodes even when they are hidden in the tree.
- The widget displays a default icon for each node type when the node has no icon. Broken model, icon, and texture references are indicated in the UI.
- Node editors keep the node type fixed.
- `bg2e::ui` provides a reusable JSON value editor, used by the library UI for `metadata`. It can edit any JSON root value and add, edit, or remove members of objects and elements of arrays at any nesting level. It supports strings, numbers, booleans, null, arrays, and objects. Users enter object keys and string values as literal text. String values support multiple lines, and the serializer escapes the text when writing JSON.
- The material modifier editor reuses the existing material editor controls where possible. Each modifier property has an independent way to indicate whether the patch defines it, such as a checkbox beside the existing property control. Disabling a property leaves that setting unchanged when the modifier is applied.

## Example

```json
{
  "fileType": "vwgl::library",
  "version": "1.2",
  "root": [
    {
      "type": "group",
      "id": "seating",
      "name": "Seating",
      "children": [
        {
          "type": "model",
          "id": "chair",
          "name": "Chair",
          "file": "chairs/chair.bg2"
        },
        {
          "type": "material",
          "id": "fabric",
          "name": "Fabric",
          "icon": "fabric/preview.jpg",
          "materialModifier": {
            "class": "PBRMaterial",
            "albedoTexture": "fabric/albedo.jpg",
            "roughness": 0.8
          },
          "metadata": {
            "tags": ["upholstery"],
            "catalog": { "active": true, "priority": 2 }
          }
        }
      ]
    }
  ]
}
```

This example is valid input without UUIDs. Saving it through the SDK writes a UUID for each node.
