#pragma once

#include "GameVersion.h"

BEGIN_SE()

struct UpdaterConfig
{
    std::string ManifestURL;
    std::string ManifestName;
    std::string UpdateChannel;
    std::optional<VersionNumber> TargetVersion;
    std::string TargetResourceDigest;
    std::wstring CachePath;
#if defined(_DEBUG)
    bool Debug{ true };
#else
    bool Debug{ false };
#endif
    // Development option, force loading of BG3ScriptExtender.dll from BG3 bin
    bool DebugLoadSE{ false };
    bool ValidateSignature{ true };
    bool IPv4Only{ false };
    bool DisableUpdates{ false };
    // Load the local version right away and check for updates in the background
    // (a newer version is used from the next start). False: check before loading, like upstream.
    bool BackgroundUpdate{ true };
};

void LoadConfigFile(std::wstring const& configPath, UpdaterConfig& config);

END_SE()
