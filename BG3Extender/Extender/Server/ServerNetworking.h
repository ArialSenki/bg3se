#pragma once

#include <Extender/Shared/ExtenderNet.h>

BEGIN_NS(esv)

class ExtenderProtocol : public net::ExtenderProtocolBase
{
public:
    static constexpr uint32_t ProtocolId = 101;

    net::ProtocolResult ProcessMsg(void* unused, net::MessageContext* unknown, net::Message* usg) override;

protected:
    void ProcessExtenderMessage(net::MessageContext& context, net::MessageWrapper& msg) override;
};

class NetworkManager : public net::BaseNetworkManager
{
public:
    void Reset();
    void Update() override;
    void OnResetExtensionState() override;

    struct PendingUserVars
    {
        struct Key
        {
            Guid Entity;
            FixedString Variable;
            bool operator==(Key const&) const = default;
        };

        struct KeyHash
        {
            size_t operator()(Key const& key) const
            {
                return HashMix(Hash(key.Entity), Hash(key.Variable));
            }
        };

        std::unordered_set<Key, KeyHash> EntityVars;
        std::unordered_set<Key, KeyHash> ModuleVars;
    };

    PendingUserVars* GetPendingUserVars(PeerId peerId);

    bool LocalPeerOnly() const;
    bool IsLocalPeer(PeerId peerId) const;
    bool CanSendExtenderMessages(PeerId peerId) const;
    std::optional<net::ProtoVersion> GetPeerVersion(PeerId peerId) const;
    void AllowExtenderMessages(PeerId peerId, net::ProtoVersion version);
    void OnClientConnectMessage(net::MessageContext* context, net::ClientConnectMessage* msg);

    void ExtendNetworking();

    net::ExtenderMessage * GetFreeMessage(UserId userId) override;
    net::ExtenderMessage * GetFreeMessage() override;
    net::ProtoVersion SharedVersion() override;
    void HandleLocalMessage(net::LocalMessage const& msg) override;
    net::GameServer* GetServer() const;

    void Send(net::ExtenderMessage * msg, UserId userId);
    void Broadcast(net::ExtenderMessage * msg, UserId excludeUserId, bool excludeLocalPeer = false);
    void BroadcastToConnectedPeers(net::ExtenderMessage* msg, UserId excludeUserId, bool excludeLocalPeer = false);

private:
    ExtenderProtocol * protocol_{ nullptr };
    // List of clients that support the extender protocol
    std::unordered_map<PeerId, net::ProtoVersion> peerVersions_;
    // Clients without the extender that were already reported in the log
    std::unordered_set<PeerId> warnedPeers_;
    // Keep only keys skipped while negotiating, never a copy of the value.
    std::unordered_map<PeerId, PendingUserVars> pendingUserVars_;
    std::unordered_set<PeerId> unsupportedPeers_;

    void WarnUnsupportedPeer(PeerId peerId);
    void TrackUserVars(PeerId peerId, net::MsgUserVars const& vars, bool sent);
};

END_NS()
