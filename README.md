# BG3 Script Extender - MO2 Revamped fork

This branch is a fork of [Norbyte's Baldur's Gate 3 Script Extender](https://github.com/Norbyte/bg3se), based on SE v33 (commit 1fa0e10). All credit for the Script Extender goes to Norbyte. It is not the official build: report problems with it to MO2 Revamped, not to Norbyte.

What the fork changes:
- start-up fixes with Native Mod Loader and mod managers' virtual file systems;
- offline loader, with no update server;
- readable console and logs, and crash reports kept on the PC;
- many crash and bug fixes.

The Ext.* Lua API is kept as it is. The full list of changes is in the commit history after 1fa0e10. The debugger servers were removed; use the official build for debugging.

Same license as the original: MIT with the Commons Clause v1.0 (see LICENSE). Free, never for sale.

The original README follows.

---

# Norbyte's Baldur's Gate 3 Script Extender

[Downloads available here](https://github.com/Norbyte/bg3se/releases)

The Script Extender adds Lua/Osiris scripting support to the game.
[API Documentation](https://github.com/Norbyte/bg3se/blob/master/Docs/API.md)

### Configuration

The following configuration variables can be set in the `ScriptExtenderSettings.json` file:

| Variable | Type | Default | Description |
|--|--|--|--|
| CreateConsole | Boolean | false | Creates a console window that logs extender internals. Mainly useful for debugging. |
| EnableLogging | Boolean | false | Enable logging of Osiris activity (rule evaluation, queries, etc.) to a log file. |
| LogRuntime | Boolean | false | Log extender console and script output to a log file. |
| LogCompile | Boolean | false | Log Osiris story compilation to a log file. |
| LogFailedCompile | Boolean | true | Log errors during Osiris story compilation to a log file. |
| LogDirectory | String | `My Documents\OsirisLogs` | Directory where the generated Osiris logs will be stored. |
| EnableExtensions | Boolean | true | Make the Osiris extension functionality available ingame or in the editor. |
| SendCrashReports | Boolean | true | After a crash in the extender, write a minidump and a text report to `%LOCALAPPDATA%\BG3ScriptExtender\LastCrash.dmp` / `LastCrash.txt` and show where they are. Nothing is uploaded. |
| ~~DumpNetworkStrings~~ | Boolean | Not implemented yet | Dumps the NetworkFixedString table to `LogDirectory`. Mainly useful for debugging desync issues. |
| DeveloperMode | Boolean | false | Enables various debug functionality for development purposes. |
| DisableModValidation | Boolean | true | Disable module hashing when loading modules. |
| EnableAchievements | Boolean | true | Re-enable achievements for modded games. |

### Build Instructions

Run `first-time-setup.bat` from the MSVC x64 Native Tools cmdline after cloning the repo ensure that all external dependencies are set up correctly.
Afterwards you can build/develop the solution using normal Visual Studio tools.
