# External dependencies

[Build the two DLLs](../BUILDING.md) · [Third-party notices](../THIRD-PARTY-NOTICES.txt)

Use [pull-externals.bat](../pull-externals.bat) as the list of expected folders, revisions and build steps. It expects a fresh copy and stops if a clone or folder creation fails. Skip setup if you already have the dependencies.

**Downloads still need review.** The inherited curl and Noesis URLs use HTTP. The script checks command failures but does not authenticate the archives. Use a prepared dependency tree from a trusted source until these downloads have been updated and verified. Check the terms of each package before use.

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

[First-time setup](../first-time-setup.bat) uses `call` to prepare dependencies, generate the property maps and run `protoc` in order. It stops on the first failure. The dependency script requires an x64 MSVC tools prompt and builds protobuf with `cmake --build` for Debug and Release.

The extender project runs the same property map script before both x64 builds. **Game Release** also runs the protocol generator. **Game Debug** needs the protocol files generated beforehand. Both configurations run ResourceBundler last.
