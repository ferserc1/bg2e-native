# 02. Material modifier editing

Build an editable representation, provisionally `utils::MaterialModifierDraft`, around the existing [MaterialModifier](../../lib/include/bg2e/utils/MaterialModifier.hpp) and material attributes. Compare its property and update conventions with the current [DrawMaterialEditor](../../lib/include/bg2e/ui/DrawMaterialEditor.hpp).

- Represent property presence independently from its value. Support inspecting and assigning a value, including or excluding it, and creating a valid `MaterialModifier`. Preserve explicit zero and false values.
- Support initialization from an existing modifier, from default material values, or from effective `MaterialAttributes`. For a new material initialized from defaults or captured attributes, include all supported properties except lightmap properties. The generic draft excludes baked lightmap textures and related settings while retaining ordinary ambient occlusion. The Library material editor also excludes ordinary AO and its sampling settings from patches it creates or saves.
- Reuse a single definition of the patch fields and supported types across editing and persistence where possible. Keep asset paths resolvable and preserve shared file references. Expose field information in a form the material controls can consume.
- Use the existing modifier result for application and `MaterialNode` for persistence. Leave scene selection and application to the host.

Automated acceptance covers absent versus explicit values, modifiers initialized from attributes, omission of lightmap data, and save/reopen with textures.
