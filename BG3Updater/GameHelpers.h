#pragma once

#include "GameVersion.h"

#if defined(_DEBUG)
#define HAS_DEBUG_LOGGING
#endif

BEGIN_SE()

class GameHelpers
{
public:
    GameHelpers();
    ~GameHelpers();

    void ShowError(std::string_view msg, bool isWarning);

private:
    std::string errorMsg_;
    bool isWarning_;

    static DWORD WINAPI ShowErrorThreadMain(LPVOID param);
};

HMODULE GetExeHandle();
bool ShouldLoad();
std::optional<VersionNumber> GetGameVersion();
std::optional<VersionNumber> GetModuleVersion(std::wstring_view path);

// The loader thread must not start its work before the game's CRT is initialized.
// Any thread that exits before that point (our own, threads of the extender DLL) runs the game
// executable's TLS callback, which enters _Tss_mutex; that critical section is only initialized
// by the executable's CRT startup, so the exit crashes in ntdll (the loader swallows it, but
// Windows Error Reporting is started). It happens when something delays the game's entry point
// (Native Mod Loader, usvfs).
void InitGameStartedEvent();
void SignalGameStarted();
void WaitForGameStarted();

extern std::unique_ptr<GameHelpers> gGameHelpers;

END_SE()
