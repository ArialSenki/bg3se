# External dependencies

[Build the two DLLs](../BUILDING.md) · [Third-party notices](../THIRD-PARTY-NOTICES.txt)

Use [pull-externals.bat](../pull-externals.bat) as the list of expected folders, revisions and build steps. Work in a fresh copy. Some commands reset dependency checkouts. The script also references older HTTP downloads for curl and Noesis. Check the source, integrity and terms of those packages before using them.

With an existing dependency tree, check these paths before running MSBuild.

| Used for | What to check under `External` |
| --- | --- |
| Headers | `glm`, `rapidjson\include`, `NoesisGUI-NativeSDK-win-3.1.7-Indie\Include`, `SDL\include`, `imgui` and `Vulkan\Include` |
| Native libraries | `Detours\lib.X64\detours.lib`, `SDL\lib\x64\SDL2.lib` and `VulkanLib\Lib\vulkan-1.lib` |
| Lua and profiling | `lua\src` and `optick\src`. Build the projects from the repository root. |
| Protocol buffers | `protoc\bin\protoc.exe`, `protobuf\src`, `protobuf-build\_deps\absl-src` and `protobuf-build\Release\libprotobuf-lite.lib` |

Keep the other sources listed by the dependency script alongside these folders. A checkout of the headers alone is incomplete.

## Which ImGui revision?

I ran into missing `ImDrawFlags_*` names with an older 1.91.9b checkout. The build script pins [Norbyte’s ImGui at 0c44880](https://github.com/Norbyte/imgui/tree/0c44880d5f783e83d0e086a9dfc5d8caf055051a). Use that revision for the library and its headers. The file `External\imgui\imgui.h` in that checkout reports `1.93.1 WIP`. Keep the dependency under `External\imgui` and the Visual Studio project under `imgui` at the repository root.

## Setup scripts

[First-time setup](../first-time-setup.bat) starts another batch file without `call`, so control can pass to that file before the remaining lines run. Check each dependency and generated file. In the x64 **Game Release** configuration the extender project runs its own generation steps. The build guide assumes you already have the dependencies locally.
