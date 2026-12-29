#include <Extender/Server/ServerNetworking.h>
#include <Extender/ScriptExtender.h>
#include <Extender/Server/ExtensionStateServer.h>

BEGIN_NS(esv)

net::ProtocolResult ExtenderProtocol::ProcessMsg(void* unused, net::MessageContext* context, net::Message* msg)
{
    auto base = ExtenderProtocolBase::ProcessMsg(unused, context, msg);
    if (base == net::ProtocolResult::Unhandled && msg->MsgId == NetMessage::NETMSG_CLIENT_CONNECT) {
        gExtender->GetServer().GetNetworkManager().OnClientConnectMessage(context, (net::ClientConnectMessage*)msg);
    }

    return base;
}

void ExtenderProtocol::ProcessExtenderMessage(net::MessageContext& context, net::MessageWrapper & msg)
{
    switch (msg.msg_case()) {
    case net::MessageWrapper::kPostLua:
    {
        if (gExtender->GetServer().HasExtensionState()) {
            auto& postMsg = msg.post_lua();
            esv::LuaServerPin pin(esv::ExtensionState::Get());
            if (pin) {
                pin->OnNetMessageReceived(postMsg.channel_name(), postMsg.payload(), postMsg.module(), 
                    postMsg.request_id(), postMsg.reply_id(), context.UserID,
                    postMsg.serializer() == net::SerializerType::SERIALIZER_BINARY);
            }
        }
        break;
    }

    case net::MessageWrapper::kC2SExtenderHello:
    {
        auto const& hello = msg.c2s_extender_hello();
        DEBUG("Got extender support notification from user %d (version %d)", context.UserID.Id, hello.version());
        gExtender->GetServer().GetNetworkManager().AllowExtenderMessages(context.UserID.GetPeerId(), (net::ProtoVersion)hello.version());
        break;
    }

    case net::MessageWrapper::kUserVars:
    {
        SyncUserVars(msg.user_vars());
        break;
    }

    default:
        OsiErrorS("Unknown extension message type received!");
    }
}

void NetworkManager::Reset()
{
    peerVersions_.clear();
    warnedPeers_.clear();
    pendingUserVars_.clear();
    unsupportedPeers_.clear();
}

void NetworkManager::OnResetExtensionState()
{
    net::BaseNetworkManager::OnResetExtensionState();
    pendingUserVars_.clear();
}

void NetworkManager::Update()
{
    auto server = GetServer();
    if (server) {
        auto disconnected = [server](PeerId id) {
            return server->ConnectedPeerIds.find(id) == server->ConnectedPeerIds.end();
        };
        std::erase_if(pendingUserVars_, [&](auto const& entry) {
            return (entry.second.EntityVars.empty() && entry.second.ModuleVars.empty())
                || disconnected(entry.first);
        });
        std::erase_if(peerVersions_, [&](auto const& entry) { return disconnected(entry.first); });
        std::erase_if(warnedPeers_, disconnected);
        std::erase_if(unsupportedPeers_, disconnected);
    }

    net::BaseNetworkManager::Update();
}

bool NetworkManager::LocalPeerOnly() const
{
    auto server = GetServer();
    return server != nullptr
        && server->ActivePeerIds.size() == 1
        && server->ActivePeerIds[0] == (PeerId)server->LocalPeerId;
}

// The local (host) peer is usually 1, but not always (e.g. no platform login)
bool NetworkManager::IsLocalPeer(PeerId peerId) const
{
    auto server = GetServer();
    return server != nullptr && peerId == (PeerId)server->LocalPeerId;
}

bool NetworkManager::CanSendExtenderMessages(PeerId peerId) const
{
    return peerVersions_.find(peerId) != peerVersions_.end();
}

std::optional<net::ProtoVersion> NetworkManager::GetPeerVersion(PeerId peerId) const
{
    auto it = peerVersions_.find(peerId);
    if (it != peerVersions_.end()) {
        return it->second;
    } else {
        return {};
    }
}

void NetworkManager::AllowExtenderMessages(PeerId peerId, net::ProtoVersion version)
{
    peerVersions_.insert_or_assign(peerId, version);
    warnedPeers_.erase(peerId);
}

void NetworkManager::WarnUnsupportedPeer(PeerId peerId)
{
    // Variables are broadcast every tick, so only warn once per player
    if (warnedPeers_.insert(peerId).second) {
        WARN("Not broadcasting messages to peer %d as it does not understand extender protocol!", peerId);
    }
}


void NetworkManager::OnClientConnectMessage(net::MessageContext* context, net::ClientConnectMessage* msg)
{
    // A peer ID can be reused before the next network update.
    auto peerId = context->UserID.GetPeerId();
    peerVersions_.erase(peerId);
    warnedPeers_.erase(peerId);
    pendingUserVars_.erase(peerId);
    if (!msg->Build.contains(" Extender")) {
        unsupportedPeers_.insert(peerId);
        DEBUG("No extender trailer found in ClientConnect message");
    } else if (!msg->Build.contains(" Extender_0")) {
        unsupportedPeers_.insert(peerId);
        WARN("Extender signature incorrect in ClientConnect message");
    } else {
        unsupportedPeers_.erase(peerId);
        DEBUG("Sending ExtenderHello to client");
        ExtendNetworking();
        auto helloMsg = GetFreeMessage();
        if (helloMsg != nullptr) {
            auto hello = helloMsg->GetMessage().mutable_c2s_extender_hello();
            hello->set_version((uint32_t)net::ProtoVersion::Current);
            GetServer()->SendMessageSinglePeer((TPeerId)context->UserID.GetPeerId(), helloMsg);
        } else {
            OsiErrorS("Could not get free message!");
        }
    }
}

void NetworkManager::ExtendNetworking()
{
    auto server = GetServer();
    if (server == nullptr) return;

    if (server->NetMessageFactory->MessagePools.size() > (unsigned)net::ExtenderMessage::MessageId) {
        return;
    }

    protocol_ = new ExtenderProtocol();
    server->ProtocolList.insert_at(0, protocol_);
    server->ProtocolMap.set(ExtenderProtocol::ProtocolId, protocol_);

    auto extenderMsg = new net::ExtenderMessage();
    server->NetMessageFactory->Register((uint32_t)net::ExtenderMessage::MessageId, extenderMsg);
    gExtender->GetHooks().HookNetworkMessages(server->NetMessageFactory);
    DEBUG("Registered custom server network protocol");
}

net::GameServer * NetworkManager::GetServer() const
{
    auto server = GetStaticSymbols().esv__EoCServer;
    if (server != nullptr && *server != nullptr) {
        return (*server)->GameServer;
    } else {
        return nullptr;
    }
}

net::ExtenderMessage * NetworkManager::GetFreeMessage(UserId userId)
{
    if (userId && !CanSendExtenderMessages(userId.GetPeerId())) {
        ERR("Attempted to send message to user %d that does not understand extender protocol!", userId.Id);
        return nullptr;
    }

    return GetFreeMessage();
}

net::ExtenderMessage * NetworkManager::GetFreeMessage()
{
    auto server = GetServer();
    if (server != nullptr) {
        return (net::ExtenderMessage*)server->NetMessageFactory->GetFreeMessage((uint32_t)net::ExtenderMessage::MessageId);
    } else {
        return nullptr;
    }
}

net::ProtoVersion NetworkManager::SharedVersion()
{
    auto ver{ net::ProtoVersion::Current };
    for (auto const& peer : peerVersions_) {
        ver = std::min(ver, peer.second);
    }

    return ver;
}

void NetworkManager::HandleLocalMessage(net::LocalMessage const& msg)
{
    esv::LuaServerPin pin(esv::ExtensionState::Get());
    if (pin) {
        pin->OnNetMessageReceived(msg.Channel, msg.Payload, msg.Module, msg.RequestId, msg.ReplyId, msg.User, msg.Binary);
    }
}

void NetworkManager::Send(net::ExtenderMessage * msg, UserId userId)
{
    auto server = GetServer();
    if (server != nullptr) {
        if (CanSendExtenderMessages(userId.GetPeerId())) {
            server->SendMessageSinglePeer((TPeerId)userId.GetPeerId(), msg);
        } else {
            ERR("Not sending unicast message to peer %d as it does not understand extender protocol!", userId.GetPeerId());
        }
    }
}

void NetworkManager::Broadcast(net::ExtenderMessage * msg, UserId excludeUserId, bool excludeLocalPeer)
{
    auto server = GetServer();
    if (server == nullptr) return;

    Array<PeerId> peerIds;
    for (auto peerId : server->ActivePeerIds) {
        if (CanSendExtenderMessages(peerId)) {
            if (peerId != (PeerId)server->LocalPeerId || !excludeLocalPeer) {
                peerIds.push_back(peerId);
            }
        } else {
            WarnUnsupportedPeer(peerId);
        }
    }

    server->SendMessageMultiPeerMoveIds(peerIds, msg, (TPeerId)excludeUserId.GetPeerId());
}

NetworkManager::PendingUserVars* NetworkManager::GetPendingUserVars(PeerId peerId)
{
    auto it = pendingUserVars_.find(peerId);
    return it != pendingUserVars_.end() ? &it->second : nullptr;
}

void NetworkManager::TrackUserVars(PeerId peerId, net::MsgUserVars const& vars, bool sent)
{
    auto pending = GetPendingUserVars(peerId);
    if (!pending) {
        if (sent || unsupportedPeers_.contains(peerId)) return;
        pending = &pendingUserVars_[peerId];
    }

    for (auto const& var : vars.vars()) {
        auto& keys = var.type() == net::MODULE_VAR ? pending->ModuleVars : pending->EntityVars;
        PendingUserVars::Key key{ Guid{{ var.uuid1(), var.uuid2() }}, FixedString(var.key()) };
        if (sent) {
            // A normal broadcast after Hello supersedes a pending replay.
            keys.erase(key);
        } else {
            keys.insert(std::move(key));
        }
    }
}

void NetworkManager::BroadcastToConnectedPeers(net::ExtenderMessage* msg, UserId excludeUserId, bool excludeLocalPeer)
{
    auto server = GetServer();
    if (server == nullptr) return;

    Array<PeerId> peerIds;
    for (auto peerId : server->ConnectedPeerIds) {
        if (peerId == excludeUserId.GetPeerId() || (excludeLocalPeer && peerId == server->LocalPeerId)) continue;
        auto ready = CanSendExtenderMessages(peerId);
        if (msg->GetMessage().has_user_vars()) {
            TrackUserVars(peerId, msg->GetMessage().user_vars(), ready);
        }
        if (ready) {
            peerIds.push_back(peerId);
        } else {
            WarnUnsupportedPeer(peerId);
        }
    }

    server->SendMessageMultiPeerMoveIds(peerIds, msg, (TPeerId)excludeUserId.GetPeerId());
}

END_NS()
