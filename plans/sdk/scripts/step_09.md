# 09 — Package and verify the Linux AppImage

**Entry** Read the [phase contract](summary.md) and [handoff](../progress.md). Requires step 08.

## Work

1. Adapt scripts/package_appimage.sh and linux_deploy_deps.sh for the generated Player. Remove the hardcoded Composer identity and repository package_linux.sh invocation. Use the existing linuxdeploy, GTK and AppImage tool workflow and document the oldest supported build environment.
2. Assemble AppDir with the executable in usr/bin, plugins, shaders and assets under usr/bin, libraries under usr/lib and usr/scene-config.json pointing to named scenes under usr/scene. Provide the application desktop file, icon, AppRun and license notices. Keep startup independent of the directory containing the downloaded image.
3. Resolve transitive ELF dependencies for both executable and module. Preserve the existing GL dispatch and GTK handling where required. Verify or adjust relative RPATHs for the relocated module and host so both resolve one engine. Do not rely on the development module's parent directory containing libbg2e.so.
4. Generate the versioned AppImage and optionally a portable archive with its own validated paths. Check executable bits, resource lookup through /proc/self/exe and read-only content behavior.

## Acceptance and handoff

Launch the mounted and extracted image on a clean compatible system. Test module behavior, auto-loaded scene, physics, user preferences and native dialog fallback. Check supported X11 and Wayland sessions. Record any external runtime requirements and unresolved library paths.

Update [progress](../progress.md) with evidence and pending checks. Next [step 10](step_10.md).
