# Building the unofficial fork

[Back to the fork](README.md) · [Identify a release](VERSIONS.md) · [Troubleshooting](TROUBLESHOOTING.md)

If you just want to play, use the two DLLs from the [same release](https://github.com/ArialSenki/bg3se/releases/tag/34-fork.4). These notes are for building the Windows x64 projects locally.

## Before you build

- Start in the repository root in an **x64 Native Tools Command Prompt**. Use a short path without spaces. The extender runs some of its build tools from paths that are passed without quotes.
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

Open **Properties → Details** on each DLL. The current `unofficial-fork` source sets **Product version** to `34-fork.4`. The separate numeric **File version** uses a different scheme. The [published files](VERSIONS.md) retain their original version resources and checksums. Rebuilding locally can give you a different hash.

I built both x64 projects with the v143 override and checked their version resources without installing them in the game. That check covers the local build. Testing the result with DX11 and Vulkan is a separate step.
