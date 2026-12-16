# Command history API

`bg2e::app` provides optional command infrastructure. It does not observe scene
setters and does not depend on Composer. Include `<bg2e/app/all.hpp>` or the
individual headers. The public declarations are in [`Command.hpp`](../../../lib/include/bg2e/app/Command.hpp),
[`CommandHistory.hpp`](../../../lib/include/bg2e/app/CommandHistory.hpp),
[`CommandQueue.hpp`](../../../lib/include/bg2e/app/CommandQueue.hpp),
[`CommandTransaction.hpp`](../../../lib/include/bg2e/app/CommandTransaction.hpp),
and [`CompositeCommand.hpp`](../../../lib/include/bg2e/app/CompositeCommand.hpp).

## Implement a command

```cpp
class SetExposure final : public bg2e::app::Command {
public:
    const bg2e::app::CommandInfo& info() const noexcept override;
    bg2e::app::CommandMemory memory() const override;
    bg2e::app::CommandResult execute() noexcept override;
    bg2e::app::CommandResult undo() noexcept override;
    bg2e::app::CommandResult redo() noexcept override;
};
```

The class must capture target identity and before/after values and must not let
exceptions escape its operations. `Rejected`, `Cancelled`, `Failed` and `NoOp`
must leave the model unchanged; partial work must be compensated. A failed
compensation returns `Faulted`. `CommandResult::message` is a `string_view` and
must refer to static-lifetime text. `CommandInfo` declares display name,
category, history policy (`Never`, `Always`, `UserPreference`), document impact
and undoability. Policy is resolved at admission, so later preference changes
do not rewrite existing entries. `CommandMemory` reports local retained bytes
and immutable resource-version tickets. Reuse one ticket identity only when all
users declare the same byte count.

## History and execution

`CommandHistory` defaults to 256 entries and 1 GiB. It is owner-thread only;
commands, callbacks and destruction use that same thread. `prepare` returns an
admission result and move-only reservation. `execute(reservation)` consumes it;
the convenience overload prepares and executes directly. `undo` and `redo`
operate on the cursor. `documentState`, `savedState` and `dirty` distinguish
document identity from history count. Call `markSaved()` only after successful
IO and with no active preview. `noteNonhistoricalChange` requires explicit
compatibility. Replacing a document requires a greater generation in
`resetBaseline`; pending reservations from older generations become stale.

Limits apply to retained undo/redo entries, not admission. After a successful
edit or transaction commit, history discards the oldest applied entries until
both limits are satisfied. Failed/no-op edits and cancelled previews preserve
history. Pending reservations and active previews may temporarily exceed the
limits. An individual command larger than the budget still executes, but is
not retained for undo. Zero limits disable retention without disabling edits.
`setLimits` trims immediately, discarding oldest undo entries and then the
farthest redo entries, preserving the next redo's baseline. Applications can
also call `discardOldest` or `discardRedo` explicitly.
`CommandReleaseSink` can defer destruction; its implementation
must retain both the command and its resource accounting until the caller's
safe retirement boundary, and must not re-enter history.

### Entry limits without byte estimates

`CommandHistory::entriesOnly(entries, preferences, release)` returns a
`std::unique_ptr<CommandHistory>`. Creation requires a positive entry count.
In this mode `setLimits` rejects zero entries and ignores the byte limit.
`retainedBytes()` returns zero. The history never requests `memory()` or
`memoryForUpdate()`. Commands validate inputs and retain resources directly.
The release sink receives the command and empty accounting data. With the
ordinary constructor, missing estimate overrides cause a recoverable rejection
when the corresponding estimate is required.

Composer sets `maxHistoryCommands` in `command/Dispatcher.cpp` to five.
Choose a value from one through ten and rebuild Composer to change it.
Each committed interaction counts once. After a successful recorded change,
the redo branch is cleared and the oldest applied commands are evicted as
needed. The queue's transport limits are independent.

## Queue and transaction

`CommandQueue` takes a caller-owned executor. `pump()` schedules at most one
head; the executor invokes either run or cancel exactly once at an appropriate
boundary. Queue callbacks run on the history owner thread. Pending jobs are
limited to 1024 and update payloads have a configurable byte ceiling. Adjacent
unscheduled absolute updates coalesce only when interaction, generation and
exact target/property key match. Ordinary updates keep FIFO order. Always call
`shutdown()` at a safe boundary before destroying history or device resources.
`cancelPending()` returns `Rejected` if called during model execution, leaving
queued jobs intact. `setPayloadLimit()` rejects reductions below pending payload
bytes without changing the previous limit. These recoverable rejections do not
throw; owner-thread violations remain programming errors.

Implement continuous actions as `CommandTransaction`: `begin()` captures the
baseline once, `update(any)` applies a preview and restores the previous preview
if that update fails, and `changed()` determines whether commit records an
entry. `memoryForUpdate` must bound before, redo, preview and rollback state
before each update. History exposes begin/update/commit/cancel methods; the
queue exposes corresponding enqueue methods. Transaction ID checks prevent
late updates from crossing interactions. Commit adopts the already-applied final
state and never calls `execute()` a second time. `changed()` must compare final
values with the baseline, so an interaction that returns to its initial values
creates no entry. `dirty()` includes an effective document preview even before
Commit. Cancel invokes the transaction's `undo()`; failed restoration retains
ownership for recovery.

Composer connects CPU material values and reflected component/environment values
to these transactions through renderer-boundary callbacks. Its deferred Commit
acknowledges admission; Cancel acknowledges completed restoration. This host
transport is separate from the generic `CommandQueue` transaction API; see
[continuous interactions](../../architecture/command-memento/continuous-interactions.md).

`CompositeCommand` is one history entry. Its immutable children must be
undoable, share category and policy, and have compatible document impact. It
compensates children completed before a failure; failed compensation faults the
history. See the [architecture guide](../../architecture/command-memento/index.md)
for execution states, examples and application integration.

## Applications without history

No SDK widget or gizmo requires these classes. An application may continue to
mutate in its existing callback, use `EditSession` only to group its own
callbacks, or connect typed intents to its own undo system. Notifications such
as `onChanged` remain notifications after mutation; they are not safe command
requests. A supervised edit must receive immutable proposed values before
mutation and own validation, scheduling, capture and rollback.
