# MaterialModifier

**Header:** `<bg2e/utils/MaterialModifier.hpp>`  
**Namespace:** `bg2e::utils`

`MaterialModifier` parses a JSON material description into a reusable partial
PBR patch. Missing, null or incorrectly typed values are ignored; submesh
metadata is not changed. It patches `base::MaterialAttributes`,
`draw::MaterialBase` and `draw::Drawable` targets. Production overloads are removed.

```cpp
utils::MaterialModifier patch(jsonText, basePath);
if (patch.isValid())
{
    patch.apply(*drawable, submeshIndex);
    // Request redraw/history reset through the owning application/delegate.
}
```

Drawable overloads patch stored CPU material definitions and live material
attributes independently. They do not copy a whole material or call
`updateMaterials()`, which could overwrite unrelated runtime edits. Direct
`MaterialBase` overloads modify only that live material and do not synchronize
an owning drawable.

`applyAll(drawable, groupName)` targets an exact group name;
`applyAll(drawable, regex)` uses `std::regex_search`. The return value counts
successfully selected/applied submeshes (including valid no-op patches), or
zero for an invalid patch/no matches.

`bool changesTextureSource(uint32_t slot) const noexcept` is read-only patch
inspection for supported editor source locks. Slots 0–5 are albedo, metalness,
roughness, normal, AO and emission. An invalid patch returns false; an invalid
slot warns/returns false. It reports source assignment intent, not sampling/UV
changes. Generic direct `apply` does not enforce procedural ownership; editor
mutation owners preflight all receivers and reject locked source changes before
publishing anything. `doubleSided` is part of ordinary partial material patches.

Unlike full MaterialSerializer parsing, MaterialModifier does not interpret
`indirectTextureMode`. Its AO source/channel/UV/scale patches do not by themselves
activate baked AO/GI. Set the mode explicitly through MaterialAttributes, or use
DrawMaterialEditor's dedicated `queueIndirectMode` operation when editing through
that owner. A generic AO patch also does not automatically reset an existing baked
mode; the editor provides an explicit ordinary-AO reset policy.

For draw targets, call at a stopped scene/GPU boundary. Texture load/update
exceptions propagate, and a multi-submesh patch is not transactional: earlier
patches may have applied. The caller should request redraw and reset relevant
render histories after edits, including partial failure. The utility does not
own application invalidation policy. See the
[draw material editor](../ui/Material_Editors.md#drawmaterialeditor).

## Editable material patches

Include `<bg2e/utils/MaterialModifierDraft.hpp>` to edit a patch. Construct a
`MaterialModifierDraft` from default material values, a
`base::MaterialAttributes` snapshot, or an existing `MaterialModifier`.
`fields()` exposes serialized property names and their `FieldType`. `Value`
holds a `float`, `bool`, `uint32_t` (UV set or channel), `glm::vec2`,
`base::Color`, or a texture path as `std::string`. Use `value(name)` and
`includes(name)` to read the editable value and its inclusion state.
`value(name)` is null for an unknown field. `setValue()` edits a value
independently of `setIncluded()`. Unknown fields and invalid values are
rejected with `false`. Toggling inclusion preserves the stored value,
including zero and false.

`modifier()` creates a patch that can be applied or passed to
`lib::MaterialNode::setMaterialModifier()`. Relative texture paths from an
existing modifier keep its base path, available through `basePath()`. An empty texture path leaves the target
texture unchanged. Capturing material attributes includes file-backed texture
paths and ordinary AO. For baked AO or GI, capture excludes the indirect
texture, channel, UV set, and scale. The [Library material editor](../ui/Library_Widgets.md#librarymaterialeditor)
also excludes ordinary AO from the patches it creates or saves.
