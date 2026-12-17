#pragma once

#include "GameVersion.h"

BEGIN_SE()

// The loader always loads BG3ScriptExtender.dll from the folder of DWrite.dll; there is no
// update server. Only the log folder and the debug console are configurable.
struct UpdaterConfig
{
    // Folder of Updater.log (%LOCALAPPDATA%\BG3ScriptExtender by default)
    std::wstring CachePath;
#if defined(_DEBUG)
    bool Debug{ true };
#else
    bool Debug{ false };
#endif
};

std::wstring GetGraphicsProfile(std::wstring const& exeDir);
void LoadConfigFile(std::wstring const& configPath, UpdaterConfig& config);

END_SE()
