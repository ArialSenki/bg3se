--- @type NetChannel
local NetChannel = Ext.CoreLib("NetChannel")

--- @class NetworkManager
local NetworkManager = {
    --- @type table<string, table<string, NetChannel>>
    Channels = {}
}

function NetworkManager:CreateNetModule(ext)
    local net = {}
    setmetatable(net, {
        __index = ext.Net,
    })
    net.CreateChannel = function (module, channel, messageHandler, requestHandler)
        local ch = self:AddChannel(module, channel)
        ch.MessageHandler = messageHandler
        ch.RequestHandler = requestHandler
        return ch
    end
    return net
end

--- @param module string
--- @param channel string
function NetworkManager:AddChannel(module, channel)
    if not Ext.Mod.IsModLoaded(module) then
        error("Creating network channel for nonexistent mod " .. module)
    end

    local ch = NetChannel:New(module, channel)
    self:RegisterChannel(ch)
    return ch
end

--- @param channel NetChannel
function NetworkManager:RegisterChannel(channel)
    -- The engine emits lowercase GUIDs even when a mod registers an
    -- uppercase UUID. Preserve the public Module value and channel spelling.
    local key = string.lower(channel.Module)
    if self.Channels[key] == nil then
        self.Channels[key] = {}
    end

    if self.Channels[key][channel.Channel] ~= nil then
        error("Channel '" .. channel.Channel .. "' for module " .. channel.Module .. " already registered")
    end

    self.Channels[key][channel.Channel] = channel
end


function NetworkManager:RegisterEvents()
    Ext.Events.NetModMessage:Subscribe(function (e)
        self:MessageReceived(e)
    end)
end


--- @param e LuaNetMessageEvent
function NetworkManager:MessageReceived(e)
    if not e.Module then
        error("Mod message event dispatched without a module")
    end

    local channels = self.Channels[string.lower(e.Module)]
    if not channels or not channels[e.Channel] then
        Ext.Log.PrintWarning("Net message received for module " .. e.Module .. ", channel " .. e.Channel .. ", but no such channel was registered!")
        return
    end

    local channel = channels[e.Channel]
    channel:OnMessage(e)
end

return NetworkManager
