#include <Extender/Shared/UserVariables.h>
#include <GameDefinitions/Components/Components.h>
#include <Lua/Libs/Json.h>

#define USER_VAR_DBG(msg, ...)
//#define USER_VAR_DBG(msg, ...) DEBUG(msg, __VA_ARGS__)

BEGIN_SE()

void UserVariable::SavegameVisit(ObjectVisitor* visitor)
{
    if (visitor->IsReading()) {
        uint8_t type;
        visitor->VisitUInt8(GFS.strType, type, (uint8_t)UserVariableType::Null);
        Type = (UserVariableType)type;

        switch (Type) {
        case UserVariableType::Boolean:
        {
            bool value{ false };
            visitor->VisitBool(GFS.strValue, value, false);
            Value = value;
            break;
        }
        case UserVariableType::Int64:
        {
            int64_t value{ 0 };
            visitor->VisitInt64(GFS.strValue, value, 0ll);
            Value = value;
            break;
        }
        case UserVariableType::Double:
        {
            double value{ 0.0 };
            visitor->VisitDouble(GFS.strValue, value, 0.0);
            Value = value;
            break;
        }
        case UserVariableType::String:
        {
            FixedString value;
            visitor->VisitFixedString(GFS.strValue, value, GFS.strEmpty);
            Value = value;
            break;
        }
        case UserVariableType::Composite:
        {
            STDString value;
            visitor->VisitSTDString(GFS.strValue, value, STDString{});
            Value = std::move(value);
            break;
        }
        case UserVariableType::CompositeBinary:
        {
            ScratchBuffer value;
            visitor->VisitBuffer(GFS.strValue, value);
            Value = STDString((char const*)value.Buffer.Buffer, (uint32_t)value.Size);
            break;
        }
        }
    } else {
        auto type = (uint8_t)Type;
        visitor->VisitUInt8(GFS.strType, type, (uint8_t)UserVariableType::Null);
        switch (Type) {
        case UserVariableType::Boolean:
        {
            auto value = std::get<bool>(Value);
            visitor->VisitBool(GFS.strValue, value, false);
            break;
        }
        case UserVariableType::Int64:
        {
            auto value = std::get<int64_t>(Value);
            visitor->VisitInt64(GFS.strValue, value, 0ll);
            break;
        }
        case UserVariableType::Double:
        {
            auto value = std::get<double>(Value);
            visitor->VisitDouble(GFS.strValue, value, 0.0);
            break;
        }
        case UserVariableType::String:
        {
            auto& value = std::get<FixedString>(Value);
            visitor->VisitFixedString(GFS.strValue, value, GFS.strEmpty);
            break;
        }
        case UserVariableType::Composite:
        {
            auto& value = std::get<STDString>(Value);
            visitor->VisitSTDString(GFS.strValue, value, STDString{});
            break;
        }
        case UserVariableType::CompositeBinary:
        {
            auto& value = std::get<STDString>(Value);
            ScratchBuffer scratch(std::span(value.data(), value.size()));
            visitor->VisitBuffer(GFS.strValue, scratch);
            break;
        }
        }
    }
}

void UserVariable::ToNetMessage(net::UserVar& var) const
{
    switch (Type) {
    case UserVariableType::Null:
        break;

    case UserVariableType::Boolean:
        var.set_boolval(std::get<bool>(Value));
        break;

    case UserVariableType::Int64:
        var.set_intval(std::get<int64_t>(Value));
        break;

    case UserVariableType::Double:
        var.set_dblval(std::get<double>(Value));
        break;

    case UserVariableType::String:
        var.set_strval(std::get<FixedString>(Value).GetString());
        break;

    case UserVariableType::Composite:
    {
        auto const& s = std::get<STDString>(Value);
        var.set_luaval(s);
        break;
    }

    case UserVariableType::CompositeBinary:
    {
        auto const& s = std::get<STDString>(Value);
        var.set_binaryval(s);
        break;
    }
    }
}

void UserVariable::FromNetMessage(net::UserVar const& var)
{
    switch (var.val_case()) {
    case net::UserVar::kBoolval:
        Type = UserVariableType::Boolean;
        Value = var.boolval();
        break;
        
    case net::UserVar::kIntval:
        Type = UserVariableType::Int64;
        Value = var.intval();
        break;

    case net::UserVar::kDblval:
        Type = UserVariableType::Double;
        Value = var.dblval();
        break;

    case net::UserVar::kStrval:
        Type = UserVariableType::String;
        Value = FixedString(var.strval());
        break;

    case net::UserVar::kLuaval:
        Type = UserVariableType::Composite;
        Value = STDString(var.luaval());
        break;

    case net::UserVar::kBinaryval:
        Type = UserVariableType::CompositeBinary;
        Value = STDString(var.binaryval().data(), (uint32_t)var.binaryval().size());
        break;

    case net::UserVar::VAL_NOT_SET:
    default:
        Type = UserVariableType::Null;
        break;
    }
}


size_t UserVariable::Budget() const
{
    // Two varint UUID halves, type, field tags and length prefixes.
    size_t budget = EstimatedOverhead;
    switch (Type) {
    case UserVariableType::Null: budget += 0; break;
    case UserVariableType::Boolean: budget += 1; break;
    case UserVariableType::Int64: budget += 8; break;
    case UserVariableType::Double: budget += 8; break;
    case UserVariableType::String: budget += std::get<FixedString>(Value).GetLength(); break;
    case UserVariableType::Composite:
    case UserVariableType::CompositeBinary:
        budget += std::get<STDString>(Value).size(); break;
    }

    return budget;
}


bool UserVariablePrototype::NeedsRebroadcast(ContextType context) const
{
    if (
        // There is no server->client->server broadcast functionality, 
        // only client->server->client messages can be resynced
        context == ContextType::Server
        // Ensure that clients actually need to see this variable
        && IsAvailableFor(ContextType::Client)
        // Ensure that we can sync to clients
        && NeedsSyncFor(ContextType::Server)
    ) {
        // If we only have a local client, no need to resync user vars
        auto server = gExtender->GetServer().GetNetworkManager().GetServer();
        if (server && server->ActivePeerIds.size() > 1) {
            return true;
        }
    }

    return false;
}

void UserVariablePrototype::SanityCheckFlags(FixedString const& name)
{
    if (!Has(UserVariableFlags::IsOnServer) || !Has(UserVariableFlags::IsOnClient)) {
        if (Has(UserVariableFlags::SyncServerToClient)) {
            Flags &= ~UserVariableFlags::SyncServerToClient;
            WARN("Variable '%s' marked for server to client sync, but it is not present on both sides!", name.GetString());
        }

        if (Has(UserVariableFlags::SyncClientToServer)) {
            Flags &= ~UserVariableFlags::SyncClientToServer;
            WARN("Variable '%s' marked for client to server sync, but it is not present on both sides!", name.GetString());
        }
    }
    
    if (!Has(UserVariableFlags::IsOnServer) && Has(UserVariableFlags::WriteableOnServer)) {
        Flags &= ~UserVariableFlags::WriteableOnServer;
        WARN("Variable '%s' marked as writeable on server, but is not present on the server!", name.GetString());
    }
    
    if (!Has(UserVariableFlags::IsOnClient) && Has(UserVariableFlags::WriteableOnClient)) {
        Flags &= ~UserVariableFlags::WriteableOnClient;
        WARN("Variable '%s' marked as writeable on client, but is not present on the client!", name.GetString());
    }
    
    if (!Has(UserVariableFlags::IsOnServer) && Has(UserVariableFlags::Persistent)) {
        Flags &= ~UserVariableFlags::Persistent;
        WARN("Variable '%s' marked as persistent, but is not present on the server!", name.GetString());
    }
}

void UserVariableSyncWriter::Flush(bool force)
{
    if (contextType_ == ContextType::Server) {
        auto state = GetStaticSymbols().GetServerState();
        if (!state 
            || *state == esv::GameState::LoadSession
            || *state == esv::GameState::LoadLevel
            || *state == esv::GameState::Sync) {
            return;
        }
    } else {
        auto state = GetStaticSymbols().GetClientState();
        if (!state
            || *state == ecl::GameState::LoadSession
            || *state == ecl::GameState::LoadLevel
            || *state == ecl::GameState::PrepareRunning) {
            return;
        }
    }


    if (!deferredSyncs_.empty()) {
        USER_VAR_DBG("Flushing deferred syncs");
        FlushSyncQueue(deferredSyncs_);
    }
    
    if (force && !nextTickSyncs_.empty()) {
        USER_VAR_DBG("Flushing next tick syncs");
        FlushSyncQueue(nextTickSyncs_);
    }

    SendSyncs();
    if (contextType_ == ContextType::Server) {
        FlushPendingPeers();
    }
}


void UserVariableSyncWriter::Clear()
{
    deferredSyncs_.clear();
    nextTickSyncs_.clear();
    syncMsg_ = nullptr;
    syncMsgBudget_ = 0;
}

void UserVariableSyncWriter::Sync(Guid const& entity, FixedString const& key, UserVariablePrototype const& proto, UserVariable& value)
{
    auto previous = vars_->Get(entity, key);
    auto alreadyQueued = previous && previous->Dirty && !previous->SyncRejected;
    value.SyncRejected = false;
    if (!proto.NeedsSyncFor(contextType_)) {
        value.Dirty = false;
        return;
    }

    if (proto.Has(UserVariableFlags::SyncOnWrite)) {
        auto result = AppendToSyncMessage(entity, key, value);
        if (result != AppendResult::Retry) {
            SendSyncs();
            value.Dirty = value.SyncRejected = result == AppendResult::TooLarge;
            return;
        }
    }

    // A failed immediate write must be retried too. Queues hold keys, so one
    // request suffices even if a mod writes every tick before the handshake.
    if (!alreadyQueued) {
        if (proto.Has(UserVariableFlags::SyncOnTick)) {
            nextTickSyncs_.push_back(SyncRequest{ .Entity = entity, .Variable = key });
        } else {
            DeferredSync(entity, key);
        }
    }
    value.Dirty = true;
}

void UserVariableSyncWriter::DeferredSync(Guid const& entity, FixedString const& key)
{
    deferredSyncs_.push_back(SyncRequest{
        .Entity = entity,
        .Variable = key
    });
}

UserVariableSyncWriter::AppendResult UserVariableSyncWriter::AppendToSyncMessage(Guid const& entity,
    FixedString const& key, UserVariable const& value, std::optional<PeerId> peer)
{
    auto budget = value.Budget() + key.GetLength();
    if (syncMsg_ && syncMsgBudget_ + budget > SyncMessageBudget) {
        SendSyncs(peer);
    }

    auto append = [&](net::MessageWrapper& msg) {
        auto var = msg.mutable_user_vars()->add_vars();
        var->set_type(varClass_ == UserVarClass::EntityVar ? net::UserVarType::ENTITY_VAR : net::UserVarType::MODULE_VAR);
        var->set_uuid1(entity.Val[0]);
        var->set_uuid2(entity.Val[1]);
        var->set_key(key.GetString());
        value.ToNetMessage(*var);
    };

    // Large entries travel alone. Check the entire protobuf envelope before
    // leasing a message, so a rejection neither sends an empty packet nor
    // strands a lease. Avoid copying a payload that cannot possibly fit.
    constexpr auto maxSize = net::ExtenderMessage::MaxTotalMessageLength;
    if (budget > maxSize) {
        net::MessageWrapper single;
        if (budget - UserVariable::EstimatedOverhead <= maxSize) {
            append(single);
        }
        if (!single.has_user_vars() || single.ByteSizeLong() > maxSize) {
            ERR("Cannot sync variable '%s' on %s: message exceeds %u bytes",
                key.GetString(), entity.ToString().c_str(), maxSize);
            return AppendResult::TooLarge;
        }
        if (!MakeSyncMessage()) return AppendResult::Retry;
        syncMsg_->GetMessage().Swap(&single);
    } else {
        if (!MakeSyncMessage()) return AppendResult::Retry;
        append(syncMsg_->GetMessage());
    }

    syncMsgBudget_ += budget;
    return AppendResult::Queued;
}

void UserVariableSyncWriter::FlushSyncQueue(Array<SyncRequest>& queue)
{
    for (auto const& req : queue) {
        auto value = vars_->Get(req.Entity, req.Variable);
        if (value && value->Dirty && !value->SyncRejected) {
            // A prototype may have changed since this key was queued.
            // Retire only the sync request so a later write can queue it again.
            auto proto = vars_->GetPrototype(req.Entity, req.Variable);
            if (!proto || !proto->NeedsSyncFor(contextType_)) {
                value->Dirty = false;
                continue;
            }

            USER_VAR_DBG("Flush sync var %s/%s", req.Entity.ToString().c_str(), req.Variable.GetString());
            // No free message; variables already sent are no longer dirty, so the rest go out next time
            auto result = AppendToSyncMessage(req.Entity, req.Variable, *value);
            if (result == AppendResult::Retry) return;
            value->Dirty = value->SyncRejected = result == AppendResult::TooLarge;
        }
    }

    queue.clear();
}

void UserVariableSyncWriter::FlushPendingPeers()
{
    auto& network = gExtender->GetServer().GetNetworkManager();
    auto server = network.GetServer();
    if (!server) return;

    for (auto peer : server->ConnectedPeerIds) {
        auto pending = network.GetPendingUserVars(peer);
        if (!pending || !network.CanSendExtenderMessages(peer)) continue;

        auto& keys = varClass_ == UserVarClass::EntityVar ? pending->EntityVars : pending->ModuleVars;
        for (auto it = keys.begin(); it != keys.end();) {
            auto value = vars_->Get(it->Entity, it->Variable);
            auto proto = vars_->GetPrototype(it->Entity, it->Variable);
            // Dirty values are either awaiting a normal broadcast or rejected.
            if (value && !value->Dirty && proto && proto->NeedsSyncFor(ContextType::Server)) {
                auto result = AppendToSyncMessage(it->Entity, it->Variable, *value, peer);
                if (result == AppendResult::Retry) return;
                if (result == AppendResult::TooLarge) {
                    value->Dirty = value->SyncRejected = true;
                }
            }
            it = keys.erase(it);
        }
        SendSyncs(peer);
    }
}

bool UserVariableSyncWriter::MakeSyncMessage()
{
    if (syncMsg_ == nullptr) {
        if (contextType_ == ContextType::Server) {
            syncMsg_ = gExtender->GetServer().GetNetworkManager().GetFreeMessage();
        } else {
            // This is retried every tick, so don't log an error each time if the host has no extender
            auto& network = gExtender->GetClient().GetNetworkManager();
            if (!network.CanSendExtenderMessages()) return false;
            syncMsg_ = network.GetFreeMessage();
        }

        if (syncMsg_) {
            syncMsg_->GetMessage().mutable_user_vars();
        }
    }

    return syncMsg_ != nullptr;
}

void UserVariableSyncWriter::SendSyncs(std::optional<PeerId> peer)
{
    if (syncMsg_ && syncMsg_->GetMessage().user_vars().vars_size() > 0) {
        if (contextType_ == ContextType::Server) {
            USER_VAR_DBG("Syncing user vars to client(s)");
            auto& network = gExtender->GetServer().GetNetworkManager();
            if (peer) {
                network.Send(syncMsg_, UserId(*peer, 0));
            } else {
                network.BroadcastToConnectedPeers(syncMsg_, ReservedUserId, false);
            }
        } else {
            USER_VAR_DBG("Syncing user vars to server");
            gExtender->GetClient().GetNetworkManager().Send(syncMsg_);
        }

        syncMsg_ = nullptr;
        syncMsgBudget_ = 0;
    }
}


UserVariable* UserVariableManager::Get(Guid const& entity, FixedString const& key)
{
    auto vars = vars_.try_get(entity);
    if (vars) {
        return vars->Vars.try_get(key);
    }

    return nullptr;
}

HashMap<FixedString, UserVariable>* UserVariableManager::GetAll(Guid const& entity)
{
    auto vars = vars_.try_get(entity);
    if (vars) {
        return &vars->Vars;
    } else {
        return nullptr;
    }
}

HashMap<Guid, UserVariableManager::EntityVariables>& UserVariableManager::GetAll()
{
    return vars_;
}

void UserVariableManager::MarkDirty(Guid const& entity, FixedString const& key, UserVariable& value)
{
    auto proto = GetPrototype(key);
    if (proto == nullptr) return;

    sync_.Sync(entity, key, *proto, value);
}

UserVariableManager::EntityVariables* UserVariableManager::Set(Guid const& entity, FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value)
{
    if (value.Dirty) {
        sync_.Sync(entity, key, proto, value);
    }

    auto it = vars_.try_get(entity);
    if (it) {
        auto valueIt = it->Vars.try_get(key);
        if (valueIt) {
            *valueIt = std::move(value);
        } else {
            it->Vars.set(key, std::move(value));
        }
        return it;
    } else {
        auto gameObjectVars = vars_.set(entity, EntityVariables{});
        gameObjectVars->Vars.set(key, std::move(value));
        return gameObjectVars;
    }
}

void UserVariableManager::BindCache(lua::CachedUserVariableManager* cache)
{
    cache_ = cache;
}

void UserVariableManager::Update()
{
    OPTICK_EVENT();
    Flush(true);
}

void UserVariableManager::Flush(bool force)
{
    sync_.Flush(force);
}

UserVariablePrototype const* UserVariableManager::GetPrototype(FixedString const& key) const
{
    return prototypes_.try_get(key);
}

void UserVariableManager::RegisterPrototype(FixedString const& key, UserVariablePrototype const& proto)
{
    prototypes_.set(key, proto);
}

void UserVariableManager::SavegameVisit(ObjectVisitor* visitor)
{
    OPTICK_EVENT(Optick::Category::IO);
    if (visitor->IsReading()) {
        vars_.clear();
    }

    STDString nullStr;
    if (visitor->EnterNode(GFS.strUserVariables, GFS.strEmpty)) {
        if (visitor->IsReading()) {
            uint32_t numVars;
            visitor->VisitCount(GFS.strEntityVariables, &numVars);

            for (uint32_t i = 0; i < numVars; i++) {
                if (visitor->EnterNode(GFS.strEntityVariables, GFS.strEntity)) {
                    Guid entity;
                    visitor->VisitGuid(GFS.strEntity, entity, Guid::Null);
                    auto entityVars = vars_.add_key(entity);

                    uint32_t numEntityVars;
                    visitor->VisitCount(GFS.strVariable, &numEntityVars);

                    for (uint32_t j = 0; j < numEntityVars; j++) {
                        if (visitor->EnterNode(GFS.strVariable, GFS.strName)) {
                            FixedString name;
                            visitor->VisitFixedString(GFS.strName, name, GFS.strEmpty);
                            USER_VAR_DBG("Savegame restore var %s/%s", entity.ToString().c_str(), name.GetString());
                            
                            auto var = entityVars->Vars.add_key(name);
                            var->SavegameVisit(visitor);
                            visitor->ExitNode(GFS.strVariable);

                            auto proto = GetPrototype(name);
                            if (proto && proto->NeedsSyncFor(contextType_)) {
                                USER_VAR_DBG("Request deferred sync for var %s/%s", entity.ToString().c_str(), name.GetString());
                                var->Dirty = true;
                                sync_.DeferredSync(entity, name);
                            }
                        }
                    }

                    visitor->ExitNode(GFS.strEntityVariables);
                }
            }
        } else {
            if (cache_) {
                cache_->Flush();
            }

            // Variables set to nil and entities without persistent variables would stay in the savegame forever
            auto needsSave = [this](auto const& kv) {
                auto proto = GetPrototype(kv.Key());
                return proto && proto->Has(UserVariableFlags::Persistent) && kv.Value().Type != UserVariableType::Null;
            };

            for (auto& entity : vars_) {
                bool hasVars{ false };
                for (auto& kv : entity.Value().Vars) {
                    if (needsSave(kv)) {
                        hasVars = true;
                        break;
                    }
                }

                if (hasVars && visitor->EnterNode(GFS.strEntityVariables, GFS.strEntity)) {
                    visitor->VisitGuid(GFS.strEntity, const_cast<Guid&>(entity.Key()), Guid::Null);

                    for (auto& kv : entity.Value().Vars) {
                        if (needsSave(kv)) {
                            if (visitor->EnterNode(GFS.strVariable, GFS.strName)) {
                                visitor->VisitFixedString(GFS.strName, const_cast<FixedString&>(kv.Key()), GFS.strEmpty);
                                USER_VAR_DBG("Savegame persist var %s/%s", entity.Key().ToString().c_str(), kv.Key().GetString());
                                kv.Value().SavegameVisit(visitor);
                                visitor->ExitNode(GFS.strVariable);
                            }
                        }
                    }

                    visitor->ExitNode(GFS.strEntityVariables);
                }
            }
        }

        visitor->ExitNode(GFS.strUserVariables);
    }
}

void UserVariableManager::NetworkSync(net::UserVar const& var)
{
    Guid entityGuid;
    entityGuid.Val[0] = var.uuid1();
    entityGuid.Val[1] = var.uuid2();

    USER_VAR_DBG("Received sync for %d/%s/%s", var.type(), entityGuid.ToString().c_str(), var.key().data());
    auto entity = GuidToEntity(entityGuid);
    if (!entity) return;

    FixedString key(var.key());
    auto proto = GetPrototype(key);
    if (!proto) {
        ERR("Tried to sync variable '%s' that has no prototype!", var.key().data());
        return;
    }
    
    if (!proto->NeedsSyncFor((contextType_ == ContextType::Server) ? ContextType::Client : ContextType::Server)) {
        ERR("Tried to sync variable '%s' in illegal direction!", var.key().data());
        return;
    }

    UserVariable value;
    value.FromNetMessage(var);
    value.Dirty = proto->NeedsRebroadcast(contextType_);

    Set(entityGuid, key, *proto, std::move(value));

    if (cache_ && !proto->Has(UserVariableFlags::DontCache)) {
        cache_->Invalidate(entity, key);
    }
}

Guid UserVariableManager::EntityToGuid(EntityHandle const& entity) const
{
    auto uuid = entityHelpers_.GetComponent<UuidComponent>(entity);
    if (uuid) {
        return uuid->EntityUuid;
    } else {
        return Guid{};
    }
}

EntityHandle UserVariableManager::GuidToEntity(Guid const& uuid) const
{
    auto entity = entityHelpers_.GetEntityHandle(uuid);

    if (!entity) {
        USER_VAR_DBG("Tried to sync variables of unknown game object %s!", uuid.ToString().c_str());
    }

    return entity;
}



UserVariable* ModVariableMap::Get(FixedString const& key)
{
    return vars_.try_get(key);
}

ModVariableMap::VariableMap& ModVariableMap::GetAll()
{
    return vars_;
}

void ModVariableMap::ClearVars()
{
    vars_.clear();
}

UserVariable* ModVariableMap::Set(FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value)
{
    UserVariable* var;
    auto valueIt = vars_.try_get(key);
    if (valueIt) {
        *valueIt = std::move(value);
        var = valueIt;
    } else {
        var = vars_.set(key, std::move(value));
    }

    return var;
}

UserVariablePrototype const* ModVariableMap::GetPrototype(FixedString const& key) const
{
    return prototypes_.try_get(key);
}

void ModVariableMap::RegisterPrototype(FixedString const& key, UserVariablePrototype const& proto)
{
    prototypes_.set(key, proto);
}

void ModVariableMap::SavegameVisit(ObjectVisitor* visitor)
{
    STDString nullStr;
    if (visitor->IsReading()) {
        uint32_t numVars;
        visitor->VisitCount(GFS.strVariable, &numVars);

        for (uint32_t j = 0; j < numVars; j++) {
            if (visitor->EnterNode(GFS.strVariable, GFS.strName)) {
                FixedString name;
                visitor->VisitFixedString(GFS.strName, name, GFS.strEmpty);
                USER_VAR_DBG("Savegame restore var %s/%s", moduleUuid_.ToString().c_str(), name.GetString());
                            
                auto var = vars_.add_key(name);
                var->SavegameVisit(visitor);
                visitor->ExitNode(GFS.strVariable);

                auto proto = GetPrototype(name);
                if (proto && proto->NeedsSyncFor(contextType_)) {
                    USER_VAR_DBG("Request deferred sync for var %s/%s", moduleUuid_.ToString().c_str(), name.GetString());
                    var->Dirty = true;
                }
            }
        }
    } else {
        for (auto& kv : vars_) {
            auto proto = GetPrototype(kv.Key());
            if (proto && proto->Has(UserVariableFlags::Persistent) && kv.Value().Type != UserVariableType::Null) {
                if (visitor->EnterNode(GFS.strVariable, GFS.strName)) {
                    visitor->VisitFixedString(GFS.strName, const_cast<FixedString&>(kv.Key()), GFS.strEmpty);
                    USER_VAR_DBG("Savegame persist var %s/%s", moduleUuid_.ToString().c_str(), kv.Key().GetString());
                    kv.Value().SavegameVisit(visitor);
                    visitor->ExitNode(GFS.strVariable);
                }
            }
        }
    }
}






std::optional<int32_t> ModVariableManager::GuidToModId(Guid const& uuid) const
{
    auto it = modIndices_.try_get(uuid);
    if (it) {
        return *it;
    } else {
        return {};
    }
}

UserVariable* ModVariableManager::Get(Guid const& modUuid, FixedString const& key)
{
    auto it = vars_.try_get(modUuid);
    if (it) {
        return it->Get(key);
    } else {
        return nullptr;
    }
}

ModVariableMap::VariableMap* ModVariableManager::GetAll(Guid const& modUuid)
{
    auto it = vars_.try_get(modUuid);
    if (it) {
        return &it->GetAll();
    } else {
        return nullptr;
    }
}

HashMap<Guid, ModVariableMap>& ModVariableManager::GetAll()
{
    return vars_;
}

ModVariableMap* ModVariableManager::GetMod(Guid const& modUuid)
{
    return vars_.try_get(modUuid);
}

ModVariableMap* ModVariableManager::GetOrCreateMod(Guid const& modUuid)
{
    auto it = vars_.try_get(modUuid);
    if (it) {
        return it;
    } else {
        return vars_.set(modUuid, ModVariableMap{ modUuid, contextType_ });
    }
}

UserVariablePrototype const* ModVariableManager::GetPrototype(Guid const& modUuid, FixedString const& key) const
{
    auto it = vars_.try_get(modUuid);
    if (it) {
        return it->GetPrototype(key);
    } else {
        return nullptr;
    }
}

void ModVariableManager::MarkDirty(Guid const& modUuid, FixedString const& key, UserVariable& value)
{
    auto proto = GetPrototype(modUuid, key);
    if (proto == nullptr) return;

    sync_.Sync(modUuid, key, *proto, value);
}

ModVariableMap* ModVariableManager::Set(Guid const& modUuid, FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value)
{
    auto mod = GetOrCreateMod(modUuid);
    Set(*mod, key, proto, std::move(value));
    return mod;
}

void ModVariableManager::Set(ModVariableMap& mod, FixedString const& key, UserVariablePrototype const& proto, UserVariable&& value)
{
    if (value.Dirty) {
        sync_.Sync(mod.ModuleUuid(), key, proto, value);
    }

    mod.Set(key, proto, std::move(value));
}

void ModVariableManager::Flush(bool force)
{
    sync_.Flush(force);
}

void ModVariableManager::BindCache(lua::CachedModVariableManager* cache)
{
    cache_ = cache;
}

void ModVariableManager::Update()
{
    OPTICK_EVENT();
    Flush(true);
}

void ModVariableManager::OnSessionLoading()
{
    modIndices_.clear();

    auto modManager = (contextType_ == ContextType::Server) ? GetStaticSymbols().GetModManagerServer() : GetStaticSymbols().GetModManagerClient();
    if (modManager != nullptr) {
        uint32_t nextIndex{ 0 };
        for (auto const& mod : modManager->LoadOrderedModules) {
            modIndices_.set(mod.Info.ModuleUUID, nextIndex++);
        }
    } else {
        ERR("ModManager not initialized on session load?");
    }
}

void ModVariableManager::RegisterPrototype(Guid const& modUuid, FixedString const& key, UserVariablePrototype const& proto)
{
    GetOrCreateMod(modUuid)->RegisterPrototype(key, proto);
}

void ModVariableManager::SavegameVisit(ObjectVisitor* visitor)
{
    OPTICK_EVENT(Optick::Category::IO);
    if (visitor->IsReading()) {
        for (auto& mod : vars_) {
            mod.Value().ClearVars();
        }
    }

    STDString nullStr;
    if (visitor->EnterNode(GFS.strModVariables, GFS.strEmpty)) {
        if (visitor->IsReading()) {
            uint32_t numVars;
            visitor->VisitCount(GFS.strModVariables, &numVars);

            for (uint32_t i = 0; i < numVars; i++) {
                if (visitor->EnterNode(GFS.strModVariables, GFS.strModule)) {
                    Guid modUuid;
                    visitor->VisitGuid(GFS.strModule, modUuid, Guid::Null);
                    auto mod = GetOrCreateMod(modUuid);
                    mod->SavegameVisit(visitor);
                    for (auto const& kv : mod->GetAll()) {
                        if (kv.Value().Dirty) {
                            sync_.DeferredSync(modUuid, kv.Key());
                        }
                    }
                    visitor->ExitNode(GFS.strModVariables);
                }
            }
        } else {
            if (cache_) {
                cache_->Flush();
            }

            for (auto& mod : vars_) {
                if (visitor->EnterNode(GFS.strModVariables, GFS.strModule)) {
                    visitor->VisitGuid(GFS.strModule, const_cast<Guid&>(mod.Key()), Guid::Null);
                    mod.Value().SavegameVisit(visitor);
                    visitor->ExitNode(GFS.strModVariables);
                }
            }
        }

        visitor->ExitNode(GFS.strModVariables);
    }
}

void ModVariableManager::NetworkSync(net::UserVar const& var)
{
    Guid modUuid;
    modUuid.Val[0] = var.uuid1();
    modUuid.Val[1] = var.uuid2();

    USER_VAR_DBG("Received sync for %s/%s", modUuid.ToString().c_str(), var.key().data());

    auto map = GetMod(modUuid);
    if (!map) {
        ERR("Tried to sync variable for nonexistent mod '%s'!", modUuid.ToString().c_str());
        return;
    }

    FixedString key(var.key());
    auto proto = map->GetPrototype(key);
    if (!proto) {
        ERR("Tried to sync variable %s/%s that has no prototype!", modUuid.ToString().c_str(), var.key().data());
        return;
    }

    if (!proto->NeedsSyncFor((contextType_ == ContextType::Server) ? ContextType::Client : ContextType::Server)) {
        ERR("Tried to sync variable %s/%s in illegal direction!", modUuid.ToString().c_str(), var.key().data());
        return;
    }

    UserVariable value;
    value.FromNetMessage(var);
    value.Dirty = proto->NeedsRebroadcast(contextType_);

    Set(*map, key, *proto, std::move(value));

    if (proto && cache_ && !proto->Has(UserVariableFlags::DontCache)) {
        auto modIndex = modIndices_.try_get(modUuid);
        if (modIndex) {
            cache_->Invalidate(*modIndex, key);
        }
    }
}

END_SE()

BEGIN_NS(lua)

CachedUserVariable::CachedUserVariable(lua_State* L, UserVariable const& v)
{
    switch (v.Type) {
    case UserVariableType::Boolean:
        Type = CachedUserVariableType::Boolean;
        Value = std::get<bool>(v.Value);
        break;
        
    case UserVariableType::Int64:
        Type = CachedUserVariableType::Int64;
        Value = std::get<int64_t>(v.Value);
        break;

    case UserVariableType::Double:
        Type = CachedUserVariableType::Double;
        Value = std::get<double>(v.Value);
        break;

    case UserVariableType::String:
        Type = CachedUserVariableType::String;
        Value = std::get<FixedString>(v.Value);
        break;

    case UserVariableType::Composite:
        ParseReference(L, std::get<STDString>(v.Value), false);
        break;

    case UserVariableType::CompositeBinary:
        ParseReference(L, std::get<STDString>(v.Value), true);
        break;

    case UserVariableType::Null:
    default:
        Type = CachedUserVariableType::Null;
        break;
    }
}

std::optional<CachedUserVariable> CachedUserVariable::FromLua(lua_State* L, int index, FixedString const& key)
{
    switch (lua_type(L, index)) {
    case LUA_TNIL:
        return CachedUserVariable{};

    case LUA_TBOOLEAN:
        return CachedUserVariable(get<bool>(L, index));
        
    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) {
            return CachedUserVariable(get<int64_t>(L, index));
        } else {
            return CachedUserVariable(get<double>(L, index));
        }

    case LUA_TSTRING:
        return CachedUserVariable(get<FixedString>(L, index));

    case LUA_TTABLE:
    {
        CachedUserVariable var;
        var.Type = CachedUserVariableType::Reference;
        var.Value = RegistryEntry(L, index);
        return var;
    }

    default:
        // Only an explicit nil should remove a previously valid value.
        ERR("Cannot assign unsupported type '%s' to variable '%s'; keeping its previous value", GetDebugName(L, index), key.GetString());
        return {};
    }
}

CachedUserVariable::CachedUserVariable(CachedUserVariable&& o) noexcept
{
    Type = o.Type;
    Dirty = o.Dirty;
    Value = std::move(o.Value);
}

CachedUserVariable& CachedUserVariable::operator = (CachedUserVariable&& o) noexcept
{
    Type = o.Type;
    Dirty = o.Dirty;
    Value = std::move(o.Value);

    return *this;
}

void CachedUserVariable::ParseReference(lua_State* L, StringView json, bool binary)
{
    if (json::Parse(L, json, binary)) {
        Value = RegistryEntry(L, -1);
        lua_pop(L, 1);
        Type = CachedUserVariableType::Reference;
    } else {
        ERR("Failed to parse user variable blob");
        Type = CachedUserVariableType::Null;
    }
}

void CachedUserVariable::Push(lua_State* L) const
{
    switch (Type) {
    case CachedUserVariableType::Boolean: push(L, std::get<bool>(Value)); break;
    case CachedUserVariableType::Int64: push(L, std::get<int64_t>(Value)); break;
    case CachedUserVariableType::Double: push(L, std::get<double>(Value)); break;
    case CachedUserVariableType::String: push(L, std::get<FixedString>(Value)); break;
    case CachedUserVariableType::Reference: push(L, std::get<RegistryEntry>(Value)); break;
    case CachedUserVariableType::Null:
    default: 
        push(L, nullptr);
        break;
    }
}

bool CachedUserVariable::LikelyChanged(CachedUserVariable const& o) const
{
    if (Type != o.Type) return true;

    switch (Type) {
    case CachedUserVariableType::Boolean:
        return std::get<bool>(Value) != std::get<bool>(o.Value);
    case CachedUserVariableType::Int64:
        return std::get<int64_t>(Value) != std::get<int64_t>(o.Value);
    case CachedUserVariableType::Double:
        return std::get<double>(Value) != std::get<double>(o.Value);
    case CachedUserVariableType::String:
        return std::get<FixedString>(Value) != std::get<FixedString>(o.Value);
    case CachedUserVariableType::Reference:
        // There is no fast way to compare values apart from serializing the values on both sides;
        // assume that a write to a composite value is an explicit way to indicate that the value changed.
        return true;

    case CachedUserVariableType::Null:
    default:
        return false;
    }
}

std::optional<UserVariable> CachedUserVariable::ToUserVariable(lua_State* L, bool binary) const
{
    UserVariable var;
    switch (Type) {
    case CachedUserVariableType::Null:
        var.Type = UserVariableType::Null;
        break;
        
    case CachedUserVariableType::Boolean:
        var.Type = UserVariableType::Boolean;
        var.Value = std::get<bool>(Value);
        break;
        
    case CachedUserVariableType::Int64:
        var.Type = UserVariableType::Int64;
        var.Value = std::get<int64_t>(Value);
        break;
        
    case CachedUserVariableType::Double:
        var.Type = UserVariableType::Double;
        var.Value = std::get<double>(Value);
        break;
        
    case CachedUserVariableType::String:
        var.Type = UserVariableType::String;
        var.Value = std::get<FixedString>(Value);
        break;
        
    case CachedUserVariableType::Reference:
        var.Value = StringifyReference(L, binary);
        if (!std::get<STDString>(var.Value).empty()) {
            if (binary) {
                var.Type = UserVariableType::CompositeBinary;
            } else {
                var.Type = UserVariableType::Composite;
            }
        } else {
            return {};
        }
        
        break;
    }

    return var;
}

STDString CachedUserVariable::StringifyReference(lua_State* L, bool binary) const
{
    // A failed stringify leaves its iteration keys and values on the stack
    auto top = lua_gettop(L);
    std::get<RegistryEntry>(Value).Push(L);
    json::StringifyContext ctx;
    ctx.Beautify = false;
    ctx.Binary = binary;

    STDString str;
    try {
        str = json::Stringify(L, ctx, lua_absindex(L, -1));
    } catch (std::runtime_error& e) {
        ERR("Error stringifying user variable: %s", e.what());
        str.clear();
    }

    lua_settop(L, top);
    return str;
}


CachedUserVariableManager::CachedUserVariableManager(lua::State& state, UserVariableManager& global, ContextType context)
    : state_(state), global_(global), contextType_(context)
{
    global_.BindCache(this);
}

CachedUserVariableManager::~CachedUserVariableManager()
{
    global_.BindCache(nullptr);
}

CachedUserVariable* CachedUserVariableManager::GetFromCache(EntityHandle entity, FixedString const& key, Guid& entityGuid)
{
    auto it = vars_.try_get(entity);
    if (it) {
        auto valueIt = it->Vars.try_get(key);
        if (valueIt) {
            entityGuid = it->CachedGuid;
            return valueIt;
        }
    }

    return nullptr;
}

CachedUserVariable* CachedUserVariableManager::GetFromCache(EntityHandle entity, FixedString const& key)
{
    auto it = vars_.try_get(entity);
    if (it) {
        auto valueIt = it->Vars.try_get(key);
        return valueIt;
    }

    return nullptr;
}

CachedUserVariable* CachedUserVariableManager::PutCache(EntityHandle entity, FixedString const& key, Guid const& entityGuid, UserVariablePrototype const& proto, CachedUserVariable&& value, bool isWrite)
{
    CachedUserVariable* var;
    EntityVariables* vars;
    bool wasDirty{ false };

    vars = vars_.try_get(entity);
    if (vars) {
        var = vars->Vars.try_get(key);
        if (var) {
            wasDirty = var->Dirty;
            bool dirty = var->Dirty || (isWrite && var->LikelyChanged(value));
            *var = std::move(value);
            var->Dirty = dirty;
        } else {
            var = vars->Vars.set(key, std::move(value));
            var->Dirty = isWrite;
        }
    } else {
        vars = vars_.add_key(entity);
        if (entityGuid) {
            vars->CachedGuid = entityGuid;
        } else {
            vars->CachedGuid = global_.EntityToGuid(entity);
        }

        var = vars->Vars.set(key, std::move(value));
        var->Dirty = isWrite;
    }

    if (!wasDirty && var->Dirty) {
        USER_VAR_DBG("Mark cached var for flush %s/%s", vars->CachedGuid.ToString().c_str(), key.GetString());
        flushQueue_.push_back(FlushRequest{
            .Entity = entity,
            .Variable = key,
            .Proto = proto
        });
    }

    return var;
}

CachedUserVariable* CachedUserVariableManager::PutCache(lua_State* L, EntityHandle entity, FixedString const& key, Guid const& entityGuid, UserVariablePrototype const& proto, UserVariable const& value)
{
    CachedUserVariable var(L, value);
    return PutCache(entity, key, entityGuid, proto, std::move(var), false);
}

void CachedUserVariableManager::Push(lua_State* L, EntityHandle entity, FixedString const& key)
{
    auto proto = global_.GetPrototype(key);
    if (!proto) {
        push(L, nullptr);
        return;
    }

    return Push(L, entity, key, *proto);
}

void CachedUserVariableManager::Push(lua_State* L, EntityHandle entity, FixedString const& key, UserVariablePrototype const& proto)
{
    Guid entityGuid;
    if (!proto.Has(UserVariableFlags::DontCache)) {
        auto cached = GetFromCache(entity, key, entityGuid);
        if (cached) {
            cached->Push(L);
            return;
        }
    }

    if (!entityGuid) {
        entityGuid = global_.EntityToGuid(entity);
        if (!entityGuid) {
            push(L, nullptr);
            return;
        }
    }

    auto value = global_.Get(entityGuid, key);
    if (!value) {
        push(L, nullptr);
        return;
    }

    if (!proto.Has(UserVariableFlags::DontCache)) {
        USER_VAR_DBG("Cache global var %016llx/%s", entity.Handle, key.GetString());
        auto cached = PutCache(L, entity, key, entityGuid, proto, *value);
        cached->Push(L);
    } else {
        CachedUserVariable cached(L, *value);
        cached.Push(L);
    }
}

void CachedUserVariableManager::Set(lua_State* L, EntityHandle entity, FixedString const& key, CachedUserVariable && var)
{
    auto proto = global_.GetPrototype(key);
    if (!proto) {
        OsiError("Tried to set user variable '" << key << "' that is not registered!");
        return;
    }

    Set(L, entity, key, *proto, std::move(var));
}

void CachedUserVariableManager::MoveToGlobal(lua_State* L, EntityHandle entity, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable& var, bool deferIfMissing)
{
    auto uuid = global_.EntityToGuid(entity);
    if (!uuid) {
        // PutCache queued this write. A newly created entity may get its
        // UUID before Flush. Keep Dirty set until that single retry.
        if (deferIfMissing) return;
        OsiError("Setting user variable on entity '" << entity << "' that has no Guid! Changes will not be synced to the client and will be lost on save!");
        return;
    }

    // Serialization failures should not cause a second attempt.
    if (deferIfMissing) var.Dirty = false;
    auto userVar = var.ToUserVariable(L);
    if (!userVar) {
        if (deferIfMissing) Invalidate(entity, key);
        ERR("User variable '%s' of entity %s can't be saved; keeping its last valid value", key.GetString(), uuid.ToString().c_str());
        return;
    }

    userVar->Dirty = true;
    global_.Set(uuid, key, proto, std::move(*userVar));
}

void CachedUserVariableManager::Set(lua_State* L, EntityHandle entity, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable && var)
{
    if (!proto.Has(UserVariableFlags::DontCache)) {
        USER_VAR_DBG("Set cached var %016llx/%s", entity.Handle, key.GetString());
        auto cachedVar = PutCache(entity, key, Guid{}, proto, std::move(var), true);

        if (cachedVar->Dirty && proto.NeedsSyncFor(contextType_) && proto.Has(UserVariableFlags::SyncOnWrite)) {
            USER_VAR_DBG("Set global var %016llx/%s", entity.Handle, key.GetString());
            MoveToGlobal(L, entity, key, proto, *cachedVar, true);
        }
    } else {
        USER_VAR_DBG("Set global var %016llx/%s", entity.Handle, key.GetString());
        MoveToGlobal(L, entity, key, proto, var);
    }
}

void CachedUserVariableManager::Invalidate()
{
    vars_.clear();
    flushQueue_.clear();
}

void CachedUserVariableManager::Invalidate(EntityHandle entity, FixedString const& key)
{
    auto it = vars_.try_get(entity);
    if (it) {
        if (it->Vars.remove(key)) {
            USER_VAR_DBG("Invalidate cached var %016llx/%s", entity.Handle, key.GetString());
        }
    }
}

void CachedUserVariableManager::Flush()
{
    LuaVirtualPin lua(state_.GetExtensionState());

    if (lua) {
        for (auto const& req : flushQueue_) {
            Guid entityGuid;
            auto var = GetFromCache(req.Entity, req.Variable, entityGuid);
            if (var && var->Dirty) {
                USER_VAR_DBG("Flush cached var %016llx/%s", req.Entity.Handle, req.Variable.GetString());
                if (!entityGuid) {
                    // The entity may have acquired a UUID since the write. Resolve it
                    // again, just as for uncached writes, never saving under Guid::Null.
                    entityGuid = global_.EntityToGuid(req.Entity);
                    if (!entityGuid) {
                        // A failed write must not suppress a later assignment of the
                        // same value. Drop only this key instead of retrying every tick.
                        Invalidate(req.Entity, req.Variable);
                        OsiError("Setting user variable on entity '" << req.Entity << "' that has no Guid! Changes will not be synced to the client and will be lost on save!");
                        continue;
                    }
                }
                auto userVar = var->ToUserVariable(lua->GetState());
                var->Dirty = false;
                if (userVar) {
                    userVar->Dirty = true;
                    global_.Set(entityGuid, req.Variable, req.Proto, std::move(*userVar));
                } else {
                    Invalidate(req.Entity, req.Variable);
                    ERR("User variable '%s' of entity %s can't be saved; keeping its last valid value", req.Variable.GetString(), entityGuid.ToString().c_str());
                }
            }
        }

        flushQueue_.clear();
    }
}



CachedModVariableManager::CachedModVariableManager(lua::State& state, ModVariableManager& global, ContextType context)
    : state_(state), global_(global), contextType_(context)
{
    global_.BindCache(this);
}

CachedModVariableManager::~CachedModVariableManager()
{
    global_.BindCache(nullptr);
}

Guid CachedModVariableManager::ModIndexToGuid(uint32_t modIndex)
{
    if (contextType_ == ContextType::Server) {
        return GetStaticSymbols().GetModManagerServer()->LoadOrderedModules[modIndex].Info.ModuleUUID;
    } else {
        return GetStaticSymbols().GetModManagerClient()->LoadOrderedModules[modIndex].Info.ModuleUUID;
    }
}

CachedUserVariable* CachedModVariableManager::GetFromCache(uint32_t modIndex, FixedString const& key, Guid& modUuid)
{
    auto it = vars_.try_get(modIndex);
    if (it) {
        auto valueIt = it->Vars.try_get(key);
        if (valueIt) {
            modUuid = it->CachedGuid;
            return valueIt;
        }
    }

    return nullptr;
}

CachedUserVariable* CachedModVariableManager::GetFromCache(uint32_t modIndex, FixedString const& key)
{
    auto it = vars_.try_get(modIndex);
    if (it) {
        return it->Vars.try_get(key);
    }

    return nullptr;
}

CachedUserVariable* CachedModVariableManager::PutCache(uint32_t modIndex, FixedString const& key, Guid const& modUuid, UserVariablePrototype const& proto, CachedUserVariable&& value, bool isWrite)
{
    CachedUserVariable* var;
    ModVariables* vars;
    bool wasDirty{ false };

    vars = vars_.try_get(modIndex);
    if (vars) {
        var = vars->Vars.try_get(key);
        if (var) {
            wasDirty = var->Dirty;
            bool dirty = var->Dirty || (isWrite && var->LikelyChanged(value));
            *var = std::move(value);
            var->Dirty = dirty;
        } else {
            var = vars->Vars.set(key, std::move(value));
            var->Dirty = isWrite;
        }
    } else {
        vars = vars_.add_key(modIndex);
        if (modUuid) {
            vars->CachedGuid = modUuid;
        } else {
            vars->CachedGuid = ModIndexToGuid(modIndex);
        }

        var = vars->Vars.set(key, std::move(value));
        var->Dirty = isWrite;
    }

    if (!wasDirty && var->Dirty) {
        USER_VAR_DBG("Mark cached mod var for flush %s/%s", vars->CachedGuid.ToString().c_str(), key.GetString());
        flushQueue_.push_back(FlushRequest{
            .ModIndex = modIndex,
            .Variable = key,
            .Proto = proto
        });
    }

    return var;
}

CachedUserVariable* CachedModVariableManager::PutCache(lua_State* L, uint32_t modIndex, FixedString const& key, Guid const& modUuid, UserVariablePrototype const& proto, UserVariable const& value)
{
    CachedUserVariable var(L, value);
    return PutCache(modIndex, key, modUuid, proto, std::move(var), false);
}

void CachedModVariableManager::Push(lua_State* L, uint32_t modIndex, FixedString const& key)
{
    auto proto = global_.GetPrototype(ModIndexToGuid(modIndex), key);
    if (!proto) {
        push(L, nullptr);
        return;
    }

    return Push(L, modIndex, key, *proto);
}

void CachedModVariableManager::Push(lua_State* L, uint32_t modIndex, FixedString const& key, UserVariablePrototype const& proto)
{
    Guid modUuid;
    if (!proto.Has(UserVariableFlags::DontCache)) {
        auto cached = GetFromCache(modIndex, key, modUuid);
        if (cached) {
            cached->Push(L);
            return;
        }
    }

    if (!modUuid) {
        modUuid = ModIndexToGuid(modIndex);
        if (!modUuid) {
            push(L, nullptr);
            return;
        }
    }

    auto value = global_.Get(modUuid, key);
    if (!value) {
        push(L, nullptr);
        return;
    }

    if (!proto.Has(UserVariableFlags::DontCache)) {
        USER_VAR_DBG("Cache global mod var %d/%s", modIndex, key.GetString());
        auto cached = PutCache(L, modIndex, key, modUuid, proto, *value);
        cached->Push(L);
    } else {
        CachedUserVariable cached(L, *value);
        cached.Push(L);
    }
}

void CachedModVariableManager::Set(lua_State* L, uint32_t modIndex, FixedString const& key, CachedUserVariable && var)
{
    auto proto = global_.GetPrototype(ModIndexToGuid(modIndex), key);
    if (!proto) {
        OsiError("Tried to set user variable '" << key << "' that is not registered!");
        return;
    }

    Set(L, modIndex, key, *proto, std::move(var));
}

void CachedModVariableManager::MoveToGlobal(lua_State* L, uint32_t modIndex, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable& var)
{
    auto modUuid = ModIndexToGuid(modIndex);
    auto userVar = var.ToUserVariable(L);
    if (!userVar) {
        if (!proto.Has(UserVariableFlags::DontCache)) Invalidate(modIndex, key);
        ERR("Variable '%s' of mod %s can't be saved; keeping its last valid value", key.GetString(), modUuid.ToString().c_str());
        return;
    }

    userVar->Dirty = true;
    global_.Set(modUuid, key, proto, std::move(*userVar));
}

void CachedModVariableManager::Set(lua_State* L, uint32_t modIndex, FixedString const& key, UserVariablePrototype const& proto, CachedUserVariable && var)
{
    if (!proto.Has(UserVariableFlags::DontCache)) {
        USER_VAR_DBG("Set cached mod var %d/%s", modIndex, key.GetString());
        auto cachedVar = PutCache(modIndex, key, Guid{}, proto, std::move(var), true);

        if (cachedVar->Dirty && proto.NeedsSyncFor(contextType_) && proto.Has(UserVariableFlags::SyncOnWrite)) {
            USER_VAR_DBG("Set global mod var %d/%s", modIndex, key.GetString());
            cachedVar->Dirty = false;
            MoveToGlobal(L, modIndex, key, proto, *cachedVar);
        }
    } else {
        USER_VAR_DBG("Set global var %d/%s", modIndex, key.GetString());
        MoveToGlobal(L, modIndex, key, proto, var);
    }
}

void CachedModVariableManager::Invalidate()
{
    vars_.clear();
    flushQueue_.clear();
}

void CachedModVariableManager::Invalidate(uint32_t modIndex, FixedString const& key)
{
    auto it = vars_.try_get(modIndex);
    if (it) {
        if (it->Vars.remove(key)) {
            USER_VAR_DBG("Invalidate cached mod var %d/%s", modIndex, key.GetString());
        }
    }
}

void CachedModVariableManager::Flush()
{
    LuaVirtualPin lua(state_.GetExtensionState());

    if (lua) {
        for (auto const& req : flushQueue_) {
            Guid modUuid;
            auto var = GetFromCache(req.ModIndex, req.Variable, modUuid);
            if (var && var->Dirty) {
                USER_VAR_DBG("Flush cached mod var %d/%s", req.ModIndex, req.Variable.GetString());
                auto userVar = var->ToUserVariable(lua->GetState());
                var->Dirty = false;
                if (userVar) {
                    userVar->Dirty = true;
                    global_.Set(modUuid, req.Variable, req.Proto, std::move(*userVar));
                } else {
                    Invalidate(req.ModIndex, req.Variable);
                    ERR("Variable '%s' of mod %s can't be saved; keeping its last valid value", req.Variable.GetString(), modUuid.ToString().c_str());
                }
            }
        }

        flushQueue_.clear();
    }
}

END_NS()
