# Standalone tests

From the repository root, run `lua Tests/CoreLibs.lua` and `lua Tests/DispatchRegression.lua` with Lua 5.3. Each replaces engine globals, so never run it in a game session.

To test handle reuse, pause churn and delayed repeats outside BG3, compile `Tests/NativeTimers/stress.cpp` with LLVM-MinGW and C++23. Use the test includes first, only for this executable. It runs the production timer and pool code against fake engine services.

```powershell
clang++ -std=c++23 -ITests/NativeTimers/include -I. -IBG3Extender Tests/NativeTimers/stress.cpp -o "$env:TEMP/bg3se-timer-check.exe"
& "$env:TEMP/bg3se-timer-check.exe"
```

# In-game regression checks

These are opt-in checks for a disposable single-player session. Start with a backup and do not save over a campaign. The files are outside `BG3Extender/LuaScripts` and do not run on startup.

Copy only Stats.lua, Variables.lua, ImGui.lua and Timers.lua to `Script Extender/Tests` in the active game profile. Enable the extender console. After loading a party, run the relevant line in the indicated console context. A missing file or syntax error should stop the command.

## Server

```lua
assert(Ext.Utils.LoadString(assert(Ext.IO.LoadFile("Tests/Stats.lua"))))()
assert(Ext.Utils.LoadString(assert(Ext.IO.LoadFile("Tests/Variables.lua"))))(assert(Ext.Mod.GetLoadOrder()[1]))
```

- Stats creates a temporary spell after three deliberately invalid creation attempts. Run it once per session. Check the template, conditions and clearing a roll.
- Variables uses the first loaded module as its test namespace. It registers nonpersistent test keys on that module and the host character. Four expected error messages indicate rejected functions. Each old value should survive and an explicit nil should clear it.

## Client

```lua
assert(Ext.Utils.LoadString(assert(Ext.IO.LoadFile("Tests/ImGui.lua"))))()
```

Run this with the UI initialized on each renderer. The script destroys and recreates a tooltip and releases a drawing list. Separately, open a mod menu containing images, resize the window repeatedly, switch display modes and reload the UI. Check for missing textures, hangs, stale frames and graphics errors in the log.

## Either context

```lua
assert(Ext.Utils.LoadString(assert(Ext.IO.LoadFile("Tests/Timers.lua"))))()
```

Use a context where the game clock can be held still while Tick events continue. Keep it paused for at least one second. The result appears asynchronously in the log. If Tick also stops, this run cannot establish the difference between the two clocks.

## Additional integration checks

- Check a known entity by UUID and compare component listings before and after a level change.
- In a separate test save, restore a persistent timer and save again before the first update if the test harness allows it. After reloading, the timer should fire once after its remaining delay.
- With the same build on two peers, change a synchronized variable repeatedly before the network handshake completes. Confirm the peer gets the latest value once. Also check a normal write after connection and a change to nil.
