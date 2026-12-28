-- Run from the repository root in a standalone Lua 5.3 process.
local libs = "BG3Extender/LuaScripts/Libs/"
local failures = 0
local function check(name, f)
    local ok, err = pcall(f)
    print(name, ok and "PASS" or tostring(err))
    if not ok then failures = failures + 1 end
end
Ext = {_Internal={}, Config={}, Log={Print=function() end}, Math={Random=math.random}}
function Ext.CoreLib(name) return dofile(libs .. name .. ".lua") end
Class = Ext.CoreLib("Class")
_PW = function() end
_PE = function() error("Unexpected callback error") end
Ext.Timer = {MicrosecTime=function() return 0 end}
Ext._Internal.Profiler = {ShouldLikelyReport=function() return false end}
for _, perf in ipairs({false,true}) do
    Ext.Config.PerfMessagesEnabled = perf
    local Manager = Ext.CoreLib("Events/EventManager")
    for _, kind in ipairs({"console","net"}) do
        check(kind .. " perf=" .. tostring(perf), function()
            local m = Manager:New()
            local add = kind == "console" and m.RegisterConsoleCommand or m.RegisterNetListener
            local send = kind == "console" and m.DoConsoleCommand or m.NetMessageReceived
            local trace, once = "", true
            add(m, "demo", function()
                trace = trace .. "A"
                if once then
                    once = false
                    add(m, "demo", function() trace = trace .. "C" end)
                end
            end)
            add(m, "demo", function() trace = trace .. "B" end)
            send(m, "demo", "", 1)
            assert(trace == "AB", "first dispatch " .. trace)
            send(m, "demo", "", 1)
            assert(trace == "ABABC", "second dispatch " .. trace)
        end)
    end
end
Ext.Config.PerfMessagesEnabled = false
check("log dispatch recovers", function()
    local logger = Ext.CoreLib("Logger")
    local e = Ext.CoreLib("Events/SubscribableEvent"):New("Log", 1)
    Ext.Events = {Log=e}
    local calls, token = 0, {}
    e:Subscribe(function(payload)
        calls = calls + 1
        if calls == 1 then
            payload.Stopped = nil
            setmetatable(payload, {__index=function() error(token) end})
        end
    end)
    e:Subscribe(function() end)
    local ok, err = pcall(logger.Log, logger, "owner", "Info", "", "first")
    assert(not ok and err == token)
    logger:Log("owner", "Info", "", "next")
    assert(calls == 2, "subsequent log bypassed listeners")
end)
assert(failures == 0, failures .. " checks failed")
