# Changelog

Short list per release; the commits have the details.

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
