# BG3 Script Extender - Unofficial Fork

[Install](#download-and-install) · [Settings](#configuration) · [Changes](CHANGELOG.md) · [Report a problem with this fork](https://github.com/ArialSenki/bg3se/issues) · [Release history / Historial](HISTORY.md)

**Versión no oficial basada en el trabajo de [Norbyte](https://github.com/Norbyte/bg3se).** Cierra el juego y desactiva cualquier otra instalación del extensor. Copia las dos DLL del directorio `bin` del ZIP a `Baldurs Gate 3\bin`. Al actualizar, sustituye ambas juntas y conserva tus ajustes JSON.

**BG3 Script Extender 34-fork.4** · [GitHub releases](https://github.com/ArialSenki/bg3se/releases) · [Nexus Mods](https://www.nexusmods.com/baldursgate3/mods/27294?tab=files)

By ArialSenki. A fork of [Norbyte's Baldur's Gate 3 Script Extender](https://github.com/Norbyte/bg3se), based on SE v34 (upstream main, commit `2aee1edc`).

**All credit for the Script Extender goes to Norbyte.** This is not the official build: report problems with it in this repository's issues or on its Nexus page, not to Norbyte.

**34-fork.4** fixes a freeze with Chains Be Gone and improves collection handling, drag and drop, and local crash reports. [Full changelog](CHANGELOG.md).

## What is different

- **Starts with mod managers.** Fixes the start-up crash (ntdll access violation) when the SE runs together with Native Mod Loader or a virtual file system such as MO2's.
- **Works offline.** The loader (`DWrite.dll`) loads `BG3ScriptExtender.dll` from the game's bin folder and never contacts an update server.
- **Readable console and logs.**
  - The console has time stamps, one table of SE mods, and a load summary with the slowest mods and the error count.
  - Errors and warnings are marked.
  - Repeated lines are counted instead of printed again.
  - The log is written to `%LOCALAPPDATA%\BG3ScriptExtender\Extender.log`, and the previous start is kept.
- **Crash reports stay on the PC.** A crash writes a minidump and a text report locally. Nothing is uploaded.
- **Crash and bug fixes:**
  - ImGui (mod menus such as MCM): Vulkan and DX11 crashes, frame generation, blocked input, the cursor over the controller UI, and CJK fonts.
  - Lua and Osiris: crashes turned into script errors, plus thread safety.
  - Noesis and networking fixes.
  - Timers, events, stats, JSON and mod variables: crashes, freezes and lost data.
- **Native camera API for native mods.** Includes the client camera and keyboard movement API written by Mazzle for the official SE ([upstream PR 633](https://github.com/Norbyte/bg3se/pull/633), credited to Mazzle as its author), so Camera Unleashed works without its UnleashER DLL: remove `Mazzle_Camera_Unleasher.dll` from `bin\NativeMods` when you use the fork (keep it with the official build). The loader also exports `SEUpdaterNotifyWhenLoaded` and `SEUpdaterGetModule` for native mods, as upstream's does.
- **Leaner.** The update server, package cache and Osiris/Lua debugger servers are removed. Use the official build for debugging.

Fixed issues from the upstream tracker: 248, 339, 408, 482, 509, 522, 563, 570, 594, 597, 603, 607, 628, 635.

## Download and install

1. Close the game and disable any other Script Extender installation.
2. Extract both DLLs from the archive's `bin` folder into `Baldurs Gate 3\bin`. With MO2 Revamped, install the archive as a Root/bin mod.
3. When updating, replace both DLLs together. Keep your existing JSON settings.

For the official version, use [Norbyte's build](https://www.nexusmods.com/baldursgate3/mods/2172).

## Troubleshooting this fork

If the game still loads an older build, check which copy of `DWrite.dll` your mod manager deploys. This loader does not fetch updates. Check that both DLLs come from the same archive. When reporting a crash, include the fork version, mod manager, renderer (DX11 or Vulkan) and the last action before the crash. Remove personal paths from any log excerpts.

## Configuration

Settings are read from `ScriptExtenderSettings.json` next to the game exe.

| Variable | Type | Default | Description |
|--|--|--|--|
| CustomProfile | String | empty | Optional folder name under `%LOCALAPPDATA%\Larian Studios`, for example `MyCampaign`. Leave it unset to use the default profile. |
| CreateConsole | Boolean | false | Opens the extender console window. |
| ConsoleQuickEdit | Boolean | false | Lets you select and copy console text by clicking and dragging (QuickEdit). The game freezes while text is selected; press Esc or Enter to continue. |
| VerboseLog | Boolean | false | Writes the extender's internal trace (script paths, Lua resets, network handshake) to the log. |
| EnableLogging | Boolean | false | Logs Osiris activity (rule evaluation, queries, etc.) to a file. |
| LogRuntime | Boolean | false | Logs the extender console and script output to a file. |
| LogCompile | Boolean | false | Logs Osiris story compilation to a file. |
| LogFailedCompile | Boolean | true | Logs errors during Osiris story compilation to a file. |
| LogDirectory | String | `My Documents\OsirisLogs` | Folder for the Osiris logs. |
| SendCrashReports | Boolean | true | After an extender crash, writes `LastCrash.dmp` and `LastCrash.txt` to `%LOCALAPPDATA%\BG3ScriptExtender`. Nothing is uploaded. |
| DeveloperMode | Boolean | false | Enables debug functionality for mod development, and the verbose log. |
| EnableAchievements | Boolean | true | Re-enables achievements for modded games. |

CustomProfile does not isolate all game files or Steam Cloud saves. Back up your game profile before switching profiles.

Use a single folder name for `CustomProfile`. Invalid names fall back to the default profile. If the loader cannot redirect graphics settings for a valid custom profile, startup stops to protect your main settings. Check `%LOCALAPPDATA%\BG3ScriptExtender\Updater.log` and use a regular folder without junctions or symbolic links.

The loader reads `ScriptExtenderUpdaterConfig.json` for two values only:
- `Debug`, which opens the loader console;
- `CachePath`, the folder of `Updater.log`.

## Building

1. Run `first-time-setup.bat` from the MSVC x64 Native Tools command prompt after cloning, to set up the external dependencies.
2. Build with Visual Studio 2022 (toolset v143), x64:
   - `BG3Extender` in the `Game Release` configuration gives `BG3ScriptExtender.dll`;
   - `BG3Updater` in `Release` gives the loader, shipped as `DWrite.dll`.

## API documentation

See [Docs/API.md](Docs/API.md). It is the same API as the official v34, plus the client camera API from upstream PR 633.

## License

Same as the original: MIT with the Commons Clause v1.0 ([LICENSE](LICENSE)). Free to use and share, never for sale.

- [NOTICE.txt](NOTICE.txt) says what was modified.
- [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) lists the licenses of the libraries built into the DLLs.
