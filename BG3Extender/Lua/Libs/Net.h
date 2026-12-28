#pragma once

#include <chrono>
#include <map>

/// <lua_module>Net</lua_module>
BEGIN_NS(lua::net)

using RequestId = uint32_t;

class NetworkRequestSystem
{
public:
    NetworkRequestSystem(State& state);
    RequestId CreateRequest(LuaDelegate<void(STDString, bool)>&& callback);
    void HandleReply(RequestId replyId, StringView payload, bool binary);
    void Update();

private:
    using Clock = std::chrono::steady_clock;
    static constexpr auto RequestTimeout = std::chrono::minutes(10);
    struct PendingRequest
    {
        LuaDelegate<void(STDString, bool)> Callback;
        Clock::time_point Deadline;
    };

    std::map<RequestId, PendingRequest> pendingRequests_;
    Clock::time_point nextSweep_{};
    DeferredLuaDelegateQueue eventQueue_;
    RequestId nextRequestId_{ 1 };
};

END_NS()
