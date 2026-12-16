# 01 — Specify the CLI, manifests and ownership boundaries

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Confirm phase prerequisites.

## Work

1. Compare both standalone creators and updaters with the three package scripts. Identify reusable checks and differences such as existing products versus fresh builds, shared versus per-configuration locations and separate paired native headers. Define one common contract for both front ends.
2. Specify destination, product name and stable identifier, configuration selection, Vulkan SDK override and explicit maintenance mode. For all three operations, omit the configuration to build both Debug and Release or specify one to build only that configuration. Update refreshes both hosts by default and allows either or both to be excluded independently. Add platform rejects host refresh options. Reject ambiguous combinations, invalid names, unsafe destinations, unknown project layouts and missing inputs before modifying files. Keep paths with spaces and non-ASCII characters intact.
3. Define sdk/version.json as the project release record. Define a separate project format revision and product metadata. Specify build-info.json with engine, SDK and plugin API triples, Git commit when available, OS, architecture, build configuration, compiler, runtime and deployment target. Distinguish invalid layout from a release mismatch. For platform admission compare the three release triples against the project record. Define consistent OS and architecture identifiers and Debug/Release spelling for the flat path `sdk/platforms/<os>_<architecture>_<configuration>/` across exporters, importers and packaging.
4. Define file ownership independently of project version control. Accept a missing, empty or populated native directory tree. Keep a reproducible baseline for host refresh or stage a side-by-side comparison when changes cannot be classified safely. Define noninteractive conflict reporting, stable exit outcomes and rollback behavior.

## Acceptance and handoff

Review representative manifests and a decision table for new, matching, missing, stale, malformed and partially copied SDKs. Include patch-only mismatch, differing commits, release changes and locally customized hosts, all Update host selections and invalid Add platform refresh requests. Record the shared argument contract before writing front ends.

Update [progress](../progress.md) with evidence and pending checks. Next [step 02](step_02.md).
