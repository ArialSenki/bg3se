#include "stdafx.h"
#include "Updater.h"
#include "ExtenderAPI.h"
#include <Shlwapi.h>
#include <ShlObj.h>
#include <detours.h>
#include <unordered_set>
#include "GraphicsStartup.inl"

BEGIN_SE()

std::unordered_set<void const*> gRegisteredTrampolines;

WrappableFunction<ScriptExtenderUpdater::SDLInitTag, int(Uint32)>* WrappableFunction<ScriptExtenderUpdater::SDLInitTag, int(Uint32)>::gHook;

WrappableFunction<ScriptExtenderUpdater::SDLPollTag, int(SDL_Event*)>* WrappableFunction<ScriptExtenderUpdater::SDLPollTag, int(SDL_Event*)>::gHook;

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

// Vulkan may normalize the refresh rate before the extender can update
// the game's profile root. Only cover that startup interval and file.
namespace {
    std::wstring defaultGraphics, profileGraphics;
    std::atomic<bool> redirectEnabled{ false };
    auto openFile = &CreateFileW;

    HANDLE WINAPI OpenGraphicsFile(LPCWSTR path, DWORD access, DWORD share,
        LPSECURITY_ATTRIBUTES security, DWORD creation, DWORD flags, HANDLE templ)
    {
        if (path && redirectEnabled.load()) {
            auto candidate = wcsncmp(path, L"\\\\?\\", 4) == 0 ? path + 4 : path;
            size_t i = 0;
            for (; i < defaultGraphics.size(); ++i) {
                auto c = candidate[i];
                if (!c || (c != defaultGraphics[i] && !(c == L'/' && defaultGraphics[i] == L'\\')
                    && towlower(c) != towlower(defaultGraphics[i]))) break;
            }
            if (i == defaultGraphics.size() && !candidate[i]) {
                path = profileGraphics.c_str();
            }
        }
        return openFile(path, access, share, security, creation, flags, templ);
    }
}

// DWrite is a static import of both game executables. Reject the load
// before installing any other hooks if the profile cannot be isolated.
static bool ProtectGraphicsProfile(std::wstring const& exeDir)
{
    auto profile = GetGraphicsProfile(exeDir);
    if (profile.empty() || _wcsicmp(profile.c_str(), L"Baldur's Gate 3") == 0) return true;

    wchar_t local[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local))) return false;
    auto base = std::wstring(local) + L"\\Larian Studios\\";
    auto dir = base + profile;
    if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    auto attributes = GetFileAttributesW(dir.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)
        || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;

    defaultGraphics = base + L"Baldur's Gate 3\\graphicSettings.lsx";
    profileGraphics = dir + L"\\graphicSettings.lsx";
    auto file = GetFileAttributesW(profileGraphics.c_str());
    if (file == INVALID_FILE_ATTRIBUTES) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
    } else if (file & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) {
        return false;
    }

    redirectEnabled.store(true);
    if (StartupTransaction([] { return DetourAttach(&(PVOID&)openFile, OpenGraphicsFile) == NO_ERROR; })) return true;
    redirectEnabled.store(false);
    return false;
}

bool ScriptExtenderUpdater::Initialize()
{
    UpdateExeDir();
    LoadConfig();
    LoadGameVersion();
    if (!ProtectGraphicsProfile(exeDir_)) {
        InitLogFile();
        SetError("CustomProfile graphics redirection failed. Startup cancelled to protect the default profile.");
        return false;
    }
    HookSDL();
    return true;
}

void ScriptExtenderUpdater::HookSDL()
{
    if (!AttachStartupHooks([&] {
        SDLInitHook.Wrap(ResolveFunctionTrampoline(&SDL_Init));
        SDLInitHook.SetPrePostHook(&ScriptExtenderUpdater::BeforeSDLInit, &ScriptExtenderUpdater::OnSDLInit, this);
        // A loader installed after SDL_Init still sees the window event loop.
        SDLPollHook.Wrap(ResolveFunctionTrampoline(&SDL_PollEvent));
        SDLPollHook.SetPostHook(&ScriptExtenderUpdater::OnSDLPoll, this);
    }, SDLInitHook, SDLPollHook)) {
        OutputDebugStringA("BG3Updater: SDL hooks unavailable. Extender startup disabled.\n");
        return;
    }
    if (SDL_WasInit(SDL_INIT_VIDEO)) graphicsStartup.Arm(false);
}

bool ScriptExtenderUpdater::UnhookSDL()
{
    return DetachStartupHooks(SDLInitHook, SDLPollHook);
}

DWORD WINAPI UpdaterThread(LPVOID param);

void ScriptExtenderUpdater::BeforeSDLInit(Uint32)
{
    graphicsStartup.Arm(true);
}

void ScriptExtenderUpdater::OnSDLInit(Uint32, int)
{
    StartLoader();
}

void ScriptExtenderUpdater::OnSDLPoll(SDL_Event*, int)
{
    if (SDL_WasInit(SDL_INIT_VIDEO) != 0) {
        StartLoader();
    }
}

void ScriptExtenderUpdater::StartLoader()
{
    // Both callbacks run after CRT startup. Remove our hooks before the
    // extender installs its own SDL_PollEvent handler.
    if (loaderStarted_.exchange(true)) return;
    if (!graphicsStartup.Stop() || !UnhookSDL()) {
        // Leave live hooks intact and retry on the next SDL event.
        loaderStarted_.store(false);
        return;
    }

    RequestClientSuspend(true);
    auto thread = CreateThread(NULL, 0, &UpdaterThread, NULL, 0, NULL);
    if (thread != NULL) {
        CloseHandle(thread);
    } else {
        DEBUG("Failed to start loader thread; error code %d", GetLastError());
        RequestClientSuspend(false);
    }

    // Keep the game thread here until the extender has finished initializing.
    while (needsClientSuspend_) {
        Sleep(10);
    }
    if (GetLoadedExtenderModule() && redirectEnabled.exchange(false)) {
        // A failed detach leaves a pass-through hook.
        StartupTransaction([] { return DetourDetach(&(PVOID&)openFile, OpenGraphicsFile) == NO_ERROR; });
    }
    graphicsStartup.Finish();
}

std::unique_ptr<ScriptExtenderUpdater> gUpdater;

DWORD WINAPI UpdaterThread(LPVOID param)
{
    gUpdater->ReloadConfig();
    gUpdater->InitConsole();
    gUpdater->Run();
    gUpdater->RequestClientSuspend(false);
    DEBUG("Extender loader thread exiting");
    return 0;
}

bool InitializeUpdater()
{
    gGameHelpers = std::make_unique<GameHelpers>();
    gUpdater = std::make_unique<ScriptExtenderUpdater>();
    return gUpdater->Initialize();
}

END_SE()
