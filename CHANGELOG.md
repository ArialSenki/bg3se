# Changelog

## 34-fork.5-rc7

Windows x64 release candidate under review. Install both DLLs together, keep your JSON settings and test on a separate save. Keep a backup of your profile and the previous pair.

### Saves, timers and multiplayer

- Save persistent timer handles and the next sequence value. Canceling a paused timer after a reload now targets the same timer even when a different timer was removed before saving. Restored timers can be inspected, canceled, paused or resumed before the first tick.
- Assign new IDs to old saves without handles and to invalid or duplicate records. The existing owner keeps its ID. A mod cannot recover a handle omitted from an older save by reloading it.
- Invalidate rejected cached Lua writes for both entity and mod variables. After serialization fails, the next read returns the last committed value or nil. A missing GUID still requires a new write once the entity has a GUID.
- Remember missed variable keys per connected client until the client reports support. Send the latest eligible value, including deletions, without repeating a broadcast to other clients. Clear pending keys on disconnect or reset.
- Check the serialized message size before sending an oversized entry. Preserve the existing wire format and 1,048,575-byte limit. Log a rejected entry, keep it dirty and retry after a new write or explicit MarkDirty.

### DX11 and Vulkan

- Resolve automatic DXGI dimensions from the actual swapchain, retry transient descriptor failures and retain a usable UI scale. Skip test presents and discard stale frames on resize or replacement.
- Prefer the SDL game window to additional swapchains on the same D3D11 device. During startup, protect a foreground game window from background helpers. If multiple windows exist before focus can be determined the initial selection remains best effort.
- Track up to eight surface instances and eight device candidates during Vulkan startup. Match physical devices when instances overlap. Select the first eligible color swapchain and retain its device across recreation. A second full-size rendering window presenting first remains ambiguous.
- Carry Vulkan candidates through the loader handoff. Release stale records on destruction and accept both earlier handoff sizes. Install the matched pair to use all startup fixes.

### Lua, data and resources

- Fix circular queue copy construction, assignment and growth when the inserted element comes from the same queue. Preserve FIFO order and clean up temporary storage on failure.
- Match the actual Lua proxy types for collection assignments, including AnimationSet.Entries and SkeletonSlots remaps. Update EntityHandle completion entries and boolean return annotations.
- Preserve unlabeled flag bits when editing and reassigning the same Lua name table for the same flag type. A fresh table still replaces the entire mask. Use an empty new table to clear it.
- Reject out-of-range path coordinates before computing a tile index. Clear prior request data on reuse, initialize missing origin and height values and retain explicit surface influences for the active request.
- Validate virtual texture inputs and the page data consumed by mip generation. Rebuild when inputs change at the same path or outputs disappear or change size. Retry incomplete merges, failed writes and failed mip generation on the next load.
- Refresh cached GUIDs when sources or merged outputs change. Preserve live resource slots and mappings owned by other paths. Output validation by size does not detect an unrelated same-size replacement.

### Additional fixes from the final review

- Ignore context-only DX11 device requests for overlay binding. Validate device, factory and swapchain outputs before accessing them, including in debug logs.
- Bound MiniCompactSet growth at 255 elements. Reject a 256th item from Lua by index or through table assignment without replacing the existing values. The native container also checks its limit.
- Remember a replacement Vulkan device created before the current one is destroyed. Keep the active device selected until teardown, including across a loader handoff.
- Reuse virtual texture registrations while a source remains missing or a merge is incomplete. Renew the mapping on recovery without closing an active game slot.
- When reading a save, skip a persistent timer whose remaining time is NaN so other valid timers can still run. Record a warning for the skipped entry.
- Recheck the current synchronization direction when flushing a queued variable. If a mod withdrew that direction, retire the pending send and keep the local value. A later write can synchronize again.

### Build and distribution

- Propagate failures from dependency setup, pre-build generators and release scripts. Validate the x64 DLL pair and stage separate manual and MO2 Revamped archives. Update build instructions, release templates and installation guidance.

## 34-fork.5-rc6

Windows x64 release candidate under review. Install both DLLs together and back up your profile first.

- User variables. If a cached write still has no entity GUID at flush time, discard that failed cache entry so assigning the same value after the GUID appears can save it. The original failed write still needs to be repeated.
- Vulkan. Filter compute-only creation calls by enabled surface and swapchain extensions. Keep the bound game device across swapchain changes. Avoid borrowing another pipeline cache. Skip overlay rendering for swapchains without color attachment support.
- Vulkan. Stop overlay submissions when a multi-swapchain present containing the active chain reports device loss. This does not restore a lost device or guarantee compatibility with every multi-device mod.
- Stats. Preserve sparse flag labels through bit position 64 while keeping the ordinary enumeration size guard.
- Build tools. Regenerate all outputs when any member of an event, enumeration or property map output set is missing or older than its inputs.

## 34-fork.5-rc5

Intermediate Windows x64 build. Install both DLLs together.

- Capture Vulkan queue family, count and flags at device creation, including early startup. Only query unflagged graphics queues requested by the game. Wait until presentation to choose the matching queue and create the command pool.
- Skip the overlay when presentation does not use a verified graphics queue or the startup information is missing. Leave the game presentation path intact. Older loaders can transfer their legacy state but do not supply the new Vulkan queue information.
- Log requested queues, the selected family and index, the first presentation and overlay errors, and a single timeout warning. Stop issuing overlay commands after a detected device loss. This does not recover the game's device or establish the cause of the earlier timeout.

## 34-fork.5-rc4

Local Windows x64 candidate under review. Back up your game profile before testing.

- Keep GTS buffers alive during stitching and free them on success or error. Reuse complete source mappings, refresh resource associations, retry partial merges and detect failed writes. Ignore the unfinished global MergeVirtualTextures option to preserve registered tile sets.
- Apply noncombat path surface costs per actual cell, reset pooled influences and preserve explicit overrides. A direct cost counts twice. Otherwise use one fifth of the strongest nearby cost, preferring a penalty on a tie. Clamp the score to the integer range.
- Check DX11 binding transactions and filter Vulkan devices without presentation support. Use matching Vulkan function types.
- Integrate upstream changes by AtilioA (#651, #653, #656, #658) for cursor scale, SetOpen, selectable toggles and Window.OnResize, plus SoundSettings by Gwynerva (#632).
- Document the Log payload, optional subscription settings and component enumeration. Restore missing generated files and run each setup stage with error propagation.

## 34-fork.5-rc3

Windows x64 release candidate under review. Back up your profile and use a separate save.

- Release pending deferred calls when a Lua queue is destroyed before its next flush. Discard these calls without running user code during teardown. Cancelled slots remain safe to discard.
- Expire unanswered network requests after ten minutes of monotonic real time, including while gameplay is paused. Discard replies at or after the deadline without invoking the callback. Sweep expired entries on update at most once per second. Replies accepted before expiry still run on the next flush.
- Skip request ID zero and IDs that remain in use when the 32-bit counter wraps. The wire format is unchanged.
- Compatibility risk for mods that expect a reply after ten minutes. There is no new error callback or retry. This is a lifetime limit, not a cap on burst size.
- Run Tests/NetworkQueue/run.ps1 -Source . with clang++ on PATH from the repository root to exercise the queue and request code with a simulated clock and Lua delegates.

## 34-fork.5-rc2

Windows x64 release candidate under review. Use a separate save.

- Repeating timers skip missed deadlines after a stall. Short delays preserve the original cadence, and updates at a frozen timestamp cannot enqueue the same repeat again.
- Console commands and legacy network messages now call only the listeners present when dispatch starts. A listener registered by a callback starts on the next dispatch.
- If a log event throws, later log entries still reach listeners. The original error is propagated after clearing the recursion guard.
- Added standalone regression checks for all three cases. Run both Lua files and the native timer test described in Tests/README.md.
- Includes the RC1 fixes below. Keep the previous pair of DLLs to roll back.

## 34-fork.5-rc1

This Windows x64 release candidate targets SE v34. Use a disposable save and keep a copy of the previous DLL pair.

### Variables and diagnostics

- Retry a cached SyncOnWrite update at the next flush if the entity did not yet have a UUID. A still-missing UUID produces a diagnostic. Serialization errors are reported once.
- Preserve the original diagnostic when a network handler raises a Lua table as its error.

### Timers and mod events

- Extend the timer generation from 10 to 29 bits without moving the two kind flags. Drop stale heap entries on update after heavy cancellation or pause churn. Skip missed intervals after a large delay.
- Keep a malformed stat header from redirecting edits into the previous entry. Resolve builtin imports independently of the active mod.
- Unwind failed event dispatches, honor lower load-time profiler thresholds, and use case-insensitive UUID keys for channel lookup. Channel names remain case-sensitive.

### Lua helpers

- Keep commented directives inactive in Ext.Stats.LoadStatsFile and preserve a pending entry across comments.
- Preserve zero returns and trailing nils in Ext.Require and both profiling helpers.
- End profiling scopes on callback failures and capture event tracebacks before unwinding.
- Keep log filters unchanged on invalid levels. Recognize early event subscriptions without reporting duplicate registration.
- Run the standalone Lua 5.3 checks with `lua Tests/CoreLibs.lua` from the repository root.

### Native fixes

- Use the populated component list for single-component entity queries. Handle unavailable singleton queries and allow a failed system subscription to be retried.
- Keep real-time timers independent of the game clock. Preserve pending persistent timers when saving again before the first update after loading.
- Keep existing entity and mod variables on unsupported Lua assignments. Reserve deletion for explicit nil. Recheck a missing entity UUID before writing to the save.
- Retry immediate variable updates if a message is unavailable. Coalesce pending writes by key and split batches before adding a large value.
- Validate stat templates before registering a name. Copy condition text under the pool lock, check indices, support clearing rolls and bound flag positions.
- Use separate Vulkan image and sampler descriptors. Handle swapchain replacements, partial initialization and failed overlay submissions without overwriting the game's presentation data.
- Recreate destroyed tooltips and reclaim unreferenced drawing lists when they become transient.

The [in-game regression checks](https://github.com/ArialSenki/bg3se/blob/34-fork.5-rc1/Tests/README.md) are separate from the built-in Lua bundle. Startup and menu scripts passed on DX11 and Vulkan. Full sessions, saving and reloading, and multiplayer still need testing.

## 34-fork.4

- Keep the cached texture generation when moving images in ImGui.
- Exclude the dump writer from local minidumps while retaining the module list and faulting thread.
- End a fatal crash safely if the reporter itself fails or normal process termination returns.

### Included from 34-fork.4-rc1 (18 December 2026)

- Keep the original PointToScreen function for Lua calls when a native mod replaces its mapping. This fixes a freeze seen with Chains Be Gone 1.1.0.
- Allow compatible Noesis properties to accept collections. Release temporary references after assignment.
- Keep clicks, tooltips and drag targets on ImGui headers, trees and tabs separate from their children. Includes [AtilioA's event handling changes](https://github.com/Norbyte/bg3se/pull/657).
- Keep simultaneous crashes from overwriting the first report. A stalled reporter now has two minutes to finish, with up to ten extra minutes for an open crash dialog. An interrupted dump may be incomplete.

## 34-fork.3 beta (17 December 2026)

- Mod menus can now open when the Extender loads late on DX11 or Vulkan. Fixed DX11 scaling after resizing the window.
- Added optional `CustomProfile` support. If the loader cannot redirect graphics settings, it stops startup to protect the main profile.
- Stat edits reuse stored values. Reads and writes share a lock so growing a pool cannot invalidate a value being read.
- Fixed missed matches at the end of a scan, queued mouse input, and errors when loading mod settings or passing long strings to Osiris.

This build adapts Norbyte's [stat pools](https://github.com/Norbyte/bg3se/commit/063c28136a61b12bf2f5571470fdfe3a9c9bedb5) and [startup changes](https://github.com/Norbyte/bg3se/commit/7c515d9f28343803c9cd582c024f0e9091723265).

## 34-fork.2 (13 December 2026)

Tested with game version 4.78.54.485 in DX11 and Vulkan.

**New**
- `ConsoleQuickEdit` setting: select and copy console text with the mouse. Off by default, as the game freezes while text is selected.

**Timers, events and mod data**
- Timers that a mod creates while it loads wait for their full delay. They used to fire almost at once.
- Cancelling a timer that expires in the same frame works.
- A mod variable set to something that can't be saved keeps its last valid value instead of being erased, and the error names the variable.
- `Ext.Json`: no crash on very large number keys, similar decimal keys aren't merged, and text with zero bytes isn't cut. Decimal keys are written as `0.5` instead of `0.500000`.
- A handler with an invalid priority gives an error instead of freezing the game.
- One-shot handlers run once, also if they raise the same event again.
- Entity event handlers can subscribe and unsubscribe while the event is running.
- Assigning a list, map or set of the game to itself no longer empties it.
- Network replies that can't be sent are reported with their mod and channel.

**Crashes**
- Config files saved with a UTF-8 BOM, or empty, no longer stop the game from starting.
- Mod menus (ImGui): crashes while mods are reloaded, when a window is attached to itself or to its own tooltip, with table rows outside a table, and with very long font names.
- Stats: removing a functor and adding another, and creating treasure tables.
- Lua: the `Max` and `Sentinel` labels, negative replication flags, and a missing picking system.

**Other fixes**
- `Ext.Stats.LoadStatsFile` reads the last line when it has no line break, and reports missing files.
- Osiris: no false "Symbol not found" errors when a mod's story is added to an existing save.
- Virtual textures: the merged tile sets are opened on every module load, the most used first, and one that can't be opened is reported (upstream issue 585, only partly solved).
- The log and the crash reports show the real version.
- Entity dumps show entity references as handles instead of expanding them.

## 34-fork.1 (8 December 2026)

- Based on SE v34 (upstream main, `2aee1edc`).
- Client camera and keyboard movement API by Mazzle (upstream PR 633). Camera Unleashed works without `Mazzle_Camera_Unleasher.dll`.
- The loader exports `SEUpdaterNotifyWhenLoaded` and `SEUpdaterGetModule` for native mods.

## 33-fork.3 (8 December 2026)

- First public beta, based on SE v33.
