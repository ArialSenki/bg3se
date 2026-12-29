# BG3 Script Extender · Unofficial fork

[English](README.md) · [Español](README.es.md)

**[Download 34-fork.5-rc7 · Tested in game](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc7)** · [Install](#download-and-install) · [Release history](HISTORY.md) · [Get help](#troubleshooting-this-fork)

I maintain this unofficial fork of [Norbyte’s Script Extender](https://github.com/Norbyte/bg3se) for Baldur’s Gate 3. It uses a local loader, works with mod managers and keeps crash reports on your PC. **All credit for the original Script Extender goes to Norbyte.** This fork is based on SE v34 at [`2aee1edc`](https://github.com/Norbyte/bg3se/commit/2aee1edcb5741b63b948a39f5f14e3f64d07b084).

**RC7 is the main download.** It fixes persistent timer IDs, missed variable updates for clients that join late, stale virtual textures and overlay startup on DX11 and Vulkan. [Detailed changelog](CHANGELOG.md)

I tested the packaged DLLs in the BG3 main menu on both renderers at 3840 × 2160 output, Ultra settings and DLSS Quality. Each run passed 19 checks and 600 ImGui cycles. **Campaign saves, live multiplayer and third-party graphics layers remain under review.** Save and networking tests used simulated services.

Back up your profile and both DLLs and use a separate save. For an ongoing campaign, [34-fork.4](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4) is still available. To roll back, restore both older DLLs together.

> **Windows says 34-fork.2?** Four builds share that label, including 34-fork.4. [Check both files](VERSIONS.md) before you replace anything.

## What is different

- **Starts with mod managers.** Fixes the start-up crash (ntdll access violation) when the SE runs together with Native Mod Loader or a virtual file system such as MO2's.
- **Works offline.** The loader (`DWrite.dll`) loads `BG3ScriptExtender.dll` from the game's bin folder and never contacts an update server.
- **Readable console and logs.**
  - The console has time stamps, one table of SE mods, and a load summary with the slowest mods and the error count.
  - Errors and warnings are marked.
  - Repeated lines are counted instead of printed again.
  - The log is written to `%LOCALAPPDATA%\BG3ScriptExtender\Extender.log`, and the previous start is kept.
- **Crash reports stay on the PC.** A crash writes a minidump and a text report locally. Nothing is uploaded.
- **Other fixes**
  - ImGui (mod menus such as MCM): Vulkan and DX11 crashes, frame generation, blocked input, the cursor over the controller UI, and CJK fonts.
  - Lua and Osiris: crashes turned into script errors, plus thread safety.
  - Noesis and networking fixes.
  - Timers, events, stats, JSON and mod variables: crashes, freezes and lost data.
- **Native camera API for native mods.** Includes the client camera and keyboard movement API written by Mazzle for the official SE ([upstream PR 633](https://github.com/Norbyte/bg3se/pull/633), credited to Mazzle as its author), so Camera Unleashed works without its UnleashER DLL: remove `Mazzle_Camera_Unleasher.dll` from `bin\NativeMods` when you use the fork (keep it with the official build). The loader also exports `SEUpdaterNotifyWhenLoaded` and `SEUpdaterGetModule` for native mods, as upstream's does.
- **For developers.** The update server, package cache and Osiris/Lua debugger servers are removed. Use the official build for debugging.

Related upstream reports addressed by the fork include 248, 339, 408, 482, 509, 522, 563, 570, 594, 597, 603, 607, 628, 635.

## Download and install

1. Close the game. Back up your game profile, saves, JSON settings and any existing loader. Disable any other Script Extender installation.
2. Get the [34-fork.5-rc7 ZIP](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc7) or the matching [Nexus Mods file](https://www.nexusmods.com/baldursgate3/mods/27294?tab=files). Pick the mod archive under **Assets**. GitHub’s source archives are for building.
3. For manual installation, copy `bin\DWrite.dll` and `bin\BG3ScriptExtender.dll` into `Baldurs Gate 3\bin`. With MO2 Revamped, install the Nexus MO2 Revamped file or the GitHub ZIP ending in `-MO2.zip` as a `Root/bin` mod. Use one method at a time.
4. When updating, replace both DLLs together and keep your [JSON settings](#configuration). Mixing builds can prevent the Vulkan overlay from appearing. Compare both deployed files with `SHA256SUMS.txt` in your ZIP. If you use Camera Unleashed, see the note about Mazzle’s DLL [above](#what-is-different).

**Upgrading from RC1?** Since RC3, unanswered network requests expire after ten minutes, even while the game is paused. Late replies do not run the callback. Since RC4, the extender ignores the global `MergeVirtualTextures` setting and keeps existing game tile sets.

**To remove the fork**, disable its entry in your mod manager or remove the two files you installed manually. Restore the loader you backed up if another mod needs it. For the official extender, follow [Norbyte’s instructions](https://www.nexusmods.com/baldursgate3/mods/2172). Check the requirements of your save’s mods before loading it with a different extender.

## Troubleshooting this fork

If an older build seems to load, check the copy of `DWrite.dll` your manager deploys. The loader does not fetch updates. Compare [both DLL hashes](VERSIONS.md) and check [the troubleshooting notes](TROUBLESHOOTING.md).

[Report a problem here](https://github.com/ArialSenki/bg3se/issues) or on the fork’s Nexus page. Include the fork and game versions, mod manager, renderer (DX11 or Vulkan) and last action before the problem. Remove personal data from log excerpts and keep crash dumps private. Please direct support requests for this build to me.

## Configuration

Place `ScriptExtenderSettings.json` next to the game executable in `bin`. If the file is missing there, the extender looks in the game’s working directory. The loader uses the same search order for the graphics profile. A launcher or mod manager can change that directory.

### Profiles and gameplay

- **`CustomProfile`** (string, default empty)  
  Optional folder name under `%LOCALAPPDATA%\Larian Studios`, for example `MyCampaign`. Leave it unset to use the default profile.
- **`EnableAchievements`** (boolean, default `true`)  
  Re-enables achievements for modded games.

### Console and development

- **`CreateConsole`** (boolean, default `false`)  
  Opens the extender console window.
- **`ConsoleQuickEdit`** (boolean, default `false`)  
  Lets you select and copy console text by clicking and dragging (QuickEdit). The game freezes while text is selected. Press Esc or Enter to continue.
- **`DeveloperMode`** (boolean, default `false`)  
  Enables debug functionality for mod development, and the verbose log.

### Logs and crash reports

- **`EnableLogging`** (boolean, default `false`)  
  Logs Osiris activity (rule evaluation, queries, etc.) to a file.
- **`ConsoleLogFile`** (boolean, default `true`)<br>
  Writes the startup console log to `%LOCALAPPDATA%\BG3ScriptExtender\Extender.log`. The previous log is `Extender.prev.log`.
- **`LogRuntime`** (boolean, default `false`)  
  Continues console and script output in a timestamped `Extender Runtime` file under `LogDirectory`.
- **`LogCompile`** (boolean, default `false`)  
  Logs Osiris story compilation to a file.
- **`LogFailedCompile`** (boolean, default `true`)  
  Logs errors during Osiris story compilation to a file.
- **`VerboseLog`** (boolean, default `false`)  
  Writes the extender's internal trace (script paths, Lua resets, network handshake) to the log.
- **`LogDirectory`** (string, default empty)<br>
  Folder for Osiris and runtime logs. When empty, the extender uses `Script Extender Logs` under the game’s active user profile.
- **`SendCrashReports`** (boolean, default `true`)  
  After an extender crash, writes `LastCrash.dmp` and `LastCrash.txt` to `%LOCALAPPDATA%\BG3ScriptExtender`. Nothing is uploaded.

CustomProfile does not isolate all game files or Steam Cloud saves. Back up your game profile before switching profiles.

Use a single folder name for `CustomProfile`. Invalid names fall back to the default profile. If the loader cannot redirect graphics settings for a valid custom profile, startup stops to protect your main settings. Check `%LOCALAPPDATA%\BG3ScriptExtender\Updater.log` and use a regular folder without junctions or symbolic links.

The loader reads `ScriptExtenderUpdaterConfig.json` for two values only:
- `Debug`, which opens the loader console;
- `CachePath`, the folder of `Updater.log`.

## Building

I build the loader and the extender separately. The projects specify `v145`. With Visual Studio 2022, pass `/p:PlatformToolset=v143` to MSBuild. Build Optick before the extender, since the solution leaves that project out.

[Build order, dependencies and output files](BUILDING.md) · [Check the version of a downloaded DLL](VERSIONS.md)

## API documentation

See [Docs/API.md](Docs/API.md). It is the same API as the official v34, plus the client camera API from upstream PR 633.

## License

Same as the original: MIT with the Commons Clause v1.0 ([LICENSE](LICENSE)). Free to use and share, never for sale.

- [NOTICE.txt](NOTICE.txt) says what was modified.
- [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) lists the licenses of the libraries built into the DLLs.
