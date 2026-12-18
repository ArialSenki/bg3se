# Changelog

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
