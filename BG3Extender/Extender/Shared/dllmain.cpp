#include "stdafx.h"
#include "resource.h"
#include <Extender/Shared/DWriteWrapper.h>
#include <Extender/Shared/ExtenderConfig.h>
#include <Extender/ScriptExtender.h>
#include <CoreLib/JsonLibs.h>
#include <sstream>
#include <fstream>
#include <Extender/Shared/ExtenderConfig.inl>

using namespace bg3se;

// The settings file lives next to the game executable (bin\). Reading it relative to the
// working directory missed it whenever the game was started from another folder (launchers,
// mod managers, shortcuts), so settings like CreateConsole seemed to be ignored.
std::wstring GetExtenderConfigPath()
{
    HMODULE exe = GetModuleHandleW(L"bg3.exe");
    if (exe == NULL) {
        exe = GetModuleHandleW(L"bg3_dx11.exe");
    }

    wchar_t path[MAX_PATH];
    DWORD len = exe != NULL ? GetModuleFileNameW(exe, path, (DWORD)std::size(path)) : 0;
    if (len > 0 && len < std::size(path)) {
        std::wstring configPath(path, len);
        auto sep = configPath.find_last_of(L'\\');
        if (sep != std::wstring::npos) {
            configPath = configPath.substr(0, sep + 1) + L"ScriptExtenderSettings.json";
            if (GetFileAttributesW(configPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                return configPath;
            }
        }
    }

    return L"ScriptExtenderSettings.json";
}

void SetupScriptExtender(HMODULE hModule)
{
    gExtender = std::make_unique<ScriptExtender>();
    auto & config = gExtender->GetConfig();
    LoadConfig(GetExtenderConfigPath(), config);

    // Enable console if shift is down when the game is launched
    if (GetAsyncKeyState(VK_SHIFT) < 0) {
        config.CreateConsole = true;
    }

    gCoreLibPlatformInterface.GlobalConsole->SetDebugOutput(config.VerboseLog || config.DeveloperMode);

    DisableThreadLibraryCalls(hModule);
    gCoreLibPlatformInterface.GlobalConsole->SetQuickEdit(config.ConsoleQuickEdit);
    if (config.CreateConsole) {
        gCoreLibPlatformInterface.GlobalConsole->Create();
    }

    // Copy of the console output next to the updater's log, readable by mod managers.
    // The previous start is kept as Extender.prev.log.
    wchar_t localAppData[MAX_PATH];
    if (config.ConsoleLogFile && GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH) > 0) {
        std::wstring logDir = std::wstring(localAppData) + L"\\BG3ScriptExtender";
        CreateDirectoryW(logDir.c_str(), NULL);
        gCoreLibPlatformInterface.GlobalConsole->OpenRotatedLogFile(logDir, L"Extender");
    }

    gCoreLibPlatformInterface.GlobalConsole->Section("Startup");
    INFO("Script Extender v" RES_DLL_VERSION_STRING ", Unofficial Fork of Norbyte's SE. Problems: https://github.com/ArialSenki/bg3se/issues");

    if (config.DebugFlags == 0) {
        // Disabled: DF_FunctionList, DF_NodeList ,DF_LogSuccessfulFacts, DF_LogFailedFacts, DB_LogFactFailures, DF_DumpDatabases, DF_DebugFacts, DF_LogRuleFailures
        config.DebugFlags = DF_DebugTrace | DF_SuppressInitLog;
    }

    gExtender->Initialize();
}

HANDLE ExtenderMutex{ NULL };

bool ShouldInitializeExtender()
{
    if (GetModuleHandleW(L"bg3.exe") == NULL && GetModuleHandleW(L"bg3_dx11.exe") == NULL) {
        return false;
    }

    if (ExtenderMutex == NULL) {
        char mutexName[MAX_PATH];
        sprintf_s(mutexName, "BG3SE_Ext_%lu", GetCurrentProcessId());
        ExtenderMutex = CreateMutexA(NULL, TRUE, mutexName);
        // CreateMutex returns the existing mutex too: then another copy of the extender
        // (another DLL path) already runs, and initializing twice would hook everything twice
        if (ExtenderMutex != NULL && GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(ExtenderMutex);
            ExtenderMutex = NULL;
            return false;
        }
    }

    return ExtenderMutex != NULL;
}

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       LPVOID lpReserved
                     )
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        bg3se::gCoreLibPlatformInterface.ThisModule = hModule;
        gDWriteWrapper = std::make_unique<DWriteWrapper>();
        if (ShouldInitializeExtender()) {
            SetupScriptExtender(hModule);
        }
        break;

    case DLL_PROCESS_DETACH:
        if (gExtender) {
            gExtender->Shutdown();
            gExtender.reset();
        }
        gDWriteWrapper.reset();
        break;

    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        break;
    }
    return TRUE;
}

