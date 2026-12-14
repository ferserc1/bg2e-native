# Application API Reference

Class and function catalog for `bg2e::app`. The umbrella header is
`<bg2e/app/all.hpp>`.

## Lifecycle

| Symbol | Header | Description |
|--------|--------|-------------|
| [`Application`](Application_and_input.md#application) | `Application.hpp` | Stores render, input, UI and optional simulation delegates. |
| [`MainLoop`](MainLoop.md) | `MainLoop.hpp` | Interactive lifecycle, event processing, frame scheduling, timers, and safe work. |
| [`WindowConfig`](MainLoop.md#windowconfig) | `MainLoop.hpp` | Initial window position, size, state, flags, and size persistence. |
| `SafeUpdateToken` | `MainLoop.hpp` | Lifetime guard for queued safe updates. |

### Execution selection

| Member | Description |
|--------|-------------|
| `MainLoop::run(Application*)` | Draw execution with platform-default EngineConfig. |
| `MainLoop::run(Application*, const draw::EngineConfig&)` | Draw with explicit backend/format/validation configuration. |
| `Application::setRenderDelegate(shared_ptr<draw::RenderLoopDelegate>)` | Sets the sole graphics delegate; nullptr clears it. |
| `Application::renderDelegate()` | Mutable reference to the draw graphics delegate. |

See [validation and runtime availability](MainLoop.md#execution-selection-and-validation).
The internal graphics execution interface is not an application API.
[draw API reference](../draw/reference.md) documents its contracts.
### MainLoop scheduling

| Member | Description |
|--------|-------------|
| `setBackgroundFrameRateLimitEnabled(bool)` | Enables/disables limiting while unfocused. Foreground remains unrestricted. |
| `backgroundFrameRateLimitEnabled()` | Returns the current runtime state. |
| `setBackgroundMaxFrameRate(double)` | Sets a positive finite maximum, including fractional FPS. |
| `backgroundMaxFrameRate()` | Returns the configured background rate. |
| `requestFrame()` | Thread-safe presentation wakeup; does not invalidate retained scene. |
| `requestSceneFrame()` | Main-thread scene invalidation and presentation wakeup during active run. |
| `pauseScene(clearColor)` / `resumeScene()` | Main-thread scene controls; draw retains color while UI continues. |
| `safeUpdateScene(fn, token)` | Queues main-thread work and requests a prompt frame. |
| `timeout()` | Returns the loop-owned timer scheduler. |
| `requestResizeEvent()` | Requests resize handling and a frame. |
| `isScenePaused()` | Queries the current pause state. |
| `runExclusiveOperation(message, step, completion, clearColor)` | Advances a single exclusive operation between frames. |
| `runBackgroundOperation(message, worker, completion, clearColor)` | Runs CPU work with a thread-safe loader and stopped-boundary completion. |
| `asyncLoad(fn, clearColor, completion)` | Runs loading work off-thread and completes safely on the main thread. |

## Scene and mesh updates

| Symbol | Header | Description |
|--------|--------|-------------|
| `Uv2RegenerationResult`, `Uv2SafeReload` | `Uv2SafeReload.hpp` | Queues CPU UV2 generation and a loaded Drawable GPU reload through `MainLoop::safeUpdateScene`; see [Uv2SafeReload](Uv2SafeReload.md). |

## Input

| Symbol | Header | Description |
|--------|--------|-------------|
| [`InputDelegate`](Application_and_input.md#inputdelegate) | `InputDelegate.hpp` | Virtual keyboard, mouse, wheel, and file-drop callbacks. |
| `InputManager` | `InputManager.hpp` | Delegate dispatcher and normalized cursor helper. |
| `KeyEvent` | `KeyEvent.hpp` | Engine key enum, SDL conversion, modifier test, and display names. |
| `Keyboard` | `Keyboard.hpp` | Keyboard state utilities. |
| `Mouse` | `Mouse.hpp` | Mouse state utilities. |

## Shortcuts

| Symbol | Header | Description |
|--------|--------|-------------|
| `Shortcuts::ShortcutData` | `Shortcuts.hpp` | Modifier/key combination plus action handler. |
| `Shortcuts` | `Shortcuts.hpp` | Receives key-down and key-up events from `MainLoop`. Uses event modifiers and normally dispatches on key release. During relative input a modified binding with a competing plain-key action fires once on key-down. |

Access the active registry through `MainLoop::shortcuts()`. Use
`cmdOrCtrlModifier` for Command on macOS and Ctrl elsewhere.
`ctrlModifier` denotes physical Ctrl. A
[WorkspaceCollection](../ui/WorkspaceCollection.md) can bind managed actions
to this router. It resolves the active workspace at dispatch, honors
`allowInTextInput` and leaves directly registered shortcut mappers independent.

## Command history

| Symbol | Header | Description |
|--------|--------|-------------|
| `Command`, `CommandInfo`, `CommandResult`, `CommandMemory` | `Command.hpp` | Operation, policy, status and retained-memory contract. |
| `CommandHistory`, `CommandReservation`, `CommandHistoryLimits` | `CommandHistory.hpp` | Admission, undo/redo, saved-state identity, limits and recovery fault state. |
| `CommandQueue` | `CommandQueue.hpp` | FIFO safe-boundary scheduling and interaction update transport. |
| `CommandTransaction` | `CommandTransaction.hpp` | Preview, adoption and cancellation contract. |
| `CompositeCommand` | `CompositeCommand.hpp` | One entry backed by compatible child commands. |

See the [command history API](CommandHistory.md) for ownership and threading.

## Persistence and platform services

| Symbol | Header | Description |
|--------|--------|-------------|
| [`Preferences`](Preferences.md) | `Preferences.hpp` | Typed JSON-backed settings context. |
| [`PreferencesStore`](Preferences.md) | `PreferencesStore.hpp` | Singleton registry for global and scoped preferences. |
| [`FileDialog`](Platform_services.md#filedialog) | `FileDialog.hpp` | Native single-file and multiple-file open, save, and folder dialogs. |
| [`FileHistory`](Platform_services.md#filehistory) | `FileHistory.hpp` | Per-type recent-file lists and filters. |
| [`MessageBox`](Platform_services.md#messagebox) | `MessageBox.hpp` | Native information, warning, error, and custom-button dialogs. |
| `GPUSelectionDialog` | `GPUSelectionDialog.hpp` | Standalone selection from caller-supplied gpu::PhysicalDeviceProperties. |
| `initSdlVideoDriver()` | `SDLUtils.hpp` | Selects the suitable Linux SDL video driver before `SDL_Init`; no-op elsewhere. |

## Offscreen application

| Symbol | Header | Description |
|--------|--------|-------------|
| [`OffscreenApplication`](OffscreenApplication.md) | `OffscreenApplication.hpp` | Draw Engine and fixed-image lifecycle without a window. |
| `DrawOffscreenApplicationConfig` | `DrawOffscreenApplicationDelegate.hpp` | Backend, output, exact-N default job, fixed time and headless import/override policy. |
| `DrawOffscreenApplicationDelegate` | `DrawOffscreenApplicationDelegate.hpp` | Native-free recording/completion/resolve lifecycle; custom continuation. |

## Standalone tools

| Tool | Documentation | Description |
|------|---------------|-------------|
| `lightmap_generator` | [Standalone lightmap CLI](../../apps/draw_lightmap_generator.md) | Headless model/prefab baking through draw and bake. |

## Header catalog

| Header | Primary contents |
|--------|------------------|
| `bg2e/app/Application.hpp` | `Application` |
| `bg2e/app/MainLoop.hpp` | `MainLoop`, `WindowConfig`, `SafeUpdateToken` |
| `bg2e/app/InputDelegate.hpp` | `InputDelegate` |
| `bg2e/app/InputManager.hpp` | `InputManager` |
| `bg2e/app/KeyEvent.hpp` | `KeyEvent` |
| `bg2e/app/Keyboard.hpp` | `Keyboard` |
| `bg2e/app/Mouse.hpp` | `Mouse` |
| `bg2e/app/Shortcuts.hpp` | `Shortcuts`, `ShortcutData` |
| `bg2e/app/Command.hpp` | Command contract, result, policy, context and memory tickets |
| `bg2e/app/CommandHistory.hpp` | History, limits, document state and reservation |
| `bg2e/app/CommandQueue.hpp` | FIFO executor and queued transaction API |
| `bg2e/app/CommandTransaction.hpp` | Continuous edit base class |
| `bg2e/app/CompositeCommand.hpp` | Grouped command implementation |
| `bg2e/app/Preferences.hpp` | `Preferences` |
| `bg2e/app/PreferencesStore.hpp` | `PreferencesStore` |
| `bg2e/app/FileDialog.hpp` | `FileDialog` |
| `bg2e/app/FileHistory.hpp` | `FileHistory` |
| `bg2e/app/MessageBox.hpp` | `MessageBox` |
| `bg2e/app/GPUSelectionDialog.hpp` | `GPUSelectionDialog` |
| `bg2e/app/OffscreenApplication.hpp` | Offscreen application types |
| `bg2e/app/Uv2SafeReload.hpp` | `Uv2SafeReload`, `Uv2RegenerationResult` |
| `bg2e/app/SDLUtils.hpp` | `initSdlVideoDriver()` |
| `bg2e/app/all.hpp` | Umbrella header |
