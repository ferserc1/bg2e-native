# bg2e::ui API Reference

Complete reference of the public API of the `bg2e::ui` namespace. Classes are
grouped by category; per-class guides with practical recipes are linked from
each section. See [index.md](index.md) for the architecture and
[quick_start.md](quick_start.md) for usage recipes.

All classes are declared inside `namespace bg2e { namespace ui { ... } }` and
exported with `BG2E_API`.

---

## Table of Contents

1. [Core infrastructure](#core-infrastructure)
   - [UserInterface](#userinterface)
   - [UserInterfaceDelegate](#userinterfacedelegate)
   - [DemoWindow](#demowindow)
   - [Loader](#loader)
2. [Windows and layout](#windows-and-layout)
   - [Window](#window)
   - [Modal dialogs and JSON editing](Modal_and_JSON_Editor.md)
   - [Library widgets](Library_Widgets.md)
   - [Workspace](#workspace) and [WorkspaceCollection](#workspacecollection)
   - [Menu / MenuItem](#menu--menuitem)
   - [Toolbar / ToolbarButton](#toolbar--toolbarbutton)
   - [StatusBar / StatusItem](#statusbar--statusitem)
3. [Primitive widgets](#primitive-widgets)
   - [Layout](#layout)
   - [Text](#text)
   - [Group](#group)
   - [LabelGenerator](#labelgenerator)
   - [Button](#button)
   - [Image, Icon and IconManager](#image-icon-and-iconmanager)
   - [Numeric](#numeric)
   - [Vector](#vector)
   - [Value](#value)
   - [SelectableList](#selectablelist)
   - [TextureWidgets](#texturewidgets)
   - [UvMapPreview](#uvmappreview)
4. [Scene editors](#scene-editors)
   - [SceneTree](#scenetree)
   - [NodeEditor](#nodeeditor)
   - [MaterialEditor](#materialeditor)
   - [DrawableEditor](#drawableeditor)
   - [SubmeshSelector](#submeshselector)
   - [LightEditor](#lighteditor)
   - [CameraSettings](#camerasettings)
   - [PolarTransformControllerEditor](#polartransformcontrollereditor)
5. [Reflection widgets](#reflection-widgets)
   - [ReflectionWidget](#reflectionwidget)
   - [ComponentInspector](#componentinspector)
6. [Settings windows](#settings-windows)
   - [UISettingsWindow](#uisettingswindow)
   - [RenderSettingsWindow](#rendersettingswindow)

---

## Core infrastructure

### `UserInterface`

**Header:** `<bg2e/ui/UserInterface.hpp>` · **Guide:** [UserInterface](UserInterface.md)

Owns the ImGui context and its SDL2 platform and Vulkan/Metal GPU adapters. One instance per
`app::MainLoop` (not copyable, not created by applications).

| Method | Description |
|--------|-------------|
| `void init(draw::Engine*)` | Creates the UI context/platform state and GPU backend adapter; loads `uiScale` from the `"ui"` preferences; calls `delegate->init()`. |
| `static bool textInputActive()` | Reads text-input capture from the current context. |
| `static void releaseInputFocus()` | Clears the active widget and window focus. |
| `static bool lastItemHovered()` | Tests the latest item, including disabled items. |
| `static bool wantsMouse()` | Reads the current UI mouse-capture flag. |
| `void processEvent(SDL_Event*)` | Forwards the event to `ImGui_ImplSDL2_ProcessEvent`. Called by `MainLoop` **after** the input manager. |
| `void newFrame(gpu::CommandBuffer&, gpu::SurfaceFrame&)` | Applies pending scale and skin changes, starts the ImGui frame, calls the frame override or `delegate->drawUI()`, then `ImGui::Render()`. |
| `void draw(gpu::CommandBuffer&, gpu::SurfaceFrame&)` | Records UI draw data through the GPU GUI renderer into the supplied surface frame. |
| `void cleanup()` | Persists `uiScale` to preferences. Releases the GPU adapter, previews and platform/context owners in order. |
| `void setFrameOverride(std::function<void()>)` | Replaces the delegate's `drawUI()` with `fn` (used by `MainLoop::asyncLoad`). |
| `void clearFrameOverride()` | Restores the delegate path. |
| `void setDelegate(std::shared_ptr<UserInterfaceDelegate>)` | Installs the application UI delegate. |
| `static float getScale()` | Current global UI scale factor (default `1.0`). |
| `static void setScale(float)` | Sets the scale; style + font are rescaled on the next `newFrame()`. |
| `void setSkin(const skins::Dark&)`, `void setSkin(const skins::Light&)` | Selects a built-in skin for this UI session. Applies on the next frame and can be called before initialization. |
| `IconManager& icons()` | Session-owned permanent icon cache, available during delegate initialization. |
| `std::shared_ptr<TexturePreview> texturePreview(const std::shared_ptr<draw::Texture>&)` | Retained image/sampler snapshot from this draw UI engine. |
| `static ToolbarConfiguration getToolbarConfiguration()` | Current session defaults, or IconsAndText/16 without a session. |
| `static void setToolbarConfiguration(const ToolbarConfiguration&)` | Validates live defaults and persists changes in ui preferences. |

Static state: `s_uiScale`, `s_uiFontLoaded`, `s_uiScaleChanged`. The base
style is captured once and re-scaled (never rebuilt), and the engine font
`DidactGothic-Regular.ttf` (16 px) is loaded from the asset path on first use.

### `skins::Dark` / `skins::Light`

**Header:** `<bg2e/ui/Skins.hpp>` · **Guide:** [UI skins](UserInterface.md#ui-skins)

Each class takes an optional window background opacity from `0.0f` to
`1.0f`, defaulting to `0.8f`. The constructors throw `std::invalid_argument`
for non-finite or out-of-range values. A session without a skin selection
uses the original style.

### `UserInterfaceDelegate`

**Header:** `<bg2e/ui/UserInterfaceDelegate.hpp>`

Application hook invoked by `UserInterface` each frame. Owned as
`shared_ptr` by both `app::Application` and `UserInterface`.

| Member | Description |
|--------|-------------|
| `virtual void init(draw::Engine*, UserInterface*)` | One-shot setup after `UserInterface::init()`. Default: empty. |
| `virtual void drawUI()` | Draw pass hook. **Default implementation draws `DemoWindow`** — override it. |
| `uint32_t uiWidth() const` / `uint32_t uiHeight() const` | Current viewport (SDL window) size. `friend app::MainLoop` keeps them updated. |

### `DemoWindow`

**Header:** `<bg2e/ui/DemoWindow.hpp>`

| Method | Description |
|--------|-------------|
| `static void draw()` | Calls `ImGui::ShowDemoWindow()`. Useful as a widget gallery during development. |

### `Loader`

**Header:** `<bg2e/ui/Loader.hpp>` · **Guide:** [Loader](Loader.md)

Thread-safe modal progress overlay (fixed-size centered window: message +
progress bar). All setters/getters lock a recursive mutex, so worker threads
may update it while the main thread draws it.

| Method | Description |
|--------|-------------|
| `void setMessage(const std::string&)` | Sets the displayed text (default `"Loading..."`). |
| `std::string getMessage() const` | Current message. |
| `void setProgress(float)` | Sets progress, clamped to `[0, 1]`. |
| `float getProgress() const` | Current progress. |
| `void draw()` | Draws the overlay. Main thread only, once per ImGui frame. |

MainLoop installs the loader as the frame override for exclusive steps and background workers. `asyncLoad` is the loading convenience wrapper. Normal completion clears the override and restores the pause acquired by the operation. At shutdown, outstanding workers join before graphics teardown. [MainLoop operation API](../app/MainLoop.md#asynchronous-loading)

---

## Windows and layout

### `Window`

**Header:** `<bg2e/ui/Window.hpp>` · **Guide:** [Window](Window.md)

Wrapper around `ImGui::Begin/End` with declarative options.

| Member | Description |
|--------|-------------|
| `Options options` | See [Window::Options](#windowoptions). |
| `void setTitle(const std::string&)` / `const std::string& title() const` | Window title (must be unique). Untitled windows become `"Window##N"`. |
| `virtual void draw(std::function<void()> drawFunction, std::function<void()> menuFunction = nullptr)` | **Mode 1**: draws the window now with the given body (+ per-call menu bar function). No-op when closed. |
| `virtual void setDrawFunction(std::function<void()>)` | **Mode 2**: stores the body for `draw()`. Ignores null; virtual so `Toolbar`/`StatusBar` can disable it. |
| `void setMenuFunction(std::function<void()>)` | Stores a menu-bar body for `draw()`. Ignores null. |
| `virtual void draw()` | **Mode 2** draw: `draw(_drawFunction)`. |
| `void open()` / `void close()` / `bool isOpen() const` | Visibility toggle; closed windows draw nothing. |
| `void setPosition(int x, int y)` / `int positionX() const` / `int positionY() const` | Position (`-1` = unset → ImGui default). |
| `void setSize(int w, int h)` / `int width() const` / `int height() const` | Size (`-1` = unset). |

#### `Window::Options`

| Field | Default | Maps to |
|-------|---------|---------|
| `noTitleBar` | `false` | `ImGuiWindowFlags_NoTitleBar` |
| `noScrollbar` | `false` | `NoScrollbar` |
| `noMenu` | `false` | unset → `ImGuiWindowFlags_MenuBar` is **enabled** |
| `noMove` | `false` | `NoMove` (+ position re-applied every frame) |
| `noResize` | `false` | `NoResize` (+ size re-applied every frame) |
| `noCollapse` | `false` | `NoCollapse` |
| `noNav` | `false` | `NoNav` |
| `noBackground` | `false` | `NoBackground` |
| `noBringToFront` | `false` | `NoBringToFrontOnFocus` |
| `noClose` | `false` | hides the close button (window stays openable only via `open()`/`close()`) |
| `minWidth/minHeight` | `0` | `SetNextWindowSizeConstraints` lower bound |
| `maxWidth/maxHeight` | `INT_MAX` | upper bound |

#### `Window::DockingSide`

`DockLeft`, `DockRight`, `DockBottom` — enum reserved for docking helpers (not
consumed by `Window` itself).

### `Workspace`

**Header:** `<bg2e/ui/Workspace.hpp>` · **Guide:** [Workspace](Workspace.md)

Fixed docked layout manager for `Window`s (not a `Window` itself).

| Member | Description |
|--------|-------------|
| `void setup(uint32_t width, uint32_t height, Window* toolBar, Window* leftPanel, Window* rightPanel, Window* bottomPanel, Window* statusBar = nullptr)` | Registers the windows (any may be `nullptr`) and positions them. |
| `void setToolBarHeight(uint32_t logicalHeight)` | Sets the logical toolbar height and relayouts the workspace. |
| `void resize(uint32_t width, uint32_t height)` | Re-runs the layout for a new viewport. Supply the current UI extent when it changes. |
| `void draw()` | Draws toolbar + visible panels + status bar; detects UI scale changes. |
| `bool isValid() const` | True once a non-zero viewport is set. |
| `bool toolBarVisible() / leftPanelVisible() / rightPanelVisible() / bottomPanelVisible() / statusBarVisible()` | Per-element visibility queries. |
| `void toggleXxx() / showXxx() / hideXxx() / setXxxVisible(bool)` | Visibility control (`Xxx` ∈ `ToolBar`, `LeftPanel`, `RightPanel`, `BottomPanel`, `StatusBar`); relayouts immediately. |
| `PanelSize& leftPanelSize() / rightPanelSize() / bottomPanelSize()` | Panel size constraints (by reference — mutate in place). |

#### `Workspace::PanelSize`

| Field | Meaning |
|-------|---------|
| `uint32_t min` | Minimum logical size (px). |
| `uint32_t max` | Maximum logical size (px). |
| `float relative` | Fraction of the viewport (`clamp(vp * relative, min, max)`). |

Defaults: left/right `{150, 500, 0.15}`, bottom `{100, 400, 0.20}`; toolbar
height 60 px, status bar height 50 px (both scaled). `setup()` snapshots the
UI scale; `draw()` relayouts when `UserInterface::getScale()` changes.

### `AboutWindow`

**Header:** `<bg2e/ui/AboutWindow.hpp>`

`AboutWindow` opens through `open()` and is rendered with `draw()` inside
an active UI frame. It starts closed. The logo, text and license button are
centered. The window uses 40 logical pixels of padding, with the same gap
after the logo and before the license.

| Member | Description |
|--------|-------------|
| `setLogo(path)` | Load an image through the active UI session's icon cache. An empty path omits the logo. |
| `setApplication(title, copyright)` | Set the application title and copyright text. |
| `setVersion(version)` | Display a custom version string. An empty string restores the Engine, SDK and Plugin API lines, including engine build type and Git commit. Composer uses these defaults. |
| `setLicense(license)` | Set the `AboutWindow::License` fields `title`, `description`, `url`, and `showLink`. The defaults display the GNU General Public License v3 notice and a button linking to the official text. Set `showLink` to `false` to hide the button. |

bg2 engine is licensed under the GNU GPLv3. Changing or removing the
displayed license information for bg2 engine may violate its license terms.
Contact the author, Fernando Serrano Carpena, to request permission or discuss
separate licensing terms. [Official GNU GPLv3 text](https://www.gnu.org/licenses/gpl-3.0.en.html)

### `WorkspaceCollection`

**Headers:** `<bg2e/ui/Workspace.hpp>`, `<bg2e/ui/WorkspaceMask.hpp>` ·
**Guide:** [WorkspaceCollection](WorkspaceCollection.md)

| Member | Description |
|--------|-------------|
| `registerWorkspace(slot, workspace)`, `activate(slot)` | Register a borrowed layout under one bit and explicitly select a registered layout. |
| `activeSlot()`, `activeWorkspace()` | Read the current bit and layout pointer. |
| `registerActions(actions, separator)` | Register a validated batch of immutable shared or scoped actions. |
| `configureToolbar(slot, toolbar, layout[, preferencesPath])` | Project a slot's action catalog, menu and saved or default layout onto a fresh toolbar. |
| `bindShortcuts(shortcuts)` | Install active-slot [shortcut dispatch](WorkspaceCollection.md#projection-and-shortcut-binding) for the current catalog. |

### `Menu` / `MenuItem`

**Header:** `<bg2e/ui/Menu.hpp>` · **Guide:** [Menu](Menu.md)

#### `MenuItem`

Data-driven menu entry (action, checkable action, separator or submenu).

| Member | Description |
|--------|-------------|
| `MenuItem()` / `MenuItem(const std::string& label)` | Separator (label kept for submenus). |
| `MenuItem(label, ShortcutData)` | Action; `ShortcutData` (from `app::Shortcuts`) carries modifiers, key and `handler`. |
| `MenuItem(label, ShortcutData, std::function<bool()> isChecked)` | Checkable action polled every frame. |
| `std::string label` | Displayed text. |
| `std::filesystem::path iconPath` | Optional icon; tree aligns sibling gutters automatically. |
| `void addMenuItem(const MenuItem&)` | Turns the item into a **submenu** and appends the child. |
| `void draw() const` | Renders the item (recursive for submenus). |
| `void initShortcuts() const` | Registers keyboard shortcuts with `MainLoop::current()->shortcuts()` (recursive; called once by `Menu::draw`). |

`MenuItemType` (`Action`, `CheckableAction`, `Separator`, `Submenu`) is a
plain (unscoped) enum; the type is inferred from the used constructor /
`addMenuItem`.

#### `Menu`

| Static | Description |
|--------|-------------|
| `bool beginMenuBar()` / `void endMenuBar()` | Window menu-bar scope. |
| `bool beginMenu(label, enabled = true)` / `void endMenu()` | Submenu scope (true when open). |
| `bool menuItem(label, shortcut = "", selected = false, enabled = true)` | One item; returns true on activation. `shortcut` is *display-only* text here. |
| `bool beginIconMenu(id, label, path, enabled = true, reserveIconSpace = true)` | Explicit stable ID plus optional icon; pair success with endMenu. |
| `bool iconMenuItem(id, label, path, shortcut = "", selected = false, enabled = true, reserveIconSpace = true)` | Native menu row with path icon, preserving check/shortcut columns. |
| `void separator()` | Horizontal separator. |

| Instance | Description |
|----------|-------------|
| `void addMenuItem(const MenuItem&)` | Appends to the tree. |
| `void draw()` | Draws all items (call inside a menu-bar scope); installs shortcuts on first call. |

### `Toolbar` / `ToolbarButton`

**Header:** `<bg2e/ui/Toolbar.hpp>` · **Guide:** [Toolbar & StatusBar](Toolbar_and_StatusBar.md)

#### `ActionDefinition`

| Field | Purpose |
|-------|---------|
| `id` | Stable string used by the toolbar layout and its preferences. |
| `menuLabel`, `toolLabel` | Labels for the menu and toolbar. Either fills in for the other when omitted. Registration requires at least one. |
| `dynamicLabel` | Optional live override for the menu label. |
| `iconPath`, `tooltip` | Optional icon source and hover text for the toolbar and its customization lists. |
| `execute`, `enabled`, `checked` | Execution callback, optional availability and optional checked state. |
| `shortcut` | Optional key and modifier metadata. Action activation uses `execute`. |
| `workspaceMask` | Eligible workspace bits when registered through a collection. Defaults to `WorkspaceAll`. |
| `path` | Menu parents separated by a vertical bar. An empty path keeps the action in the toolbar catalog alone. |

#### `ToolbarButton`

| Field | Description |
|-------|-------------|
| `int32_t id` | Unique within this toolbar; negative on addButton generates an ID, explicit duplicates throw. |
| `std::string label` | Button caption, or plain text when `action == nullptr`. |
| `std::function<void()> action` | Click handler. |
| `bool disabled` | Greyed + non-interactive when actionable. |
| `std::filesystem::path iconPath` | Optional cached icon, loaded when icon presentation uses it. |
| `std::string tooltip` | Explicit hover text; icon-only mode otherwise uses visible label. |

#### `Toolbar : public Window`

| Member | Description |
|--------|-------------|
| `int32_t addButton(ToolbarButton&, Alignment = AlignLeft)` | Adds (copying; may rewrite `button.id`) and returns the final id. |
| `int32_t addButton(ToolbarButton&&, Alignment = AlignLeft)` | Move overload. |
| `void draw() override` | Draws left-aligned buttons, then right-aligned buttons/text. |
| `void updateButtonLabel(int32_t id, const std::string& / std::string&&)` | Live caption change. |
| `void updateButtonIconPath(id, const std::filesystem::path&)` / `void updateButtonTooltip(id, const std::string&)` | Live source/tooltip changes. |
| `ToolbarConfiguration configuration() const` / `void setConfiguration(const ToolbarConfiguration&)` | Effective defaults or a complete local override. |
| `void setPresentation(ToolbarPresentation)` / `void setIconSize(float)` | Convenience whole-configuration overrides. |
| `bool inheritsSessionDefaults() const` / `void useSessionDefaults()` | Inspect/reset inheritance from current session defaults. |
| `void enableButton(int32_t id)` / `void disableButton(int32_t id)` | Live enable state. |
| `ToolbarButton* findButton(int32_t id)` / const overload | Lookup on either side; nullptr if absent. Do not mutate IDs. |
| `void registerAction(ActionDefinition, bool addSeparator = false)` / shared pointer overload | Registers an action in the catalog and adds it to the menu when it has a path. |
| `void registerActions(std::span<const ActionDefinition>, bool addSeparator = false)` / initializer list overload | Registers a batch in order. The optional separator follows the final action in its menu. |
| `void registerActions(..., Toolbar::MenuSeparator::AfterSubmenu)` | Places the separator after the final action's submenu in its parent menu. |
| `void setDefaultLayout(ToolbarLayout)` | Sets the initial and restored order of visible action IDs on each side. |
| `void enableCustomization()` / `void enableCustomization(std::filesystem::path)` | Enables the Toolbar Settings context menu. Supplying a file persists the toolbar's appearance and layout. |
| `enum Alignment` | `AlignLeft` / `AlignRight`. |

The toolbar owns its body and builds its menu automatically from registered
actions.

### `StatusBar` / `StatusItem`

**Header:** `<bg2e/ui/StatusBar.hpp>` · **Guide:** [Toolbar & StatusBar](Toolbar_and_StatusBar.md)

#### `StatusItem`

| Member | Description |
|--------|-------------|
| `void setText(const std::string&)` / `void setText(std::string&&)` | Update the displayed text (call anytime; next frame reflects it). |
| `const std::string& getText() const` | Current text. |

#### `StatusBar : public Window`

| Member | Description |
|--------|-------------|
| `void addItem(std::shared_ptr<StatusItem>, Alignment = AlignLeft)` | Appends an item to the left or right group. |
| `void draw() override` | Draws vertically-centered left text, then right-aligned text. |
| `enum Alignment` | `AlignLeft` / `AlignRight`. |

`setDrawFunction()` is a no-op, same as `Toolbar`.

---

## Primitive widgets

### `Layout`

**Header:** `<bg2e/ui/Layout.hpp>` · **Guide:** [Layout](Layout.md)

Static-only placement, child regions and size metrics.

| Method | Description |
|--------|-------------|
| `static void sameLine(int32_t xPos = 0)` | In-line placement. `xPos > 0`: absolute offset from left; `xPos < 0`: offset **from the right window edge**; `0`: natural next-item position. |
| `static void spacing(int32_t spacing = 20)` | Vertical gap (dummy item). |
| `static void padding(uint32_t width, uint32_t height)` | Empty rectangle placeholder. |
| `static float getContentRegionAvailWidth() / getContentRegionAvailHeight()` | Remaining space in the current window/child. |
| `static void beginChild(const std::string& id, float width = 0, float height = 0, bool border = true)` / `static void endChild()` | Child region (0 = fill; independent scroll). |
| `static uint32_t calcTextWidth / calcTextHeight(const std::string&)` | Text measurement. |
| `static uint32_t calcButtonWidth / calcButtonHeight(const std::string&)` | Button frame measurement (text + frame padding). |
| `static uint32_t getItemHorizontalSpacing() / getItemVerticalSpacing()` | Style `ItemSpacing`. |

### `Text`

**Header:** `<bg2e/ui/Text.hpp>` · **Guide:** [Text](Text.md)

Static-only non-interactive display widgets.

| Method | Description |
|--------|-------------|
| `static void text(const std::string&, bool sameLine = false)` | Non-editable label. |
| `static void separator(const std::string& title = "", bool sameLine = false)` | Section separator with optional inline title. |
| `static void listItem(const std::string&, bool sameLine = false)` | Bulleted line. |
| `static void tooltip(const std::string& text)` | Hover tooltip for the last item (no-op on empty text). |

### `Group`

**Header:** `<bg2e/ui/Group.hpp>` · **Guide:** [Group](Group.md)

Static-only scoped helpers (begin/end or push/pop pairs).

| Method | Description |
|--------|-------------|
| `static bool beginTree(const std::string& label)` | Collapsible tree node (default open); pair with `endTree()` when it returns true. |
| `static void endTree()` | Closes a tree. |
| `static bool collapsingHeader(const std::string& title, bool visible = true, bool allowOverlap = false)` | One-line header; `visible == true` starts it open. `allowOverlap` lets widgets drawn over the header row receive clicks. No pairing needed. |
| `static void beginDisabled(bool disabled = true)` / `static void endDisabled()` | Disable a group of controls. |
| `static void pushId(int id)` / `static void popId()` | ImGui ID stack (repeated labels). |

### `LabelGenerator`

**Header:** `<bg2e/ui/LabelGenerator.hpp>` · **Guide:** [LabelGenerator](LabelGenerator.md)

| Member | Description |
| --- | --- |
| `explicit LabelGenerator(const std::string& prefix)` | Use a stable prefix for each panel or group. |
| `std::string operator()(const std::string& text = {})` | Append `##prefix-ctrl_N`. The first call uses 1. |
| `std::string operator()(const std::string& text, const std::string& key) const` | Append `###prefix-key_key`. The caption can change without changing identity. |
| `void reset()` | Restart the automatic counter and retain the prefix. |

### `Button`

**Header:** `<bg2e/ui/Button.hpp>` · **Guide:** [Button](Button.md)

Static-only button family.

| Method | Description |
|--------|-------------|
| `static bool button(const std::string& title, bool sameLine = false, bool disabled = false)` | Returns true on click. |
| `static bool checkBox(const std::string& title, bool* value = nullptr, bool sameLine = false, bool disabled = false)` | Returns true on change; writes through `value`. |
| `static bool radioButton(const std::string& label, int* value = nullptr, int id = 0, bool sameLine = false, bool disabled = false)` | Writes `id` into `*value` when clicked. |

### `Image`, `Icon` and `IconManager`

**Headers:** `<bg2e/ui/Image.hpp>`, `<bg2e/ui/Icon.hpp>`, `<bg2e/ui/IconManager.hpp>`,
`<bg2e/ui/IconDrawOptions.hpp>` · **Guides:** [UI icons](Icons.md), [Image](Image.md)

| Operation | Contract |
| --- | --- |
| `Image::icon(pathOrSharedIcon, size = 20.0f, options = {})` | Noninteractive icon fitted to a logical square, interface scale applied once. |
| `Button::iconButton(id, pathOrSharedIcon, size = 20.0f, options = {})` | One navigable icon button; ID is independent of the image path. |
| `Button::iconTextButton(id, label, pathOrSharedIcon, size = 20.0f, options = {})` | One button with icon plus literal visible label. |
| `ui.icons().load(const std::filesystem::path&)` | Shared opaque Icon, synchronous loading and strong session cache; empty path returns nullptr. |
| `Icon::valid()` / `isFallback()` / `source()` | Drawable live resource / failed source / normalized source identity. |

pathOrSharedIcon means overloads for `const std::filesystem::path&` and
`const std::shared_ptr<Icon>&`. IconDrawOptions contains white tint, optional
tooltip, sameLine and disabled flags. Nonempty asset failures are cached and
show a question mark. Stale image/button resources do not draw; GPU/session
errors remain distinct from missing assets. Resource dimensions/tint are not
cache keys. TexturePreview keeps its separate transient snapshot policy and
existing integer-size drawing contract.

### `Numeric`

**Header:** `<bg2e/ui/Numeric.hpp>` · **Guide:** [Numeric](Numeric.md)

Static-only scalar value editors. All return `true` on the frame the value
changes and modify the passed value in place. All accept a trailing
`sameLine`.

| Method | Notes |
|--------|-------|
| `bool number(label, int*/float*/double* value, ...)` | Stepped numeric input. |
| `bool slider(label, int* value, min = 0, max = 100, ...)`, `bool slider(label, float* value, min = 0, max = 1, ...)` | Range slider. |
| `bool sliderInt / sliderFloat / sliderDouble(label, value, min, max, ...)` | Typed aliases; `sliderDouble` slides as float. |
| `bool drag(label, float* value, speed = 0.1f, min = 0, max = 0, ...)`, `bool drag(label, int* value, speed = 1.0f, min = 0, max = 0, ...)` | Drag-to-adjust; `min == max == 0` ⇒ unclamped. |

### `Vector`

**Header:** `<bg2e/ui/Vector.hpp>` · **Guide:** [Vector](Vector.md)

Static-only vector and matrix editors. All return `true` on the frame the
value changes and modify the passed value in place.

| Method | Notes |
|--------|-------|
| `bool vec2/vec3/vec4(label, int*/float* value, ...)` | Raw-array components. |
| `bool vec2/vec3/vec4(label, glm::vec2&/vec3&/vec4& value, ...)` | GLM overloads (copy in / copy out on change). |
| `bool sliderVec2/sliderVec3/sliderVec4(label, float* or glm::vecN& value, min, max, ...)` | Per-component float sliders; Ctrl-click enables keyboard entry. |
| `bool dragVec2/dragVec3/dragVec4(label, float* or glm::vecN& value, speed, min, max, ...)` | Per-component float drag editors; `min == max == 0` means unclamped. |
| `bool mat4(const std::string& label, glm::mat4& value, ...)` | Position / Rotation(deg) / Scale editor; internal **per-label** euler cache (see [Vector](Vector.md)). |

### `Value`

**Header:** `<bg2e/ui/Value.hpp>` · **Guide:** [Value](Value.md)

Static-only non-numeric value editors. All return `true` on the frame the
value changes and modify the passed value in place. All accept a trailing
`sameLine`.

| Method | Notes |
|--------|-------|
| `bool text(const std::string& label, std::string& value, int maxLength = 200, ...)` | Editable text field. |
| `bool textWithHint(label, hint, std::string& value, maxLength = 200, ...)` | Placeholder when empty. |
| `bool colorPicker(label, base::Color& color, ...)` | RGBA color edit (`ColorEdit4`). |
| `bool comboBox(label, const std::vector<std::string>& items, uint32_t& selected, ..., bool fitPreview = false)` | Dropdown; entries displayed as `"idx: label"`; `selected` clamped into range. |
| `bool comboBox(label, ItemListCallback, uint32_t& selected, ...)` | Callback form: `void(std::vector<std::string>&)` refills the items each frame (dynamic lists). |

### `SelectableList`

**Header:** `<bg2e/ui/SelectableList.hpp>`

Static-only table of selectable rows.

| Method | Description |
|--------|-------------|
| `static bool beginList(int columns = 1)` | Opens the bordered table. Submit items and call `endList()` only if true; clipped/skipped tables may return false. |
| `static bool item(const std::string& title, bool& selected)` | New row + first column; returns true on click and toggles `selected` through ImGui. |
| `static bool itemButton(const std::string& title)` | Next column: a button; returns true on click. |
| `static void endList()` | Closes the table. |

### `TextureWidgets`

Use [DrawTextureWidgets](DrawTextureWidgets.md) and [TexturePreview](TexturePreview.md).
The widget returns path/clear intent for a stopped update; preview owners belong
to the UI session. The former native texture widget has been retired.

### `UvMapPreview`

Retired; see [current shared API contracts](../../architecture/draw_shared_api_retirement.md).

## Scene editors

All scene editors share the same shape: `setXxxComponent(...)` /
`getXxxComponent()` (weak pointer), `bool draw()` (true on change),
`void cleanup()`, and `void onChanged(std::function<void()>)`.

### `SceneTree`

**Header:** `<bg2e/ui/SceneTree.hpp>` · **Guide:** [Scene editors](SceneEditors.md)

| Method | Description |
|--------|-------------|
| `void setRootNode(scene::Node* root)` / `scene::Node* rootNode() const` | Hierarchy to display. |
| `void setSelectionManager(manipulation::SelectionManager*)` / getter | Selection and highlighting. A null manager disables both. |
| `void setReadOnly(bool)` | Prevents hierarchy drag and drop while preserving selection and expansion. Defaults to false. |
| `void draw()` / `void draw(scene::Node* reveal)` | Draws the tree and optionally reveals a node. Shift-click toggles selection when multiple selection is enabled. |

### `NodeEditor`

**Header:** `<bg2e/ui/NodeEditor.hpp>` · **Guide:** [Scene editors](SceneEditors.md)

| Method | Description |
|--------|-------------|
| `void setNode(scene::Node*)` / `void setNodes(const std::vector<scene::Node*>&)` | Single or multi selection; > 1 node draws a placeholder. |
| `scene::Node* node() const` | Current node. |
| `void draw()` | Name, enabled flag, component list, and per-component editors. |
| `void onChanged(ChangedCallback)` | Invoked when any section edits the node. |
| `void onResourceChanged(ComponentInspector::ResourceChangedCallback)` | Validates/loads a selected component resource; `false` restores its old path. |

Owns a `ComponentInspector`; component sections are generated from reflection.

### `MaterialEditor`

Use [DrawMaterialEditor](Material_Editors.md#drawmaterialeditor) for live draw
materials with queued weak-target/generation-safe patches. The former class is
retired. Keep loaded material aliases distinct from CPU material definitions.

### `DrawableEditor`

**Header:** `<bg2e/ui/DrawableEditor.hpp>` · **Guide:** [Material & Drawable editors](Material_Editors.md)

| Method | Description |
|--------|-------------|
| `void init(const std::shared_ptr<manipulation::SelectionManager>&)` | Binds the internal `SubmeshSelector`. |
| `int32_t selectedItem() const` / `std::vector<uint32_t> selectedItems() const` | Submesh selection (delegates to the selector). |
| `SubmeshSelector& submeshSelector()` | Direct access. |
| `bool draw()` | Collapsing header + submesh list + name/group/visibility fields. |
| `void cleanup()` / `void onChanged(cb)` | Standard. |

### `SubmeshSelector`

**Header:** `<bg2e/ui/SubmeshSelector.hpp>` · **Guide:** [Material & Drawable editors](Material_Editors.md)

Edits the submeshes of the **first** selected item owning a drawable.

| Method | Description |
|--------|-------------|
| `void init(std::shared_ptr<manipulation::SelectionManager>)` | Installs the `onSelect` hook that snapshots the current drawable selection. |
| `std::shared_ptr<scene::Drawable> editDrawable()` | The drawable being edited (`nullptr` if none). |
| `int32_t selectedItem() const` | First selected submesh index or `-1`. |
| `std::vector<uint32_t> selectedItems() const` | All selected submesh indices of the edit drawable. |
| `void addSelectedItem(uint32_t index) const` | Programmatic addition to the selection. |
| `bool draw()` | Submesh list (toggles selection) + "Clear Selection" button. |
| `void cleanup()` | Standard. |

### `LightEditor`

**Header:** `<bg2e/ui/LightEditor.hpp>` · **Guide:** [Scene editors](SceneEditors.md)

| Method | Description |
|--------|-------------|
| `void setLightComponent(scene::LightComponent*)` / `(const std::shared_ptr<...>&)` | Component to edit (weakly stored). |
| `std::weak_ptr<scene::LightComponent> getLightComponent() const` | Current component. |
| `void setIntensityRange(float min, float max)` | Slider range (default 0–30). |
| `bool draw()` | Type combo, color, intensity, shadows (+ source size / samples), spot cone when `TypeSpot`. |
| `void cleanup()` / `void onChanged(cb)` | Standard. |

### `CameraSettings`

**Header:** `<bg2e/ui/CameraSettings.hpp>` · **Guide:** [Scene editors](SceneEditors.md)

| Method | Description |
|--------|-------------|
| `void setCameraComponent(scene::CameraComponent*)` / `(const std::shared_ptr<...>&)` | Component to edit; syncs focal length / frame size from its `OpticalProjection` (or defaults 35 mm). |
| `std::weak_ptr<scene::CameraComponent> getCameraComponent() const` | Current component. |
| `bool draw()` | If the camera has no `OpticalProjection`: "Configure Projection" button. Otherwise focal-length slider (18–200 mm) + sensor-size combo. |
| `static const std::vector<std::string>& sensorNames()` | `APS-C (22mm)`, `Full Frame (35mm)`, `Medium Format (50mm)`, `Large Format (75mm)`. |
| `static float sensorSize(uint32_t index)` | Frame size in mm per preset. |
| `static uint32_t getSensorIndex(float frameSize)` | Nearest preset for an arbitrary frame size. |
| `void cleanup()` / `void onChanged(cb)` | Standard. |

### `PolarTransformControllerEditor`

**Header:** `<bg2e/ui/PolarTransformControllerEditor.hpp>` · **Guide:** [Scene editors](SceneEditors.md)

| Method | Description |
|--------|-------------|
| `void setComponent(scene::PolarTransformControllerComponent*)` / shared_ptr overload | Component to edit. |
| `bool draw()` | Position (azimuth 0–360, elevation −90–90, distance 0–50), Orientation (euler X/Y/Z −360–360), Target vec3. |
| `void cleanup()` / `void onChanged(cb)` | Standard. |

---

## Reflection widgets

### `ReflectionWidget`

**Header:** `<bg2e/ui/ReflectionWidget.hpp>` · **Guide:** [Reflection widgets](Reflection_Widgets.md)

Static-only generic form generated from `bg2e::reflection` metadata.

| Method | Description |
|--------|-------------|
| `static bool drawProperties(void* instance, const reflection::TypeInfo& info, uint32_t depth = 0)` | Draws all properties grouped by category; supports enums, resources, nested objects, and polymorphic objects. |
| `static void drawActions(void* instance, const reflection::TypeInfo& info)` | One button per reflected action. |

Widget selection per property type/editor: `Bool`→checkbox, numeric→input /
slider / drag (honoring `min`/`max`/`step`), `Angle` editor→slider (with
range) or drag, `String`→text, `VecN`/`Mat4`→matching `Vector`
editors, `Color`→`Value::colorPicker`, read-only→disabled group + tooltip.
Enums use registered combo options; Resources use `ResourcePicker`; Path remains
a visible label. Object and polymorphic object properties recurse safely.

### `ComponentInspector`

**Header:** `<bg2e/ui/ComponentInspector.hpp>` · **Guide:** [Reflection widgets](Reflection_Widgets.md)

| Method | Description |
|--------|-------------|
| `void setNode(scene::Node*)` / `scene::Node* node() const` | Node to inspect (`nullptr` ⇒ "No selection"). |
| `void setReadOnly(bool)` | Shows reflected values and issues without mutation controls or custom editors. Defaults to false. |
| `void draw()` | Searchable **Add Component** dialog and collapsible sections with issues, properties, actions and **Remove**. |
| `void onAddRequested(std::function<void(const std::string&)>)` | Receives the selected type name for application-managed attachment. Keep compatibility checks out of this callback. |
| `void onChanged(std::function<void()>)` | Fired on property change or component removal. |
| `void onResourceChanged(ResourceChangedCallback)` | Called for a changed top-level Resource; accepts (`true`) or rolls back (`false`) before `onChanged`. |

The editor allows incompatible components to be added. Each component
[reports its own conflicts](../scene/ComponentIssues.md) during inspection.
Its section shows the warning and a suggested solution.

### `ResourcePicker`

**Header:** `<bg2e/ui/ResourcePicker.hpp>` · **Guide:** [Resource picker](ResourcePicker.md)

`static bool draw(label, path, metadata, readOnly)` displays the filename and provides a
native file chooser using reflected resource filters and relative-path policy.

---

## Settings windows

### `UISettingsWindow`

**Header:** `<bg2e/ui/UISettingsWindow.hpp>` · **Guide:** [Settings windows](Settings_Windows.md)

`Window` subclass, initially closed. `init(bool showBackgroundFrameRateSettings = false,
bool sceneFrameRateSettings = false)` configures interface scale, toolbar mode/size,
optional application/scene FPS controls and gizmo controls. Initial size is
400x450, or 400x550 when either optional performance section is enabled. Scene
FPS controls take priority when both flags are true.

Use `setToolbarSettingsVisible(false)` to hide the session toolbar controls in
applications with a dedicated Toolbar Settings window.

Call `enableSkinSelection(UserInterface&, app::Preferences&)` to show the
Dark/Light selector and apply the stored preference. Missing and invalid
values select Dark. Changes save immediately under `skin` and take effect
on the next frame. **Load defaults** restores Dark when the selector is enabled.

Call `enableSelectionOutlineSettings(app::Preferences&, onChanged)` to
load and show the optional thickness and RGBA controls. The callback receives
the initial values and subsequent edits or resets. The window persists both
values in the supplied preferences. [Selection Outline preferences](Settings_Windows.md#selection-outline-preferences)

Toolbar controls edit active-session defaults: Text / Icons with tooltips /
Icons and text, plus a logical size slider from 12 to 32. Preferences use the
ui keys toolbarPresentation (0/1/2) and toolbarIconSize (default 16); invalid
stored values fall back independently. Changes save immediately and inheriting
toolbars observe them on their next draw. Local whole-configuration overrides
remain effective. See [toolbar preferences](Settings_Windows.md#toolbar-preferences).

### `RenderSettingsWindow`

The former class is retired. Use `<bg2e/ui/GraphicsSettingsWindow.hpp>` with
RenderSettingsPreferences. It reads live catalog descriptors and queues validated
changes at the pre-acquisition boundary. See [settings](../draw/Settings.md).

## Draw bake previews

[BakeLightmapPreview](../bake/BakeLightmapPreview.md) registers retained completed
bake/UV diagnostic images through the draw UI session. Use
[bake::UvMapPreviewRenderer](../bake/UvMapPreviewRenderer.md) for CPU UV1/UV2
inspection and rebind images after geometry/resolution/session changes. Production
The old UvMapPreview widget is removed. Clear draw preview
handles before UI/Engine teardown; no ImGui/native type enters application code.

## Draw model editor controls

[GraphicsSettingsWindow](GraphicsSettingsWindow.md) exposes graphics controls and
persistence through the live queued settings facade. Profiling belongs to the
separate Performance window. [ReflectionWidget](Reflection_Widgets.md) can render only a
TransformComponent or LightComponent without inspecting the complete node. Its
unbounded numeric/vector fields support dragging and direct keyboard entry.
The [model editor tutorial](../../tutorials/draw/model_edit.md) combines these with
Workspace, DrawMaterialEditor and BakeLightmapPreview in the delivered application.
