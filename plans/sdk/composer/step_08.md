# 08 — Repair test compilation and execution

**Entry** Complete [step 07](step_07.md) and read the [handoff](../progress.md).
The user reported that Composer builds but some tests fail to compile during
step 02. Specific targets and diagnostics were not supplied. Address this
after the rest of phase 2, before starting phase 3.

See the [Composer regression and SDK handoff](validation.md#phase-2-evidence-and-remaining-checks).

1. Inventory the test targets and available logs. Record the platform, generator,
   configuration, toolchain, failing targets and first actionable diagnostics.
   Obtain explicit build and test authorization before compiling or running
   build-triggering checks. CMake changes still require explicit permission.
2. Build the full test suite, including targets outside the Composer dependency
   graph. Fix compilation and linkage failures at their source. Migrate outdated
   fixtures to the approved APIs and retain coverage for byte-limited clients.
3. Run the tests and repair execution failures. Exercise plugin registration,
   editing, rollback, persistence, history eviction, resource retirement and
   simulation. Keep assertions meaningful. Separate unavailable hardware or
   missing fixtures from product failures and record exact reproduction steps.
4. Rebuild and rerun affected targets, then the complete suite. Verify Composer
   still builds. Report counts, failures, skips and outstanding checks by native
   platform. Preserve the [version freeze](../summary.md#version-freeze-during-implementation).

**Exit** Record fixes and verification in [progress](../progress.md). Keep this
step open for unresolved compilation or execution failures. After the phase 2
test pass, continue with [scripts step 01](../scripts/step_01.md).
