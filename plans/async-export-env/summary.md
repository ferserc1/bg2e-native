# Asynchronous environment export in Composer

## Implementation outcome

This document records the original proposal. The implemented path keeps GPU submissions on the main thread and polls their completion between frames. CPU workers handle encoding and file publication. The loader retains its last presented frame while a GPU submission is pending. The [architecture and current behavior](../../doc/architecture/composer_blocking_operations.md) describe the two consumers and the remaining synchronous sections. The verification scenarios below are acceptance criteria, not recorded test results.

## Objective

While an environment export is running, block editor interactions and keep the application loop responsive. The user should see which stage is running, including progress across the six cubemap faces. Window events, repainting, progress updates and orderly shutdown must continue throughout rendering, GPU readback and file writing.

Provide a reusable way to run background operations that require exclusive access to the editor. Opening a scene and exporting an environment are the first two consumers. Keep GPU scheduling specific to jobs that need it.

## Starting point

- `AppDelegate::componentAction` already receives the reflected `exportAssets` intent. It resolves the folder and submits a reversible directory edit when needed.
- `AppDelegate::exportEnvironmentCapture` currently queues a renderer update that snapshots the document and runs the entire export synchronously. The snapshot can retain live drawable cache handles. Copying the graph alone does not establish worker ownership of GPU resources.
- `MainLoop::asyncLoad` already pauses scene rendering, displays a loader, starts a managed worker, catches exceptions and posts completion at a safe main-thread boundary. Its worker contract excludes concurrent use of the UI's GPU queue and resources. Scene opening currently parses files on the worker and realizes resources incrementally on the main thread.
- Both graphics backends implement `Device::immediateSubmit` using the graphics queue and a completion wait. Pausing the scene still leaves the UI submitting frames.

## Implementation sequence

### 1. Generalize the existing blocking operation lifecycle

Extract an application-level entry point from `MainLoop::asyncLoad`. A caller supplies an initial message, a worker function and a main-thread completion handler. The worker receives a thread-safe progress reporter for stage text and optional completed/total units. Publishing progress should request or coalesce a UI frame even in on-demand rendering mode. The UI adapter owns drawing the loader.

Accept one blocking operation at a time. Set the busy state before dispatch, display its first frame promptly, and gate menus, shortcuts, viewport input and incompatible pending operations. Preserve the prior scene pause/render policy and restore it on success, exceptions and launch failure. Preserve safe completion delivery, plugin leases and worker joining on shutdown. Keep the existing scene-load entry point as a compatibility wrapper and preserve its handoff to incremental GPU resource loading.

### 2. Establish the GPU execution contract with a small backend prototype

Exercise a capture worker while the main thread repeatedly presents the loader. Prefer the same device so captures can include resident resources and unsaved edits. Give the worker its own renderer, recording state, transient targets, bindings, staging buffers and completion tracking. Audit the entire call chain including renderer initialization, drawable preparation, RT acceleration structures, texture conversion, readback and cleanup. Record every shared mutable cache, image layout transition and device-wide wait.

- **Vulkan.** Check available queues and queue families. Use worker-owned command pools and explicit completion dependencies between the last producer and the first capture read. A second graphics queue in the same family is an option when available. For a single native queue, evaluate serialized submission with independent recording and bounded batches. Release submission locks before fence waits and include presentation in the synchronization audit.
- **Metal.** Keep the window, drawable acquisition and presentation on the main thread. Evaluate a capture command queue on the same device, worker-local autorelease scopes and explicit ordering for shared inputs. Keep command buffers, encoders and transient resources alive through completion.
- **Decision gate.** Exercise all six faces with RT GI and reflections enabled. Demonstrate continuing loader presentation, valid resource lifetimes and clean shutdown on both backends. If a global drain or a shared mutable resource prevents progress, isolate that dependency before exposing the worker path. A separate offscreen device is a fallback requiring independent resource realization and, on Vulkan, review of device-specific extension dispatch. Select the execution model based on these results.

### 3. Prepare a self-contained export job

At a safe editor boundary, freeze the world-space origin, output settings, component-owned lighting settings, selected environment and evaluated scene. Extract the common scene snapshot preparation currently in `EditorBaking.cpp`. Retain immutable drawable resources until GPU completion. Realize mutable materials, descriptors and tracing state in the capture context as required by step 2. Include unsaved edits, drawable instances and text. Keep expensive preparation off the event loop where ownership permits. Split unavoidable main-thread preparation across bounded updates.

Give the engine export routine an optional progress callback with no dependency on Composer or UI widgets. Keep `EnvironmentCaptureComponent::exportAssets()` usable synchronously. Both entry points should use the same capture, conversion and file publication logic.

### 4. Connect Composer through the existing reflection action

Keep action registration and invocation parameterless. The Composer adapter settles edits, resolves the existing or newly selected directory, and starts the blocking operation after the directory command has committed. Cancelling the folder picker leaves the editor idle. Give the operation a document generation and revalidate the target at snapshot time.

Move export coordination into a focused Composer source file. Map engine progress to preparing, rendering face 1–6, converting the selected output and writing files. Preserve staged publication and rollback for six-file exports. Return errors and the final destination to the main-thread completion handler. Keep export file writes outside undo history.

### 5. Verify behavior and failure recovery

- Exercise scene opening as a regression case for the shared lifecycle. Verify the transition from parsing to resource loading, error presentation and prior pause state.
- Export both asset layouts in HDR and SDR with a valid directory, an unset directory and a deleted directory. Verify folder cancellation and undo of a changed directory.
- Compare asynchronous and synchronous captures of the same frozen scene, including orientation, unsaved appearance changes, RT settings and all six face names. Account for stochastic sampling when comparing radiance.
- Verify that editor commands cannot mutate the document during export and that window events and loader frames continue during the slowest face and readback. Observe frame intervals on Vulkan and Metal, including a single-queue Vulkan configuration where available.
- Exercise worker startup failure, GPU failure, a write failure partway through publication, repeated export attempts and application close during rendering. Check that prior files survive failed publication, the busy state clears, and shutdown joins the worker before releasing the device. Joining must never depend on a main-thread callback still awaiting dispatch.
