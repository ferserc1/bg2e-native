# 06. Load and save linked DrawableInstance components

[Plan](summary.md) · [Next](07-sdk-imports.md)

## Loading and ownership

- Keep [standalone BG2 import](../../lib/src/bg2e/db/scene_bg2.cpp) and existing Drawable owners intact. SDK insertion from a library uses DrawableInstance even for the first placement. Preserve transforms, joints, names, visibility, tracing and independent submesh appearance. Do not convert editable procedural owners or arbitrary existing scenes globally.
- In [DrawableInstanceComponent](../../lib/src/bg2e/scene/DrawableInstanceComponent.cpp), intercept logical references before joining with the scene base. Keep authored origin separate from physical source, cache aliases and export destinations. Resolve before loading through [the document cache](../../lib/src/bg2e/db/drawable_cache.cpp). An instance needs no owner node. Different logical IDs may resolve to one cache entry while retaining their separate authored links.
- Preserve links through pending appearance, unresolved loads, retry, clone, clipboard, undo/redo, simulation, reference-only save and Save As. Avoid file or GPU access in reference-only serialization. Keep error reporting recoverable, retaining the original token when the resource is missing.

## Complete save

[ResourceExports](../../lib/src/bg2e/db/draw_resource_io.cpp) currently stages one BG2 per used identity even without an owner and packages every effective instance material. Split the decision by binding provenance before staging.

1. For a linked SDK instance, serialize the logical path and appearance without staging geometry or recording a local export for that binding. Preserve transforms in the original model basis. Do not apply a baked local export basis twice.
2. For ordinary private sources retain existing coordinated export, collision handling, rollback, recoverable diagnostics and publication order. A private owner and linked instance may share a cache identity. Saving the private copy must never redirect the link or overwrite a library original.
3. Keep standalone complete saves self-contained and retain existing serialization for ordinary instances. Handle explicit standalone consumption of SDK-linked content only when the source catalog is known and materialize its dependencies. Do not introduce automatic linked standalone authoring.

## Material optimization

Compare each linked instance against the immutable original submesh definitions of the same geometry revision. Serialize supported local differences, retaining explicit zero, false, texture removal, sampler settings, UV sets, channels, transforms and lightmaps. An omitted source inherits the model texture. Explicit removal must survive reload. Test overlay defaults field by field because the generic material parser can supply defaults.

Skip inherited images before calling the packaging code. A scalar edit must never copy the original texture set. Local replacement images, including ones from an applied MaterialModifier, may be copied into the scene in v1. Keep runtime patches independent. Capture the effective result of Composer edits without persisting a live modifier link. Preserve existing mismatch diagnostics for changed submesh counts and do not silently discard unsupported local appearance.
