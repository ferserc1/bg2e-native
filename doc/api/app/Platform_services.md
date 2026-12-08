# Platform Services

**Headers:** `<bg2e/app/FileDialog.hpp>`, `<bg2e/app/FileHistory.hpp>`,
`<bg2e/app/MessageBox.hpp>`, `<bg2e/app/GPUSelectionDialog.hpp>`  
**Namespace:** `bg2e::app`

## FileDialog

`FileDialog` exposes native open, save, and folder-selection dialogs. Filters
map a visible label to an extension expression.

```cpp
FileDialog::FileFilters filters {
    { "glTF scene", "gltf,glb" }
};

auto input = FileDialog::getOpenFilePath(filters);
auto inputs = FileDialog::getOpenFilePaths(filters);
auto output = FileDialog::getSaveFilePath(filters);
auto folder = FileDialog::getPickFolderPath();
```

Empty paths mean that the user cancelled. Instance methods use filters supplied
through `setFilters()`. `imageFilters` contains the built-in image filter set.

`getOpenFilePaths(filters)` enables multiple selection and returns a vector of
paths, empty on cancellation. It requires at least one filter and uses the
same last-open-directory preference as single-file open. Native picker errors
throw an exception.

`FileDialog::pickFolder(initialDirectory)` opens the picker at the supplied path. An empty initial path uses the last folder stored in preferences.

## FileHistory

`FileHistory::get()` returns the singleton recent-file registry. Histories are
partitioned by registered type and contain at most 32 paths, most recent first.
Built-in types include `Image`, `Bg2Model`, and `Model3D`.

```cpp
auto& history = FileHistory::get();
history.registerType("Scenes", "glTF scene", { "gltf", "glb" });
history.add("Scenes", selectedPath);

for (const auto& path : history.entries("Scenes")) {
    // Build a recent-files action.
}
```

## MessageBox

`MessageBox` provides native information, warning, and error messages. Simple
overloads show the platform default confirmation button. Custom buttons carry
an application code, label, and optional Escape/Return default key.

```cpp
int result = MessageBox::showWarning(
    "Unsaved changes",
    "Close without saving?",
    {
        { 0, "Cancel", MessageBox::Esc },
        { 1, "Close", MessageBox::Return }
    }
);
```

## GPUSelectionDialog

`GPUSelectionDialog(appId).run(devices)` presents supplied backend-neutral GPU properties and
returns the selected physical-device properties, or an empty pointer when no
selection is made.


The dialog takes a vector of shared gpu::PhysicalDeviceProperties supplied by the
caller. It no longer enumerates devices by creating a hidden Vulkan instance/surface.
Zero devices throws, one returns directly, multiple present the selector; cancel
returns null. This standalone UI does not change an existing Engine's selected device.
