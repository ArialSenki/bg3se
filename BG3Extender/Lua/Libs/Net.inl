#include <Lua/Libs/Net.h>
#include <Extender/Shared/ExtenderNet.h>

#pragma warning(push)
#pragma warning(disable:4267)
#include <Extender/Shared/ExtenderProtocol.pb.h>
#pragma warning(pop)

/// <lua_module>Net</lua_module>
BEGIN_NS(lua::net)

NetworkRequestSystem::NetworkRequestSystem(State& state)
    : eventQueue_(state, "Network event")
{}

RequestId NetworkRequestSystem::CreateRequest(LuaDelegate<void(STDString, bool)>&& callback)
{
    auto id = nextRequestId_++;
    // Zero denotes a message without a request. Skip live IDs after wraparound.
    while (id == 0 || pendingRequests_.contains(id)) {
        id = nextRequestId_++;
    }

    pendingRequests_.emplace(id, PendingRequest{ std::move(callback), Clock::now() + RequestTimeout });
    return id;
}

void NetworkRequestSystem::HandleReply(RequestId replyId, StringView payload, bool binary)
{
    auto it = pendingRequests_.find(replyId);
    if (it != pendingRequests_.end()) {
        if (Clock::now() < it->second.Deadline) {
            eventQueue_.Call(it->second.Callback, STDString(payload), binary);
        }
        pendingRequests_.erase(it);
    } else {
        WARN("No handler found for net message request id %u", replyId);
    }
}

void NetworkRequestSystem::Update()
{
    OPTICK_EVENT();
    if (!pendingRequests_.empty()) {
        auto now = Clock::now();
        if (now >= nextSweep_) {
            nextSweep_ = now + std::chrono::seconds(1);
            std::erase_if(pendingRequests_, [now](auto const& entry) {
                return entry.second.Deadline <= now;
            });
        }
    }

    eventQueue_.Flush();
}

bg3se::net::ExtenderMessage* BuildMessage(lua_State* L, UserId userId, StringView channel, StringView payload, std::optional<Guid> moduleGuid,
    std::optional<FunctionRef> requestHandler, std::optional<RequestId> replyId, bool binary)
{
    if (payload.size() >= bg3se::net::ExtenderMessage::MaxPayloadLength) {
        OsiError("Channel " << channel << ": Tried to write net message of size " << payload.size() << ", max size is " << bg3se::net::ExtenderMessage::MaxPayloadLength);
        return nullptr;
    }

    bg3se::net::BaseNetworkManager* networkMgr;
    se_assert(GetCurrentContextType() != ContextType::None);
    if (GetCurrentContextType() == ContextType::Server) {
        networkMgr = &gExtender->GetServer().GetNetworkManager();
    } else if (GetCurrentContextType() == ContextType::Client) {
        networkMgr = &gExtender->GetClient().GetNetworkManager();
    } else {
        ERR("Tried to send net message from unknown context!");
        return nullptr;
    }

    auto msg = networkMgr->GetFreeMessage(userId);
    if (msg != nullptr) {
        auto postMsg = msg->GetMessage().mutable_post_lua();
        postMsg->set_channel_name(channel);
        postMsg->set_payload(payload);
        if (moduleGuid) {
            postMsg->set_module(moduleGuid->ToString().c_str());
        }
        if (requestHandler) {
            auto requestId = State::FromLua(L)->GetNetworkRequests().CreateRequest(LuaDelegate<void(STDString, bool)>(L, *requestHandler));
            postMsg->set_request_id(requestId);
        }
        if (replyId) {
            postMsg->set_reply_id(*replyId);
        }
        if (binary) {
            postMsg->set_serializer(bg3se::net::SerializerType::SERIALIZER_BINARY);
        } else {
            postMsg->set_serializer(bg3se::net::SerializerType::SERIALIZER_JSON);
        }
    }

    return msg;
}

bool BuildMessage(lua_State* L, bg3se::net::LocalMessage& msg, UserId userId, StringView channel, StringView payload,
    std::optional<Guid> moduleGuid, std::optional<FunctionRef> requestHandler, std::optional<RequestId> replyId, bool binary)
{
    if (payload.size() >= bg3se::net::ExtenderMessage::MaxPayloadLength) {
        OsiError("Channel " << channel << ": Tried to write net message of size " << payload.size() << ", max size is " << bg3se::net::ExtenderMessage::MaxPayloadLength);
        return false;
    }

    msg.Channel = channel;
    msg.Payload = payload;
    if (moduleGuid) {
        msg.Module = moduleGuid->ToString();
    }
    if (requestHandler) {
        auto requestId = State::FromLua(L)->GetNetworkRequests().CreateRequest(LuaDelegate<void(STDString, bool)>(L, *requestHandler));
        msg.RequestId = requestId;
    }
    if (replyId) {
        msg.ReplyId = *replyId;
    }
    msg.User = userId;
    msg.Binary = binary;
    return true;
}

END_NS()
