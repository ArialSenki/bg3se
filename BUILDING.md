# Building the unofficial fork

[Back to the fork](README.md) · [Identify a release](VERSIONS.md) · [Troubleshooting](TROUBLESHOOTING.md)

If you just want to play, use both DLLs from the [published RC7 release](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.5-rc7). These notes cover the local Windows x64 build of `34-fork.5-rc7`.

## Before you build

- Start in the repository root in an **x64 Native Tools Command Prompt**. Use a path without spaces for the manual commands below because they expand `%SE_FLAGS%` without quotes.
- Install the C++ build tools, Windows SDK and Python 3. Check that `MSBuild.exe` and `python` are available in that prompt. The project files specify `v145`. On Visual Studio 2022 I pass `/p:PlatformToolset=v143` for this build, so the project files stay unchanged.
- Use a separate working copy. Leave `BG3_BIN_DIR` unset. The projects can copy their output to that folder after a build. The commands below disable the copy step.
- Prepare the [external dependencies](External/README.md) first. My local build used a prepared `External` directory. The commands below start at that point.

## Build order

I build the projects individually so that the loader can be checked on its own. Run these commands from the same prompt and stop at the first error. The settings only apply to this prompt.

```bat
set "SE_FLAGS=/nologo /m:1 /p:Platform=x64 /p:PlatformToolset=v143 /p:SolutionDir=%CD%\ /p:BuildProjectReferences=false /p:PostBuildEventUseInBuild=false /p:CL_MPCount=1"
msbuild CoreLib\CoreLib.vcxproj /p:Configuration=Release %SE_FLAGS%
msbuild BG3Updater\BG3Updater.vcxproj /p:Configuration=Release %SE_FLAGS%
```

`CoreLib.lib` is shared. The loader project produces `x64\Release\BG3Updater.dll`. The download ships this file under the name `DWrite.dll`.

For the extender, keep the same settings. [Optick](Optick/Optick.vcxproj) is a separate project. The [solution](BG3Tools.sln) omits it, but the [extender](BG3Extender/BG3Extender.vcxproj) links against `Optick.lib`.

If you see an undeclared name such as `ImDrawFlags_StrokeOutside`, check the [ImGui revision](External/README.md#which-imgui-revision) before editing a generated header. Rebuild the imgui project after replacing the dependency.

```bat
msbuild ResourceBundler\ResourceBundler.vcxproj /p:Configuration=Release %SE_FLAGS%
msbuild LuaLib\LuaLib.vcxproj /p:Configuration=Release %SE_FLAGS%
msbuild imgui\imgui.vcxproj /p:Configuration=Release %SE_FLAGS%
msbuild Optick\Optick.vcxproj /p:Configuration=Release %SE_FLAGS%
msbuild BG3Extender\BG3Extender.vcxproj "/p:Configuration=Game Release" %SE_FLAGS%
```

The last project generates the enumeration, event and property data, runs `protoc` and packs the Lua scripts. Look for `x64\Game Release\BG3ScriptExtender.dll`. A missing `Lua.bundle` usually means one of those steps failed. Check the first error in the build output.

## Check the result

Open **Properties → Details** on each DLL. This local build sets **Product version** to `34-fork.5-rc7` on both files. The separate numeric **File version** uses a different scheme. The [published files](VERSIONS.md) retain their original version resources and checksums. Rebuilding locally can give you a different hash.

## Build local ZIPs

Use a clean Git checkout with the dependencies already prepared. [publish.ps1](publish.ps1) rebuilds the projects in the order above, disables the copy to `BG3_BIN_DIR` and creates local files only. From the tools prompt for Visual Studio 2022, run the following command in an environment that allows local PowerShell scripts. Use `pwsh.exe` if you run PowerShell 7. Omit `-PlatformToolset v143` to use the project default.

```bat
powershell.exe -NoProfile -File .\publish.ps1 -Channel Release -PlatformToolset v143
```

Look in `publish\<timestamp>` for the manual ZIP (`bin/`), the MO2 ZIP (`Root/bin/`) and a separate `PDB` folder. Each ZIP contains the two DLLs, SHA-256 checksums, installation instructions, source identifiers, licenses, notices and changelog. Keep local settings separate.

[package-release.py](package-release.py) checks x64 DLL headers, product versions, exports, Lua scripts and binary mappings before writing the two archives. It reads `x64\Release\BG3Updater.dll` and `x64\Game Release\BG3ScriptExtender.dll` by default. A direct compiler build can place **both** DLLs in `x64\Release`. Only for that layout, package an already built pair with the following command and choose a new output directory.

```bat
python -I -B package-release.py --extender-dir x64\Release --output publish\direct
```

These checks do not exercise the game, DX11, Vulkan or deployment through a mod manager.
