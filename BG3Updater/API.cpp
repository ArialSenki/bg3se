#include "stdafx.h"
#include "Updater.h"
#include "ExtenderAPI.h"

// Loader API called by BG3ScriptExtender.dll (see BG3Extender/Extender/Shared/UpdaterAPI.inl):
// it only reads the load error and reports that it can show errors in game.

extern "C"
{

bg3se::UpdaterAPIVersion SEUpdaterGetVersion()
{
    return bg3se::UpdaterAPIVersion::VerInitialAPI;
}

void SEUpdaterGetError(char* buf, uint32_t* length)
{
    if (!bg3se::gUpdater) {
        *length = 0;
        return;
    }

    auto const& message = bg3se::gUpdater->GetErrorMessage();
    *length = (uint32_t)message.size();
    if (buf != nullptr) {
        std::copy(message.begin(), message.end(), buf);
    }
}

uint32_t SEUpdaterGetErrorFlags()
{
    if (!bg3se::gUpdater) return 0;

    return (bg3se::gUpdater->ShowError() ? bg3se::ErrShowError : 0)
        | (bg3se::gUpdater->IsCriticalError() ? bg3se::ErrIsCritical : 0);
}

void SEUpdaterSetCapabilities(uint32_t capabilities)
{
    if (bg3se::gUpdater) {
        bg3se::gUpdater->SetAPICapabilities(capabilities);
    }
}

// For native mods (same exports and ordinals as upstream's loader)
HMODULE SEUpdaterGetModule()
{
    return bg3se::gUpdater ? bg3se::gUpdater->GetLoadedExtenderModule() : NULL;
}

void SEUpdaterNotifyWhenLoaded(bg3se::LoadCompletionCallbackProc* callback, void* userData)
{
    if (bg3se::gUpdater) {
        bg3se::gUpdater->AddCompletionCallback(callback, userData);
    }
}

}
