#include <Config.h>
#include <CoreLib/JsonLibs.h>
#include <fstream>

#include <CoreLib/ConfigUtils.inl>

BEGIN_SE()

using namespace rapidjson;

std::wstring GetDefaultCachePath()
{
    TCHAR appDataPath[MAX_PATH];
    if (!SUCCEEDED(SHGetFolderPath(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, appDataPath)))
    {
        return L"";
    }

    return std::wstring(appDataPath) + L"\\BG3ScriptExtender";
}

// Options of the old online updater (ManifestURL, UpdateChannel, TargetVersion, DisableUpdates,
// BackgroundUpdate, LoadLocalExtender, ...) are ignored: the local DLL is always loaded.
void ApplyConfig(UpdaterConfig& config, Document& root)
{
    ConfigGet(root, "CachePath", config.CachePath);
#if defined(HAS_DEBUG_LOGGING)
    ConfigGet(root, "Debug", config.Debug);
#endif
}

void LoadConfigFile(std::wstring const& configPath, UpdaterConfig& config)
{
    config.CachePath = GetDefaultCachePath();

    ApplyConfigFile(configPath, config, &ApplyConfig);
}

END_SE()
