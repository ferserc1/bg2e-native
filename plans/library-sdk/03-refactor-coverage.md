# 03. Assess standalone regression coverage

[Plan](summary.md) · [Next](04-mode-and-location.md)

This is the optional checkpoint after refactoring. The inventory below comes from source inspection. It does not report test results.

## Reuse first

| Registered test | Existing evidence to retain |
| --- | --- |
| [library_round_trip](../../tests/db/library/src/main.cpp) | Hidden nodes, ID and UUID lookup, warnings, broken references, metadata, material textures, handle lifetime, importing dependencies, case-sensitive collisions, failed edit/removal/import rollback, recovery and cleanup |
| [composer_open_library](../../tests/draw/composer_library/open_library.cpp) | Empty default creation, reopening, switching catalogs and history |
| [ui_library_widgets](../../tests/ui/library_widgets/main.cpp) | Existing editor and browser integration |
| [composer_library_replay](../../tests/draw/composer_library/replay.cpp) | GPU-backed model import, export to catalog and history behavior |

Registration lives in [db/library](../../tests/db/library/CMakeLists.txt) and [CTestSuite](../../tests/CTestSuite.cmake). Confirm the assertions against the current tree before adding coverage.

## Fill demonstrated gaps

- Add a standalone web compatibility case if missing. Import two separately named BG2 packages using the same texture inputs. Copy each package alone to a clean directory, remove access to the source fixtures and verify every model dependency resolves inside the extracted package. Compare layout and warning behavior with the pre-refactor baseline. Expect neither generated `@library` paths nor an automatic `drawables` group.
- Check the default path without touching the user's real catalog. Exercise alternate open, close and restart with a scratch fixture. Verify that path lookup alone writes nothing.
- Confirm failed removal restores order and the original handles. Extend the existing rollback cases only where assertions are missing. Check the absence of db dependencies in library headers and implementations.

## Schedule

Use an authorized fresh build for the focused suite if available. Otherwise record the cases for step 11. Do not treat old binaries as evidence for the refactor. If executed, resolve refactor regressions before enabling SDK behavior. Proceed through steps 04–10 as a single development phase, collecting all further test execution for step 11.
