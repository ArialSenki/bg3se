#include "stdafx.h"
#include "Updater.h"
#include "ExtenderAPI.h"
#include <Shlwapi.h>
#include <detours.h>
#include <unordered_set>

BEGIN_SE()

std::unordered_set<void const*> gRegisteredTrampolines;

WrappableFunction<ScriptExtenderUpdater::SDLInitTag, int(Uint32)>* WrappableFunction<ScriptExtenderUpdater::SDLInitTag, int(Uint32)>::gHook;

std::wstring ScriptExtenderUpdater::GetLocalDllPath()
{
    wchar_t path[MAX_PATH];
    auto len = GetModuleFileNameW(gCoreLibPlatformInterface.ThisModule, path, (DWORD)std::size(path));
    path[len < std::size(path) ? len : std::size(path) - 1] = 0;

    auto sep = wcsrchr(path, L'\\');
    if (sep != nullptr) {
        *sep = 0;
    }

    return std::wstring(path) + L'\\' + GAME_DLL;
}

void ScriptExtenderUpdater::SetError(std::string const& message)
{
    // Without the extender nothing can show the error in game, so it is always critical.
    showError_ = true;
    criticalError_ = true;
    errorMessage_ = message;
    ERR("%s", message.c_str());
}

bool ScriptExtenderUpdater::LoadExtender()
{
    auto dllPath = GetLocalDllPath();
    auto pathUtf8 = ToStdUTF8(dllPath);
    if (!PathFileExistsW(dllPath.c_str())) {
        SetError(std::string("BG3ScriptExtender.dll was not found next to DWrite.dll:\r\n")
            + pathUtf8
            + "\r\nReinstall the Script Extender (both DLLs go in the game's bin folder).");
        return false;
    }

    auto version = GetModuleVersion(dllPath);
    INFO("Loading extender DLL: %s (version %s)", pathUtf8.c_str(),
        version ? version->ToString().c_str() : "unknown");

    HMODULE handle = LoadLibraryExW(dllPath.c_str(), NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (handle == NULL) {
        auto errc = GetLastError();
        SetError(std::string("Failed to load the Script Extender library:\r\n")
            + pathUtf8
            + "\r\nLoadLibrary() returned error code " + std::to_string(errc) + ".");
        return false;
    }

    INFO("Extender DLL loaded");

    std::vector<std::pair<LoadCompletionCallbackProc*, void*>> callbacks;
    {
        std::lock_guard _(callbackLock_);
        extenderModule_ = handle;
        callbacks.swap(completionCallbacks_);
    }

    for (auto const& [callback, userData] : callbacks) {
        callback(handle, userData);
    }

    return true;
}

void ScriptExtenderUpdater::AddCompletionCallback(LoadCompletionCallbackProc* callback, void* userData)
{
    if (callback == nullptr) return;

    HMODULE loaded;
    {
        std::lock_guard _(callbackLock_);
        loaded = extenderModule_;
        if (loaded == NULL) {
            completionCallbacks_.push_back({ callback, userData });
            return;
        }
    }

    callback(loaded, userData);
}

HMODULE ScriptExtenderUpdater::GetLoadedExtenderModule()
{
    std::lock_guard _(callbackLock_);
    return extenderModule_;
}

void ScriptExtenderUpdater::Run()
{
    LoadExtender();

    if (showError_
        // Allow passing non-critical errors to SE for ingame display
        && (criticalError_ || !(apiCapabilities_ & CapErrorReporting)))
    {
        gGameHelpers->ShowError(errorMessage_.c_str(), !criticalError_);
    }
}

void ScriptExtenderUpdater::InitLogFile()
{
    // Keep a log of every start (and the previous one), so load errors can be checked
    // without enabling the debug console.
    auto const& cacheDir = config_.CachePath;
    if (cacheDir.empty()) return;
    if (!PathFileExistsW(cacheDir.c_str())) {
        CreateDirectoryW(cacheDir.c_str(), NULL);
    }

    gCoreLibPlatformInterface.GlobalConsole->OpenRotatedLogFile(cacheDir, L"Updater");

    SYSTEMTIME now;
    GetLocalTime(&now);
    INFO("Script Extender loader started %04d-%02d-%02d %02d:%02d:%02d, game version %d.%d.%d.%d",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
        gameVersion_.Major, gameVersion_.Minor, gameVersion_.Revision, gameVersion_.Build);

    auto configPath = exeDir_ + L"\\" UPDATER_CONFIG_FILE;
    INFO("Config file %s: %s",
        ToStdUTF8(configPath).c_str(),
        PathFileExistsW(configPath.c_str()) ? "found" : "none, using the defaults");
}

void ScriptExtenderUpdater::InitConsole()
{
    InitLogFile();
    if (!config_.Debug) return;

    gCoreLibPlatformInterface.GlobalConsole->Create();
    gCoreLibPlatformInterface.GlobalConsole->EnableOutput(true);
    SetConsoleTitleW(L"BG3 Script Extender Debug Console");
}

void ScriptExtenderUpdater::Initialize()
{
    UpdateExeDir();
    LoadConfig();
    LoadGameVersion();
    HookSDL();
}

void ScriptExtenderUpdater::UpdateExeDir()
{
    HMODULE hGameModule = GetExeHandle();
    if (hGameModule != NULL) {
        exeDir_.resize(MAX_PATH);
        DWORD modulePathSize = GetModuleFileNameW(hGameModule, exeDir_.data(), (DWORD)exeDir_.size());
        exeDir_.resize(modulePathSize);
        auto sep = exeDir_.find_last_of(L'\\');
        if (sep != std::string::npos) {
            exeDir_ = exeDir_.substr(0, sep);
        }
    }
}

// Read the config file again once the game has started. During process initialization a mod
// manager's virtual file system may not be active yet, so a ScriptExtenderUpdaterConfig.json
// shipped in a mod's bin folder isn't visible when DllMain runs.
void ScriptExtenderUpdater::ReloadConfig()
{
    LoadConfig();
}

void ScriptExtenderUpdater::LoadConfig()
{
    std::wstring configPath;
    if (!exeDir_.empty()) {
        configPath = exeDir_ + L"\\" UPDATER_CONFIG_FILE;
    } else {
        configPath = UPDATER_CONFIG_FILE;
    }

    LoadConfigFile(configPath, config_);

#if defined(HAS_DEBUG_LOGGING)
    // Enable debug logging if shift is down when the game is launched
    if (GetAsyncKeyState(VK_SHIFT) < 0) {
        config_.Debug = true;
    }
#endif
}

void ScriptExtenderUpdater::LoadGameVersion()
{
    auto version = GetGameVersion();
    if (!version && !exeDir_.empty()) {
        auto exePath = exeDir_;
        exePath += L"\\bg3.exe";
        version = GetModuleVersion(exePath);
    }

    if (version) {
        gameVersion_ = *version;
    }
}

void ScriptExtenderUpdater::HookSDL()
{
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    SDLInitHook.Wrap(ResolveFunctionTrampoline(&SDL_Init));
    DetourTransactionCommit();
    SDLInitHook.SetPostHook(&ScriptExtenderUpdater::OnSDLInit, this);
}

void ScriptExtenderUpdater::UnhookSDL()
{
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    SDLInitHook.Unwrap();
    DetourTransactionCommit();
}

void ScriptExtenderUpdater::OnSDLInit(Uint32, int)
{
    SignalGameStarted();

    // Hold the game's main thread right after SDL_Init until the extender DLL is loaded,
    // so the extender is always in place before the game goes on with its start-up.
    while (needsClientSuspend_) {
        Sleep(10);
    }

    UnhookSDL();
}

std::unique_ptr<ScriptExtenderUpdater> gUpdater;

DWORD WINAPI UpdaterThread(LPVOID param)
{
    WaitForGameStarted();
    gUpdater->ReloadConfig();
    gUpdater->InitConsole();
    gUpdater->Run();
    gUpdater->RequestClientSuspend(false);
    DEBUG("Extender loader thread exiting");
    return 0;
}

void StartUpdaterThread()
{
    InitGameStartedEvent();
    gGameHelpers = std::make_unique<GameHelpers>();

    gUpdater = std::make_unique<ScriptExtenderUpdater>();
    gUpdater->Initialize();
    gUpdater->RequestClientSuspend(true);
    auto thread = CreateThread(NULL, 0, &UpdaterThread, NULL, 0, NULL);
    if (thread != NULL) {
        CloseHandle(thread);
    } else {
        // Nobody would release the game's main thread held in OnSDLInit
        gUpdater->RequestClientSuspend(false);
    }
}


END_SE()
