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

extern std::unique_ptr<GameHelpers> gGameHelpers;

END_SE()
