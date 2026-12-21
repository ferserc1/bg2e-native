# 05. Resolve library references

[Plan](summary.md) · [Next](06-instances-and-save.md)

## Contract

A serialized model reference may be `@library/models/building/house1`. Its ID path is `models/building/house1`. The catalog entry is a `ModelNode` whose `file` might be `building/house1/house1.json`. With the project catalog at `content/library/library.json`, the result is `content/library/library/building/house1/house1.json`. Never derive the file or its extension from the IDs.

1. Reuse [Library::findByIdPath](../../lib/src/bg2e/lib/Library.cpp) and ResourceReference checks. Preserve exact case, hidden-node lookup, ordered first complete match and optional IDs in existing catalogs. Once a match is selected report wrong type or broken file instead of silently choosing another match. Duplicate sibling IDs remain editable and produce manual analysis warnings. Repeated IDs in different branches are valid.
2. Keep catalog-relative resource paths within their actual resource directory. Reject malformed logical references before path normalization. Support ordinary relative and absolute filesystem paths through the existing pipeline. Recognize the reserved prefix only in supported resource fields and contexts. Never rewrite arbitrary JSON, plugin strings or metadata.
3. Provide a convenient default lookup for SDK callers accepting a bare ID path. Distinguish node lookup, physical model/prefab file resolution and material retrieval. A MaterialNode embeds a partial MaterialModifier with catalog-relative textures. Groups have no loadable file. Supply the catalog from the host or db without opening it inside lib. Review the public entry points before implementation.
4. Resolve SDK references against the fixed project catalog. When intentionally importing from another catalog, resolve source links in their original context before mapping into the destination. An external document with unknown origin and library links needs explicit source context or an actionable unresolved-reference report. Avoid accidental matches against unrelated IDs.
5. Keep original logical references for round trips and diagnostics. Pass resolved physical paths to model readers and caches. Share the resolver with CPU document inspection, load progress, resource analysis, prefab conversion, simulation and rendering. Include document, node, property, logical ID and cause in failures.

## Boundaries

Only catalog nodes are addressable. No physical suffix syntax, UUID fallback or per-scene catalog. The normal scene model slot expects geometry. A prefab JSON enters through subtree instantiation. Resolve texture dependencies of a BG2 relative to that BG2 as before. Runtime modifier use must work without Composer or a scene save.
