-- Run from the repository root with Lua 5.3, outside BG3.
local libs = "BG3Extender/LuaScripts/Libs/"
local failed = 0
local function check(name, test)
    local ok, err = pcall(test)
    if not ok then failed = failed + 1 end
    print(name, ok and "PASS" or tostring(err))
end
local warnings, errors, depth = {}, {}, 0
Ext = {
    Config = {ProfilerEnabled = true},
    _Internal = {ModLoader = {LoadedMods = {Owner = true}, BootstrappingMod = "Owner"}},
    Math = {Random = math.random},
    Log = {
        PrintWarning = function(msg) warnings[#warnings+1] = msg end,
        PrintError = function(_, msg) errors[#errors+1] = msg end
    },
    Utils = {
        ProfileBegin = function() depth = depth + 1 end,
        ProfileEnd = function() depth = depth - 1 end
    }
}
local cache = {}
function Ext.CoreLib(name)
    if not cache[name] then cache[name] = dofile(libs .. name .. ".lua") end
    return cache[name]
end
Class = Ext.CoreLib("Class")
local profiler = Ext.CoreLib("Profiler")
Ext._Internal.Profiler = profiler
profiler:AddUtilsHelpers(Ext.Utils)

check("Log filter survives an invalid level", function()
    local logger = Ext.CoreLib("Logger")
    logger:SetLogLevel("Warning")
    assert(not pcall(logger.SetLogLevel, logger, "Unknown"))
    local levels = logger.EnabledLogLevels
    assert(levels.Error and levels.Warning and not levels.Info and not levels.Debug)
    logger:SetLogLevel("Debug")
    assert(levels.Debug and levels.Info and levels.Warning and levels.Error)
end)

check("Require retains nils on cache hits and misses", function()
    local loader, calls = Ext.CoreLib("FileLoader"), 0
    Ext.Utils.Include = function(_, name)
        calls = calls + 1
        if name == "empty" then return end
        return nil, false, "value", nil
    end
    ModuleUUID = "Owner"
    for i=1,2 do
        local r = table.pack(loader:Require("values"))
        assert(r.n == 4 and r[1] == nil and r[2] == false and r[3] == "value" and r[4] == nil)
        assert(select("#", loader:Require(ModuleUUID, "empty")) == 0)
    end
    assert(calls == 2)
end)

check("Profile returns all results", function()
    for _,enabled in ipairs({true,false}) do
        Ext.Config.ProfilerEnabled = enabled
        local u = {}
        profiler:AddUtilsHelpers(u)
        local function echo(...) return ... end
        assert(select("#", u.Profile(echo)) == 0)
        local r = table.pack(u.ProfileNamed("echo",echo,1,nil,3,nil))
        assert(r.n == 4 and r[1] == 1 and r[3] == 3)
    end
end)
Ext.Config.ProfilerEnabled = true
check("Nested errors unwind profiler scopes", function()
    local token = {}
    local ok, err = pcall(Ext.Utils.ProfileNamed, "outer", function()
        Ext.Utils.Profile(function() error(token) end)
    end)
    assert(not ok and err == token and depth == 0)
end)
depth = 0
check("Early event listeners survive registration", function()
    local m = Ext.CoreLib("Events/ModEventManager"):New()
    local public = m:CreateModTable()
    local event, n = public.Owner.Ready, 0
    event:Subscribe(function() n = n + 1 end)
    m:RegisterEvent("Owner", "Ready")
    m:RegisterEvent("Owner", "Other")
    assert(#warnings == 0 and public.Owner.Ready == event)
    m:RegisterEvent("Owner", "Ready")
    assert(#warnings == 1 and warnings[1]:find("twice"))
    m:FinishedLoading()
    assert(#warnings == 1)
    public.Owner.Ready:Throw({})
    assert(n == 1)
end)

for _, perf in ipairs({false, true}) do
    for _, enabled in ipairs({false, true}) do
        check("Event trace and next handler, perf=" .. tostring(perf) .. ", profile=" .. tostring(enabled), function()
            Ext.Config.PerfMessagesEnabled = perf
            Ext.Config.ProfilerEnabled = enabled
            Ext.Config.ProfilerCallbackErrorThreshold = 100
            Ext.Config.ProfilerLoadCallbackErrorThreshold = 200
            Ext.Timer = {MicrosecTime = function() return 0 end}
            profiler:AddUtilsHelpers(Ext.Utils)
            local e = dofile(libs .. "Events/SubscribableEvent.lua"):New("Test", 4)
            local called = 0
            errors, depth = {}, 0
            e:Subscribe(function() error("event failure") end, {Once=true})
            e:Subscribe(function() called = called + 1 end)
            e:Throw({})
            e:Throw({})
            assert(called == 2 and depth == 0 and #errors == 1)
            assert(errors[1]:find("event failure") and errors[1]:find("stack traceback"))
        end)
    end
end

local function statsFixture(contents)
    local objects, synced = {}, {}
    Ext.IO = {LoadFile = function() return contents end}
    Ext.Stats = {
        Get = function(name) return objects[name] end,
        Sync = function(name) synced[#synced+1] = name end,
        Create = function(name, kind)
            local obj = {Name=name, Kind=kind}
            function obj:SetRawAttribute(key, value) self[key] = value end
            function obj:CopyFrom(base) self.Base = base end
            objects[name] = obj
            return obj
        end
    }
    dofile(libs .. "Stats.lua")
    Ext.Stats.LoadStatsFile("fixture")
    return objects, synced
end

check("Stats ignores inactive directives and quoted keywords", function()
    local o, sync = statsFixture([[
new entry "Active"
type "SpellData"
data "Cost" "2"
// data "Cost" "7"
// using "Wrong"
// new entry "Disabled"
type "SpellData"
  data "Note" "new entry and using"
]])
    assert(o.Active.Cost == "2" and not o.Active.Base and not o.Disabled)
    assert(o.Active.Note == "new entry and using" and #sync == 1)
end)

check("Stats keeps pending entries through comments", function()
    local o, sync = statsFixture("\239\187\191" .. [[
new entry "First"
   // explanatory comment
type "SpellData"
using "Base"
data "Value" ""
new entry "Second"
type "StatusData"
new entry "First"
data "Extra" "yes"
]])
    assert(o.First and o.First.Base == "Base" and o.First.Value == "" and o.First.Extra == "yes")
    assert(table.concat(sync, ",") == "First,Second,First")
end)

check("Broken stat headers isolate subsequent lines", function()
    for _,header in ipairs({'new entry ""', 'new entry "unfinished', 'new entry'}) do
        local o, sync = statsFixture([[
new entry "First"
type "SpellData"
data "Cost" "2"
]] .. header .. [[

type "SpellData"
data "Cost" "9"
using "Bad"
new entry "Third"
type "SpellData"
data "Cost" "3"
]])
        assert(o.First.Cost == "2" and not o.First.Base and o.Third.Cost == "3")
        assert(table.concat(sync, ",") == "First,Third")
    end
end)

check("Builtin imports do not inherit the bootstrap UUID", function()
    local loader, calls = dofile(libs .. "FileLoader.lua"), 0
    ModuleUUID = "owner"
    Ext.Utils.Include = function(owner, path)
        calls = calls + 1
        if not owner and path == "builtin://Libs/Test.lua" then return 42 end
        if owner == "owner" and path == "relative" then return 7 end
    end
    local first = loader:Require("builtin://Libs/Test.lua")
    assert(loader:Require("relative") == 7)
    ModuleUUID = nil
    assert(loader:Require("builtin://Libs/Test.lua") == 42 and first == 42 and calls == 2)
end)

check("Event dispatch recovers from payload errors", function()
    for _,broken in ipairs({false, true}) do
        local e = Ext.CoreLib("Events/SubscribableEvent"):New("Ready", 2)
        local calls = 0
        local old = e:Subscribe(function() calls = calls + 100 end)
        local token = {}
        local payload = broken and setmetatable({}, {__index = function() error(token) end}) or nil
        local ok, err = pcall(e.Throw, e, payload)
        assert(not ok and (not broken or err == token))
        e:Unsubscribe(old)
        e:Subscribe(function() calls = calls + 1 end)
        e:Throw({})
        assert(e.EnterCount == 0 and calls == 1)
    end
end)

check("Loading threshold may be lower than the gameplay threshold", function()
    Ext.Config.PerfMessagesEnabled = true
    Ext.Config.ProfilerCallbackErrorThreshold = 2500
    Ext.Config.ProfilerLoadCallbackErrorThreshold = 1000
    Ext.Utils.GetGameState = function() return "LoadSession" end
    assert(profiler:ShouldLikelyReport(1500) and profiler:ShouldReport(1500))
    Ext.Utils.GetGameState = function() return "Running" end
    assert(not profiler:ShouldReport(1500) and not profiler:ShouldLikelyReport(999))
end)

check("Network UUID casing does not affect routing", function()
    local uuid = "cb555efe-2d9e-131f-8195-a89329d218ea"
    Ext.Mod = {IsModLoaded=function(id) return id:lower() == uuid end}
    Ext.Json = {Parse=function(msg) return msg end}
    local net = Ext.CoreLib("NetworkManager")
    local ch = net:AddChannel(uuid:upper(), "Ready")
    local received
    ch:SetHandler(function(msg) received = msg end)
    net:MessageReceived({Module=uuid, Channel="Ready", Payload="ok"})
    assert(received == "ok" and ch.Module == uuid:upper())
    assert(not pcall(net.AddChannel, net, uuid, "Ready"))
    assert(net:AddChannel(uuid, "ready") ~= ch)
end)

check("Network callbacks preserve non-string errors", function()
    local ch = Ext.CoreLib("NetChannel"):New("Example", "Errors")
    local token, reports = {}, 0
    local function fail() error(token) end
    ch:SetHandler(fail)
    ch:SetRequestHandler(fail)
    Ext.Json = {Parse = function(msg) return msg end}
    _PE = function(_, detail)
        assert(detail == token)
        reports = reports + 1
    end
    local e = {Module="Example", Channel="Errors", Payload="ok"}
    ch:OnMessage(e)
    e.RequestId = 1
    ch:OnMessage(e)
    assert(reports == 2)
end)

assert(failed == 0, failed .. " checks failed")
