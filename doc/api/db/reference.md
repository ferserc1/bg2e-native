# Database API Reference

Image-format and lightmap-output symbols declared by `<bg2e/db/all.hpp>`:

| Symbol | Header | Documentation |
|--------|--------|---------------|
| `ImageFormat` | `db/image.hpp` | [ImageFormat](ImageFormat.md) |
| `imageFormatFromExtension`, `imageFormatFromPath` | `db/image.hpp` | [ImageFormat](ImageFormat.md#format-discovery) |
| `extensionsForImageFormat`, `canonicalImageExtension` | `db/image.hpp` | [ImageFormat](ImageFormat.md#extension-mapping) |
| `saveImage` | `db/image.hpp` | [ImageFormat](ImageFormat.md#saving-images) |

See [SceneReferences](SceneReferences.md) for the separate representation and
draw Engine IO. Complete resource saves return bool noexcept and require explicit
false handling; the specialized output writer lives in bake.

## Library catalogs

| Symbols | Header | Documentation |
| --- | --- | --- |
| `Library`, `Node`, `NodeType`, `NodeList`, `NodeHandle`, `GroupNode`, `ModelNode`, `MaterialNode`, `ResourceReference`, `ResourceStatus` | `bg2e/lib/Library.hpp` | [Catalog model](Library.md#catalog-model) |
| `loadLibrary`, `saveLibrary`, `LibraryLoadResult`, `LibrarySaveResult`, `LibraryWarning` | `bg2e/db/library.hpp` | [File I/O](Library.md#file-io) |
| `LibraryEditSession`, `LibraryNodeEdit`, `LibraryEditResult`, `LibraryModelImport`, `LibraryImportPlan`, `LibraryImportCollision`, `LibraryRemovalReview` | `bg2e/db/LibraryEditSession.hpp` | [Edit session](Library.md#edit-session) |
| `LibraryResourceManager`, `LibraryResourceAnalysis`, `LibraryResourceFile`, `LibraryCleanupPlan`, `LibraryCleanupResult` | `bg2e/db/LibraryResourceManager.hpp` | [Resource analysis and cleanup](Library.md#resource-analysis-and-cleanup) |
