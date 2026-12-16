# bg2e application development SDK

**Implementation complete — 2026-12-16.** All three phases are complete.
The [version record](../../version.json) sets engine 4.0.0, SDK 1.0.0 and
plugin API 1.1.0. The developer will test Windows and Linux separately.
See [progress](progress.md) for verification results and remaining release checks.

## Outcome

A developer can create an independent C++20 CMake project, open it in CLion or Visual Studio Code, author components in one native plugin, edit scenes in Composer and ship the same scenes through a customized Player. The engine is precompiled for each native platform. After a component edit the developer closes the running hosts, builds the selected target and restarts it. Only the module needs compilation and deployment. No hot reload, cross-compilation service or engine checkout is required for daily application work.

The engine repository owns creation and maintenance. The application repository owns its plugin, content, customized host sources and packaging. One checkout can hold Windows, Linux and macOS binaries side by side outside Git. A distribution contains one Player executable, its module, runtime libraries and content. Composer stays in the development project.

Create seeds a playable [starter scene](scripts/contract.md#startup-scenes).
Composer and Player resolve independent startup names through the same Scene API.
Update and Add platform preserve all authored content and configuration.

## Ordered phases

| Order | Plan | Motivation and exit condition |
|---|---|---|
| 1 | [Versioning](versioning/summary.md) | Establish one authoritative version document before exporting libraries. CMake, C++ and tools agree on three independently maintained versions. |
| 2 | [Composer](composer/summary.md) | Move reusable component editing from Composer into the engine API. Reflected application components support authoring, five-step history and simulation without per-type editor code. |
| 3 | [SDK scripts](scripts/summary.md) | Produce and maintain native SDKs, share one module between both hosts, and package a standalone product for each supported OS. |

The versioning document is one work unit. Within each later phase follow the numbered files in order. Each file specifies its entry state, work and evidence required to finish. The next row in the phase index is the successor. Finish phase 1 before Composer step 01 and finish Composer through [test repair](composer/step_08.md) before scripts step 01.

## Resume protocol

1. Read the current user request, applicable AGENTS.md files, this index and [progress](progress.md). Check the worktree and preserve unrelated edits. Read the active phase summary, the named step, referenced contracts and current source. Treat a plan as a proposal whenever source and plan differ. Record discrepancies before proceeding.
2. Confirm the scope authorized for this session. This planning session authorizes Markdown only. Phase 1 has explicit permission for necessary CMake edits during implementation. For later phases obtain permission before editing CMake files or templates unless already granted. Review public API changes with the user before implementation. Review concrete Composer API signatures in phase 2 step 01. A planning document alone does not grant API approval.
3. Follow repository rules including the architecture prerequisite for engine internals. Locate the current reference if the named file has moved. Do not compile, run compilation-triggering tests, generators or packagers without explicit user authorization. The checks below describe future verification. Perform available source and document checks and record deferred checks precisely. Avoid assuming that a platform was verified from another OS.
4. Work on the recorded step. At a boundary update [progress](progress.md) in the same change. Record the step ID, date, decisions and approvals, files touched, checks and results per platform, unresolved issues and **one exact next action** with a relative link. Include instructions to resume an interrupted step without losing local work.
5. Distinguish implemented, verified, blocked and pending verification. Leave the pointer on an unfinished blocker. If implementation can continue independently of an unavailable check, record its owner step and carry it forward. Do not declare release readiness while required checks remain open. After the last step record completion or the first outstanding verification task.

## Version freeze during implementation

Do not change any release version during the three implementation phases.
These changes are pre-production. Keep the current development record intact.
After all three phases are implemented, set the final validation baseline once
to **engine 4.0.0, SDK 1.0.0, plugin API 1.1.0**. Regenerate all native exports
and validate the complete workflow with that fixed baseline. Keep it fixed
through acceptance. Begin counting subsequent version changes under the
release rules only once that validated baseline enters production. Continue
checking exact platform records and native ABI compatibility throughout.

## Release invariants

- The engine version is a manual release promise. Across native SDKs, each engine, SDK and plugin API version must match its counterpart exactly. Git identifies provenance only. No source fingerprint or automatic compatibility inference.
- Preserve current native diagnostics, ABI safeguards, plugin lifetime protections and reversible editing guarantees. Rebuild the engine and all consumers after changing the development toolchain.
- Keep responsibilities separate. Changes to SDK tooling, plugin contracts and the engine may require independent version decisions. Do not advertise SDK 1.0.0 until the complete workflow has passed its release checks.
- No changes to unrelated renderer APIs, build generators or existing standalone workflows are implied.
