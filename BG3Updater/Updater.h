#pragma once

#include "stdafx.h"
#include "Config.h"
#include <CoreLib/Wrappers.h>
#include <SDL.h>

BEGIN_SE()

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
