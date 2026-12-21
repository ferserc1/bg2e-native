# PlatformTools

**Header:** `<bg2e/base/PlatformTools.hpp>`  
**Namespace:** `bg2e::base`

`PlatformTools` provides static platform identification and filesystem paths.
Returned paths do not generally imply that a file or directory exists.

| Member | Result |
|--------|--------|
| `currentPlatform()` | `Platform::macOS`, `Platform::Windows`, or `Platform::Linux`. |
| `applicationPath()` | Executable directory on Linux/Windows; application bundle directory on macOS. Independent of working directory. |
| [`defaultScenePath(sceneName)`](#defaultscenepath) | First application-relative scene directory containing the matching JSON file, or an empty path. |
| `shaderPath()` | `applicationPath()/shaders`, or `Contents/Resources/shaders` inside the macOS bundle. |
| `assetPath()` | Corresponding `assets` directory. |
| `pluginPath()` | Executable-sibling `plugins` on Linux/Windows; `Contents/Resources/plugins` in the macOS application bundle. Does not create the directory. |
| `settingsPath()` | Application settings location; requires an active `app::MainLoop` for its application ID. |
| `homePath()` | Current user's home directory. |
| [`documentsPath()`](#documentspath) | Current user's Documents location, falling back to `homePath()` if lookup fails. |
| [`defaultLibraryPath()`](#defaultlibrarypath) | Absolute path to the active host’s default catalog JSON file. |

Linux executable discovery resolves `/proc/self/exe`; Windows uses
`GetModuleFileNameW`. Discovery failures throw. Linux settings use
`~/.config/<appId>`; Windows uses local application data plus `<appId>`.
For resource paths, append your resource's relative name to the returned base.

The header also supplies `BG2E_IS_MAC`, `BG2E_IS_WINDOWS`, or `BG2E_IS_LINUX`
and global `is_mac`, `is_windows`, `is_linux` constants for platform branches.

## defaultScenePath

```cpp
static std::filesystem::path defaultScenePath(const std::string& sceneName);
```

Use [Scene startup lookup](../scene/Scene.md#startup-scenes) to follow
Composer and Player configuration. This helper takes an explicit name and
does not read `scene-config.json`. Its search locations differ.

Pass a single directory name without adding the JSON suffix. For example,
`PlatformTools::defaultScenePath("Workshop")` checks for a regular file
`Workshop/Workshop.json` and returns the absolute path ending in `Workshop`.
The caller chooses the name. The method neither creates directories nor reads
the JSON. A file with invalid contents still wins the search.

Let **A** be `applicationPath()`. Each entry below is a base directory to
which the method appends `Workshop/Workshop.json`, in order.

| Platform | First base | Fallback base |
|---|---|---|
| macOS | `A/Contents` inside the bundle | Directory containing the bundle |
| Linux | `A` | Parent of `A`, including layouts with an executable in `usr/bin` and a scene in `usr/Workshop` |
| Windows | `A` | None |

An empty name, a path with a parent, `.`, `..` or an embedded null returns
an empty path. A failed file status query skips that candidate. An empty
result after the search means no matching regular file was found.
Errors resolving the application location propagate from `applicationPath()`.

```cpp
auto folder = bg2e::base::PlatformTools::defaultScenePath("Workshop");
if (!folder.empty())
{
    auto file = bg2e::db::resolveSceneLoadPath(folder);
    // Pass file to the scene loader.
}
```

Include `<bg2e/db/scene_path.hpp>` for the second call. The
[player tutorial](../../tutorials/bg2e_player/README.md) shows how to
handle an empty result, load resources and start playback.

## documentsPath

```cpp
static std::filesystem::path documentsPath();
```

Returns the current user's Documents location. If the platform lookup fails
or returns an empty result, the method returns `homePath()`.

| Platform | Lookup |
|----------|--------|
| Linux | GLib reads the XDG Documents directory. The configuration can designate the home directory itself. |
| Windows | The Windows Shell resolves `FOLDERID_Documents`, including any redirection. |
| macOS | Foundation resolves `NSDocumentDirectory` in the user domain. |

The method does not create directories or check write access.

## defaultLibraryPath

```cpp
static std::filesystem::path defaultLibraryPath();
```

Returns an absolute path without creating files or changing the active catalog.
With no main loop or in standalone mode, the path is
`documentsPath()/bg2e Composer/libraries/default.json`. Standalone Composer
handles first use and switching between catalogs.

Development SDK hosts resolve `library-location.txt` beside the executable
(beside the app bundle on macOS) to the original `content/library/library.json`.
Packaged Player uses `Contents/Resources/library/library.json` in the macOS
bundle or `library/library.json` beside the executable on Linux and Windows.
SDK startup fixes the path for the lifetime of the loop, independently of
the working directory and scene configuration.

## See also

- [Base API](index.md)
- [API reference](reference.md)
- [Plugin discovery and lifecycle](../plugin/lifecycle.md)
- [Automatic plugin tutorial](../../tutorials/plugins/plugin.md)
