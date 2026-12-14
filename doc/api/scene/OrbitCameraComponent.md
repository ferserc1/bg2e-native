# Orbit camera input capture

Header `<bg2e/scene/OrbitCameraComponent.hpp>`. The controller normally
handles scene input through `mouseButtonDown`, `mouseMove`, `mouseButtonUp`,
`mouseWheel` and the keyboard callbacks.

The scene graph delivers the same events to other listeners during playback.
An orbit controller acts only when its node owns the effective camera or is
an ancestor of that camera. Switching away cancels pending gestures. With a
camera-less player the configured camera can still use orbit controls.

A tool that owns pointer capture can delay navigation until it decides
that a press is a drag. Forward the original press with
`mouseButtonDown(button, pressX, pressY)`, route subsequent motion with
`moveCapturedButton(button, x, y)`, and forward release with
`mouseButtonUp(button, x, y)`. The capture helper uses the press-time
button to select the controller's configured rotate, pan or zoom action.
This path matches single-button bindings. Ordinary `mouseMove` uses the
current button state and supports the normal configured gestures.

Call `cancelInput()` when ownership changes or capture is lost.
Composer uses the capture path in Volume to arbitrate camera navigation,
operand clicks and handle drags. See the [workspace architecture](../../architecture/workspaces.md).
