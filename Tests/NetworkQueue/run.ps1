param([Parameter(Mandatory)][string]$Source,[string]$Compiler='clang++')
$ErrorActionPreference='Stop'
$z=Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
New-Item $z -ItemType Directory|Out-Null
Copy-Item "$PSScriptRoot/queue.cpp" $z
Push-Location $Source
try {
$h=Get-Content BG3Extender/Lua/Shared/LuaDelegate.h -Raw;$h.Substring($h.IndexOf('template <class T>', $h.IndexOf('private:')))|Set-Content "$z/QueuePart.h";$net=Get-Content BG3Extender/Lua/Libs/Net.inl -Raw;$net.Substring($net.IndexOf('BEGIN_NS'),$net.IndexOf('bg3se::net::ExtenderMessage* BuildMessage')-$net.IndexOf('BEGIN_NS'))+"END_NS()"|Set-Content "$z/NetPart.h";(Get-Content BG3Extender/Lua/Libs/Net.h -Raw).Replace('std::chrono::steady_clock','FakeClock').Replace('private:', 'public:') | Set-Content "$z/Network.h"
& $Compiler -std=c++23 -IBG3Extender "$z/queue.cpp" -o "$z/queue.exe"
if($LASTEXITCODE){throw 'Compilation failed'}
& "$z/queue.exe"
$code=$LASTEXITCODE
} finally {Pop-Location}
exit $code
