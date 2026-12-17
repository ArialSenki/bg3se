#pragma once

// Startup-only state, exchanged between matching loader and extender builds.
// Vulkan handles are borrowed. A DXGI reference is transferred to the caller.
struct GraphicsStartupState
{
    void* instance{};
    void* physical{};
    void* device{};
    void* chain{};
    unsigned width{}, height{}, format{}, layers{};
    void* dxgiChain{};
    void* dxgiFactory{};
};

inline GraphicsStartupState TakeGraphicsStartupState()
{
    GraphicsStartupState state{};
    auto loader = GetModuleHandleW(L"DWrite.dll");
    if (loader) {
        using TakeProc = void(GraphicsStartupState*, size_t);
        auto take = reinterpret_cast<TakeProc*>(GetProcAddress(loader, "SEUpdaterTakeGraphicsStartup"));
        if (take) take(&state, sizeof(state));
    }
    return state;
}
