# 01. Catalog editing

Extend the typed model in `bg2e::lib`. Start with [Library.hpp](../../lib/include/bg2e/lib/Library.hpp) and reuse its node ownership, ordered `NodeList`, and existing metadata representation.

- Add an explicit UUID setter consistent with the existing setters. Generate UUIDs for new nodes through the existing creation path. Retain the UUID the user edits and persist it with the node.
- Use a session-local identity for selection and edits. It must survive changes to the node's ID and UUID and distinguish nodes with duplicate identifiers. Prefer existing stable object identity where sufficient. Add a handle only where needed for reliable selection or publication across edits. Invalidate identity when its node or catalog is removed.
- Keep the node type fixed. Continue to accept duplicate IDs and UUIDs. The existing load and save warnings remain useful. Interactive detection and suggested repairs are future work.
- Preserve lookup behavior, including hidden nodes and full paths through named groups. Keep metadata as `json::JsonNode` values.

Automated acceptance covers editing and persisting UUIDs, retaining independent edit targets with duplicate IDs or UUIDs, and invalidating a deleted selection safely. Extend the existing library CTest coverage where practical.
