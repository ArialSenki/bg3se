#include <GameDefinitions/Components/Camera.h>

BEGIN_NS(ecl)

CameraGlobalSwitches* GameCameraBehavior::GetCameraDefinition() const
{
    auto getter = GetStaticSymbols().ecl__GameCameraBehavior__GetCameraDefinition;
    if (!getter) return nullptr;

    // The mapping is a short, generic byte pattern. The getter is a leaf function without unwind data,
    // so don't call it if the match landed in the middle of another (non-leaf) function.
    static bool const isPlausibleStart = [getter] {
        DWORD64 imageBase;
        auto function = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(getter), &imageBase, nullptr);
        return !function || imageBase + function->BeginAddress == reinterpret_cast<DWORD64>(getter);
    }();
    return isPlausibleStart ? getter(this) : nullptr;
}

END_NS()
