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

std::wstring GetGraphicsProfile(std::wstring const& exeDir)
{
    auto path = exeDir + L"\\ScriptExtenderSettings.json";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        path = L"ScriptExtenderSettings.json";
    }

    std::string json;
    if (!ReadConfigFile(path, json)) return {};
    if (json.starts_with("\xEF\xBB\xBF")) json.erase(0, 3);

    Document root;
    if (root.ParseInsitu(json.data()).HasParseError() || !root.IsObject()) return {};
    auto name = ReadCustomProfile(root);
    return name.empty() ? std::wstring{} : FromStdUTF8(name);
}

END_SE()
