@echo off
setlocal
if not defined VCToolsInstallDir goto no_msvc

pushd "%~dp0External" || exit /b 1

rem ##### BCDEC #####
rem NOTE: No tagged releases, locked to specific commit

git clone https://github.com/iOrange/bcdec || goto failed
git -C bcdec checkout --detach 80859ed3b7afb1c527a2a99d70c61457bea72d0c || goto failed

rem ##### CURL #####
rem TODO - will need to make a proper build instead of fetching a static one

curl --fail -L http://bg3se-updates.norbyte.dev/Stuff/curl.zip -o curl.zip || goto failed
tar -xf curl.zip || goto failed

rem ##### DETOURS #####

git clone https://github.com/microsoft/Detours --branch v4.0.1 || goto failed
cd Detours || goto failed
nmake || goto failed
cd .. || goto failed

rem ##### FASTLZ #####

git clone https://github.com/ariya/FastLZ --branch 0.5.0 || goto failed

rem ##### GLM #####

git clone https://github.com/g-truc/glm --branch 1.0.3 || goto failed

rem ##### IMGUI #####

git clone https://github.com/Norbyte/imgui || goto failed
git -C imgui checkout --detach 0c44880d5f783e83d0e086a9dfc5d8caf055051a || goto failed

rem ##### LUA #####

git clone https://github.com/Norbyte/lua-dos lua || goto failed

rem ##### LZ4 #####

git clone https://github.com/lz4/lz4 --branch v1.10.0 || goto failed

rem ##### NOESIS #####

curl --fail -L http://bg3se-updates.norbyte.dev/Stuff/NoesisGUI-NativeSDK-win-3.1.7-Indie.zip -o NoesisGUI-NativeSDK-win-3.1.7-Indie.zip || goto failed
tar -xf NoesisGUI-NativeSDK-win-3.1.7-Indie.zip || goto failed

rem ##### OPTICK #####

git clone https://github.com/Norbyte/optick || goto failed

rem ##### PROTOBUF #####

curl --fail -L https://github.com/protocolbuffers/protobuf/releases/download/v36.1/protoc-36.1-win64.zip -o protoc.zip || goto failed
mkdir protoc || goto failed
tar -xf protoc.zip -C protoc/ || goto failed

git clone https://github.com/protocolbuffers/protobuf --branch v36.1 || goto failed
cmake -DCMAKE_CXX_STANDARD=23 -DCMAKE_CXX_FLAGS="/DWIN32 /D_WINDOWS /EHsc /D_ITERATOR_DEBUG_LEVEL=0" -S protobuf -B protobuf-build || goto failed
cmake --build protobuf-build --config Debug --target libprotobuf-lite --parallel || goto failed
cmake --build protobuf-build --config Release --target libprotobuf-lite --parallel || goto failed

rem ##### RAPIDJSON #####

git clone https://github.com/tencent/rapidjson || goto failed
git -C rapidjson checkout --detach 24b5e7a8b27f42fa16b96fc70aade9106cf7102f || goto failed

rem ##### SDL #####
rem NOTE - Use the same version BG3 uses (2.30.6)

curl --fail -L https://github.com/libsdl-org/SDL/releases/download/release-2.30.6/SDL2-devel-2.30.6-VC.zip -o SDL.zip || goto failed
mkdir SDL || goto failed
tar -xf SDL.zip -C SDL/ --strip-components 1 || goto failed

rem ##### STB #####

git clone https://github.com/nothings/stb || goto failed
git -C stb checkout --detach 7023e273f1513b68b8d4086077c6faca555d50df || goto failed

rem ##### TINYCRYPT #####
rem NOTE: Archived repo, no need to lock to specific commit

git clone https://github.com/intel/tinycrypt || goto failed

rem ##### VK #####

git clone https://github.com/KhronosGroup/Vulkan-Headers Vulkan --branch vulkan-sdk-1.4.357 || goto failed

rem ##### ZIPLIB #####

git clone https://github.com/Norbyte/ZipLib || goto failed
cd ZipLib || goto failed
msbuild ZipLib.sln "/p:Configuration=Debug" /target:ZipLib /m /nologo /consoleloggerparameters:summary || goto failed
msbuild ZipLib.sln "/p:Configuration=Release" /target:ZipLib /m /nologo /consoleloggerparameters:summary || goto failed
cd .. || goto failed

popd
exit /b 0

:failed
set "rc=%errorlevel%"
popd
exit /b %rc%

:no_msvc
echo pull-externals.bat must be invoked from the MSVC x64 Native Tools commandline prompt
exit /b 1
