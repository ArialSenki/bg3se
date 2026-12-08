#pragma once

#include "stdafx.h"
#include "Config.h"
#include <CoreLib/Wrappers.h>
#include <SDL.h>

BEGIN_SE()

// Called on the loader thread once BG3ScriptExtender.dll is loaded, before the game is released
// from SDL_Init (native mods use it to hook the extender before it starts; same API as upstream).
using LoadCompletionCallbackProc = void (HMODULE, void*);

// Loads BG3ScriptExtender.dll from the folder of DWrite.dll. There is no update server.
class ScriptExtenderUpdater
{
public:
    bool ShowError() const
    {
        return showError_;
    }

    bool IsCriticalError() const
    {
        return criticalError_;
    }

    std::string const& GetErrorMessage() const
    {
        return errorMessage_;
    }

    void RequestClientSuspend(bool suspend)
    {
        needsClientSuspend_ = suspend;
    }

    void SetAPICapabilities(uint32_t capabilities)
    {
        apiCapabilities_ = capabilities;
    }

    void AddCompletionCallback(LoadCompletionCallbackProc* callback, void* userData);
    HMODULE GetLoadedExtenderModule();

    void Initialize();
    void ReloadConfig();
    void InitConsole();
    void Run();

    enum class SDLInitTag {};

private:
    VersionNumber gameVersion_;
    UpdaterConfig config_;
    std::wstring exeDir_;
    uint32_t apiCapabilities_{ 0 };

    std::string errorMessage_;
    bool showError_{ false };
    bool criticalError_{ false };
    volatile bool needsClientSuspend_{ false };

    std::mutex callbackLock_;
    HMODULE extenderModule_{ NULL };
    std::vector<std::pair<LoadCompletionCallbackProc*, void*>> completionCallbacks_;

    WrappableFunction<SDLInitTag, int (Uint32)> SDLInitHook;

    void InitLogFile();
    void UpdateExeDir();
    void LoadConfig();
    void LoadGameVersion();
    void HookSDL();
    void UnhookSDL();
    void OnSDLInit(Uint32, int);
    void SetError(std::string const& message);
    bool LoadExtender();
    std::wstring GetLocalDllPath();
};

void StartUpdaterThread();

extern std::unique_ptr<ScriptExtenderUpdater> gUpdater;

END_SE()
